// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.

// REST API start-up and log, shared by HkKisaWin and ViestiWin.

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <string>
#include <vector>
#include "RestApp.h"
#include "RestModel.h"
#include "RestServer.h"
#include "RestDocWorker.h"
#include "RestLock.h"
#include "RestLog.h"
#include "RestLinks.h"

static std::wstring restParam;
static bool restRequested = false;

void restApiSetParam(const wchar_t *value)
{
	restRequested = true;
	if (!value || !value[0] || !wcscmp(value, L"1"))
		restParam = L"restapi.xml";
	else
		restParam = value;
}

bool restApiRequested(void)
{
	return restRequested;
}

namespace rest {

static RestService *service = 0;
static RestServer *server = 0;
static DocStore *docStore = 0;      // phase 4: result lists
static DocWorker *docWorker = 0;

static CRITICAL_SECTION logLock;
static bool logLockInit = false;
static CRITICAL_SECTION linkLock;     // background links (V-KLP-4)
static BackgroundLinks links;
static FILETIME linksTime;
static DWORD linksChecked;
static bool linksRead = false;
static LogFile logFile;
static CRITICAL_SECTION configLock;   // configTime, configChecked
static FILETIME configTime;            // restapi.xml as last read
static DWORD configChecked;

// Opens the log as configured (log.file empty = no log, finding 5).
static void applyLogConfig(const LogConfig &lc)
{
	CsGuard guard(&logLock);
	if (lc.file.empty())
		logFile.close();
	else
		logFile.open(lc.file, (long)lc.maxBytes);
}

long long restNowMs(void)
{
	FILETIME ft;
	GetSystemTimeAsFileTime(&ft);
	ULARGE_INTEGER u;
	u.LowPart = ft.dwLowDateTime;
	u.HighPart = ft.dwHighDateTime;
	return (long long)((u.QuadPart - 116444736000000000ULL) / 10000ULL);
}

int restUtcOffsetMinutes(void)
{
	TIME_ZONE_INFORMATION tz;
	DWORD r = GetTimeZoneInformation(&tz);
	long bias = tz.Bias;
	if (r == TIME_ZONE_ID_DAYLIGHT)
		bias += tz.DaylightBias;
	else if (r == TIME_ZONE_ID_STANDARD)
		bias += tz.StandardBias;
	return (int)-bias;
}

void restApiLog(const std::string &line)
{
	if (!logLockInit)
		return;
	SYSTEMTIME st;
	GetLocalTime(&st);
	char stamp[48];
	sprintf(stamp, "%04d-%02d-%02d %02d:%02d:%02d.%03d ", st.wYear, st.wMonth, st.wDay,
		st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
	// Cut one line to a sane length: the target is cut earlier in the
	// service, this is the last guard for other texts.
	std::string text = std::string(stamp) + shortenTarget(line, 1024);
	rest::CsGuard guard(&logLock);
	logFile.writeLine(text);
}

// DocStore hook: documents were switched off after an unknown exception
// in a build (review of PR #118, finding 1).
static void logDocumentsDisabled(const std::string &reason)
{
	restApiLog("error documents disabled after " + reason + ": result lists answer 503 until restart");
}

static void serverLog(void *, const char *line)
{
	restApiLog(line);
}

static std::wstring widen(const std::string &utf8)
{
	if (utf8.empty())
		return std::wstring();
	int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), 0, 0);
	if (n <= 0)
		return std::wstring(utf8.begin(), utf8.end());
	std::vector<wchar_t> b((size_t)n);
	MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), &b[0], n);
	return std::wstring(&b[0], (size_t)n);
}

static bool readFile(const std::wstring &name, std::string &out)
{
	FILE *f = _wfopen(name.c_str(), L"rb");
	if (!f)
		return false;
	char buf[4096];
	size_t n;
	out.clear();
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
		out.append(buf, n);
	fclose(f);
	return true;
}

// RCDATA resource of the executable (Tp/RestApi.rc); empty if missing.
static std::string resourceText(const char *name)
{
	HRSRC r = FindResourceA(0, name, MAKEINTRESOURCEA(10));   // 10 = RT_RCDATA
	if (!r)
		return std::string();
	HGLOBAL g = LoadResource(0, r);
	DWORD n = SizeofResource(0, r);
	const char *p = g ? (const char *)LockResource(g) : 0;
	return p ? std::string(p, (size_t)n) : std::string();
}

// The descriptions embedded in this build (V-SPEC-2). A missing resource
// is logged; its operation then answers 503 not_available.
// Modification time of the configuration file; false if it is missing.
static bool configFileTime(FILETIME &t)
{
	WIN32_FILE_ATTRIBUTE_DATA a;
	if (!GetFileAttributesExW(restParam.c_str(), GetFileExInfoStandard, &a))
		return false;
	t = a.ftLastWriteTime;
	return true;
}

// ConfigLoader of the service (V-KONF-3, V-AUT-4): reads and parses the
// file; a valid file also reopens the log as configured. Called under the
// server's service lock.
static bool loadConfig(void *, RestConfig &cfg, std::vector<std::string> &errors)
{
	FILETIME t;
	bool haveTime = configFileTime(t);
	std::string xml;
	if (!readFile(restParam, xml)) {
		errors.push_back("config file not readable");
		return false;
	}
	{
		CsGuard guard(&configLock);
		if (haveTime)
			configTime = t;   // an invalid file is not retried until it changes
	}
	if (!parseRestConfig(xml, cfg, errors))
		return false;
	applyLogConfig(cfg.log);
	return true;
}

static ApiDescriptions loadDescriptions(void)
{
	ApiDescriptions d;
	d.openapiYaml = resourceText("REST_OPENAPI_YAML");
	d.openapiJson = resourceText("REST_OPENAPI_JSON");
	d.asyncapiYaml = resourceText("REST_ASYNCAPI_YAML");
	d.asyncapiJson = resourceText("REST_ASYNCAPI_JSON");
	d.docsHtml = resourceText("REST_DOCS_HTML");
	d.openapiVersion = jsonInfoVersion(d.openapiJson);
	d.asyncapiVersion = jsonInfoVersion(d.asyncapiJson);
	if (d.openapiYaml.empty() || d.openapiJson.empty() || d.asyncapiYaml.empty() || d.asyncapiJson.empty()
		|| d.docsHtml.empty())
		restApiLog("warning descriptions missing from this build (Tp/RestApi.rc)");
	else
		restApiLog("descriptions openapi " + d.openapiVersion + ", asyncapi " + d.asyncapiVersion);
	return d;
}

bool restApiStart(DataProvider *data, const AppInfo &app, std::wstring &error, DocBuilder *builder)
{
	error.clear();
	if (!restRequested || server)
		return true;
	if (!logLockInit) {
		InitializeCriticalSection(&logLock);
		InitializeCriticalSection(&linkLock);
		InitializeCriticalSection(&configLock);
		logLockInit = true;
	}
	{
		CsGuard guard(&logLock);
		if (!logFile.isOpen())
			logFile.open("restapi.log", 10L * 1024 * 1024);   // until the configuration is read
	}

	restApiLog("start " + app.application + " " + app.appBuild + ", REST API " REST_API_VERSION);

	std::string xml;
	{
		CsGuard guard(&configLock);
		if (!configFileTime(configTime))
			memset(&configTime, 0, sizeof(configTime));
		configChecked = GetTickCount();
	}
	if (!readFile(restParam, xml)) {
		error = L"REST-rajapinnan asetustiedostoa ei voitu lukea: " + restParam;
		restApiLog("start_failed config file not readable");
		return false;
	}
	RestConfig cfg;
	std::vector<std::string> errors;
	if (!parseRestConfig(xml, cfg, errors)) {
		error = L"REST-rajapinnan asetustiedosto " + restParam + L" on virheellinen:";
		for (size_t i = 0; i < errors.size(); i++) {
			error += L"\n" + widen(errors[i]);
			restApiLog("config_error " + errors[i]);
		}
		restApiLog("start_failed invalid configuration");
		return false;
	}
	std::vector<std::string> lines = cfg.describe();
	applyLogConfig(cfg.log);
	for (size_t i = 0; i < lines.size(); i++)
		restApiLog("config " + lines[i]);
	std::string warning = cfg.exposureWarning();   // K33
	if (!warning.empty())
		restApiLog(warning);

	service = new RestService(cfg, app, loadDescriptions(), data);
	service->setConfigLoader(loadConfig, 0);
	// Audit log of data entry (V-SYO-8, decision 150).
	if (!service->openAuditFile())
		restApiLog("warning audit file " + cfg.entry.auditFile + " cannot be opened: entries kept in memory only");
	if (builder) {
		// Result lists (phase 4): one worker thread builds the documents
		// (V-TLS-4, decision 12.4/3).
		docStore = new DocStore(DocSettings::from(cfg.documents));
		docStore->setDisabledHook(logDocumentsDisabled);
		docWorker = new DocWorker(docStore, builder);
		if (docWorker->start()) {
			service->setDocStore(docStore);
			restApiLog("documents worker started");
			// PDF result lists need the printer of documents.pdf_printer
			// (V-TLS-30, V-TLS-32): an information context starts no driver.
			HDC ic = CreateICW(NULL, widen(cfg.documents.pdfPrinter).c_str(), NULL, NULL);
			service->setPdfAvailable(ic != NULL);
			if (ic)
				DeleteDC(ic);
			restApiLog(std::string(ic ? "documents pdf printer " : "warning documents pdf_unavailable printer ") +
				cfg.documents.pdfPrinter + (ic ? " available" : " not found: PDF lists answer 503"));
		}
		else
			restApiLog("error documents worker not started: result lists answer 503");
	}
	server = new RestServer(service, serverLog, 0);
	std::string err;
	if (!server->start(err)) {
		delete server;
		server = 0;
		if (docWorker && docWorker->stop(5000)) {
			delete docWorker;
			delete docStore;
		}
		docWorker = 0;
		docStore = 0;
		delete service;
		service = 0;
		// \x00e4 = a with diaeresis; the file stays ASCII (merkistot.md)
		error = L"REST-rajapintaa ei voitu k\x00e4ynnist\x00e4\x00e4: " + widen(err);
		return false;
	}
	return true;
}

bool restApiStop(void)
{
	bool clean = true;
	if (server) {
		clean = server->stop();
		if (!clean)
			restApiLog("error api_not_stopped: the service and the data stay in memory");
		delete server;   // an abandoned server keeps its memory for the running threads
		server = 0;
	}
	// The document worker after the server: no request waits for it any
	// more. A build that does not end (stuck printer driver) keeps the
	// store, the builder and the data in memory (as the server above).
	if (docWorker) {
		if (docWorker->stop(5000)) {
			delete docWorker;
			if (clean)
				delete docStore;
		}
		else {
			restApiLog("error documents worker not stopped: its data stay in memory");
			clean = false;
		}
		docWorker = 0;
		docStore = 0;
	}
	if (service && clean) {
		delete service;
		service = 0;
	}
	if (logLockInit && clean) {
		CsGuard guard(&logLock);
		logFile.close();
	}
	return clean;
}

void restApiCheckConfig(void)
{
	if (!logLockInit || !server)
		return;
	{
		CsGuard guard(&configLock);
		DWORD now = GetTickCount();
		if (now - configChecked < 2000)
			return;
		configChecked = now;
		FILETIME t;
		if (!configFileTime(t) || CompareFileTime(&t, &configTime) == 0)
			return;
	}
	std::vector<std::string> log;
	server->reloadConfig("file_change", log);
	for (size_t i = 0; i < log.size(); i++)
		restApiLog(log[i]);
}

bool restApiRunning(void)
{
	return server != 0 && server->running();
}

int restApiCommentatorMinLevel(void)
{
	return service ? service->config().visibility.commentatorMinLevel : 1;
}

int restApiEstimateMinSamples(void)
{
	return service ? service->config().estimateMinSamples : 3;
}

int restApiEventsBufferSize(void)
{
	return service ? service->config().eventsBufferSize : 5000;
}

CacheConfig restApiCacheConfig(void)
{
	if (service)
		return service->config().cache;
	RestConfig defaults;
	return defaults.cache;
}

SafetyConfig restApiSafetyConfig(void)
{
	if (service)
		return service->config().safety;
	RestConfig defaults;
	return defaults.safety;
}

DocumentsConfig restApiDocumentsConfig(void)
{
	if (service)
		return service->config().documents;
	RestConfig defaults;
	return defaults.documents;
}

void restApiClearDocuments(void)
{
	if (docStore)
		docStore->clear();
}

std::string restApiBackgroundUrl(long long nationalId, long long iofId, const std::string &country)
{
	if (!logLockInit)
		return std::string();
	CsGuard guard(&linkLock);
	DWORD now = GetTickCount();
	if (!linksRead || now - linksChecked > 10000) {
		linksChecked = now;
		WIN32_FILE_ATTRIBUTE_DATA a;
		if (!GetFileAttributesExW(L"Tietolista.txt", GetFileExInfoStandard, &a)) {
			if (linksRead || links.size())
				links.parse(std::string());
			linksRead = true;
		}
		else if (!linksRead || CompareFileTime(&a.ftLastWriteTime, &linksTime) != 0) {
			std::string text;
			if (readFile(L"Tietolista.txt", text)) {
				links.parse(text);
				linksTime = a.ftLastWriteTime;
				linksRead = true;
				char n[32];
				sprintf(n, "%lu", (unsigned long)links.size());
				restApiLog(std::string("background links read from Tietolista.txt: ") + n);
			}
		}
	}
	return links.find(nationalId, iofId, country);
}

} // namespace rest
