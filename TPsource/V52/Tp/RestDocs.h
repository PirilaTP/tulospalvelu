// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// REST API, phase 4 batch 2: cache and work queue of the result documents
// (HTML, JSON, PDF, IOF XML; V-TLS-4, V-TLS-5, V-TVM-1..14).
//
// The documents are built by one worker thread (V-TLS-4, decision 12.4/3)
// with the program's print pipeline. A request does not build anything
// itself: it asks lookup() and gets
//   DOC_FRESH  the cached document is of the current version,
//   DOC_STALE  an older version, returned at once while a rebuild is
//              queued (V-TVM-4),
//   DOC_WAIT   nothing usable: a build is queued, and the request polls
//              with poll() until it is done or timeoutMs has passed,
//   DOC_BUSY   the queue is full and nothing is cached (503 + Retry-After),
//   DOC_DISABLED  documents are switched off after an unknown exception in
//              a build (503 documents_disabled until the program restarts).
// The request thread must not hold the service lock while it waits, so
// the store has its own lock and is safe to call from any thread.
//
// Rules: one job per key in the queue (V-TVM-6); priority HTML/JSON, then
// PDF, then IOF XML, a job that a request waits for before a background
// job of the same format, prewarming last (V-TVM-7); a key is built at
// most once per minimum interval of its format (V-TVM-5); an old version
// is returned for at most staleMaxMs from the first request that found it
// old; the cache is limited in bytes, least recently used first
// (V-TVM-11); a document whose inputs changed during the capture keeps
// the version read before the capture and is queued again (V-TVM-13).
//
// The version of a document is a string from the versions of its inputs
// (docVersion, V-TVM-2); the store only compares it. The ETag is a hash of
// the key and that version, not of the content (V-TVM-2).
//
// Pure unit, C++03. Tested in Tests/rest/RestDocsTest.cpp; the worker
// thread is com/RestDocWorker.

#ifndef RESTDOCS_DEFINED
#define RESTDOCS_DEFINED

#include <list>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "RestAtomic.h"
#include "RestConfig.h"
#include "RestJson.h"

namespace rest {

#pragma pack(push, 8)

enum DocFormat { DOC_HTML = 0, DOC_JSON = 1, DOC_PDF = 2, DOC_IOF = 3 };
enum { DOC_FORMAT_COUNT = 4 };

// "html", "json", "pdf", "iof"; "" for an unknown format.
const char *docFormatName(int format);

// Store settings from DocumentsConfig (milliseconds and bytes).
struct DocSettings {
	int queueMax;
	long timeoutMs;
	long staleMaxMs;
	long minIntervalMs[DOC_FORMAT_COUNT];
	size_t cacheMaxBytes;
	DocSettings();
	static DocSettings from(const DocumentsConfig &c);
};

// Version string of a document (V-TVM-2): the versions of the classes it
// contains (class id, version; sorted here), the format version (V-TVM-3)
// and the version of the class and competition information.
std::string docVersion(const std::vector<std::pair<int, long long> > &classVersions,
	long long formatVersion, long long infoVersion);

struct Document {
	std::string body;
	std::string contentType;
	std::string version;
	std::string etag;          // strong, quoted
	long long builtAtMs;
	Document() : builtAtMs(0) {}
};

// A build order for the worker. spec is what the builder needs (format,
// classes, normalised parameters, role); the store does not read it.
struct DocJob {
	std::string key;
	int format;
	std::string spec;
	bool waiter;               // a request waits for it
	bool prewarm;              // background prewarming (V-TVM-9)
	long long notBeforeMs;     // minimum interval (V-TVM-5)
	long long queuedAtMs;
	long long seq;
	DocJob() : format(DOC_HTML), waiter(false), prewarm(false), notBeforeMs(0), queuedAtMs(0), seq(0) {}
};

struct DocBuildResult {
	int status;                // 200, or the error status for the waiters
	std::string error;         // error code when status != 200
	std::string message;
	std::string body;
	std::string contentType;
	std::string version;       // version read before the capture (V-TVM-13)
	bool changedDuringCapture; // inputs changed meanwhile: build again
	long captureMs;            // under the program's locks
	long replayMs;             // outside the locks (PDF)
	long lockMs;               // longest single hold of the program lock
	DocBuildResult() : status(200), changedDuringCapture(false), captureMs(0), replayMs(0), lockMs(0) {}
	static DocBuildResult fail(int st, const char *code, const std::string &msg)
	{
		DocBuildResult r;
		r.status = st;
		r.error = code;
		r.message = msg;
		return r;
	}
};

// Builds one document; implemented by the HK and relay adapters. Called
// only from the worker thread.
class DocBuilder {
public:
	virtual ~DocBuilder() {}
	virtual DocBuildResult build(const DocJob &job) = 0;
};

enum DocLookupKind { DOC_FRESH, DOC_STALE, DOC_WAIT, DOC_BUSY, DOC_DISABLED };

struct DocLookup {
	DocLookupKind kind;
	Document doc;              // DOC_FRESH, DOC_STALE
	long long ageMs;           // DOC_STALE: since the document was built
	long long ticket;          // DOC_WAIT: pass to poll()
	int retryAfterS;           // DOC_BUSY
	DocLookup() : kind(DOC_BUSY), ageMs(0), ticket(0), retryAfterS(0) {}
};

enum DocPollState { DOC_PENDING, DOC_READY, DOC_FAILED, DOC_TIMEOUT };

struct DocOutcome {
	DocPollState state;
	Document doc;              // DOC_READY
	int status;                // DOC_FAILED
	std::string error;
	std::string message;
	DocOutcome() : state(DOC_PENDING), status(0) {}
};

struct DocFormatStats {
	unsigned long requests;
	unsigned long hits;        // current version from the cache
	unsigned long staleAnswers;
	unsigned long waits;
	unsigned long busy;        // 503, queue full
	unsigned long timeouts;
	unsigned long builds;
	unsigned long failures;
	long long buildMsTotal;
	long buildMsMax;
	long long captureMsTotal;
	long captureMsMax;
	long long replayMsTotal;
	long replayMsMax;
	long lockMsMax;
	DocFormatStats() : requests(0), hits(0), staleAnswers(0), waits(0), busy(0), timeouts(0), builds(0),
		failures(0), buildMsTotal(0), buildMsMax(0), captureMsTotal(0), captureMsMax(0), replayMsTotal(0),
		replayMsMax(0), lockMsMax(0) {}
};

class DocStore {
public:
	explicit DocStore(const DocSettings &s);

	void setSettings(const DocSettings &s);

	// Called after a job is queued, outside the store lock (the worker's
	// wake-up).
	void setWakeup(void (*fn)(void *), void *arg);

	// ---- request side

	// version is the current version of the document's inputs.
	DocLookup lookup(const std::string &key, int format, const std::string &spec,
		const std::string &version, long long nowMs);
	// State of a DOC_WAIT lookup made at sinceMs.
	DocOutcome poll(const std::string &key, long long ticket, long long sinceMs, long long nowMs);

	// ---- worker side

	// Takes the most urgent job that is due. False if none.
	bool next(DocJob &job, long long nowMs);
	void complete(const DocJob &job, const DocBuildResult &r, long long nowMs, long buildMs);
	// next(), build and complete(); exceptions from the builder become a
	// 500 for the waiters. clockMs gives the time. False if nothing was due.
	// An exception that is not a std::exception (with bcc32 also a crash
	// inside the print pipeline) disables the store: the program's print
	// state may then be broken (review of PR #118, finding 1).
	bool runOnce(DocBuilder &b, long long (*clockMs)());
	// Switches the documents off until the program restarts: lookup()
	// answers DOC_DISABLED, the queued jobs fail with 503
	// documents_disabled, nothing more is built and the cache is dropped.
	// The hook (setDisabledHook) is called once, outside the store lock.
	void disable(const std::string &reason, long long nowMs);
	bool disabled();
	void setDisabledHook(void (*fn)(const std::string &reason));
	// Milliseconds until the next queued job is due (0 = now), -1 if the
	// queue is empty.
	long long msUntilDue(long long nowMs);

	// Stage change and similar: drops all cached documents.
	void clear();

	// ---- diagnostics (V-TVM-14)
	DocFormatStats stats(int format);
	size_t queued();
	size_t cachedBytes();
	size_t cachedEntries();
	// "documents": {...} into an open object.
	void writeStats(JsonWriter &w);

	// ETag of a document (V-TVM-2).
	static std::string makeDocEtag(const std::string &key, const std::string &version);
	// Bytes accounted for a cached document.
	static size_t entrySize(const std::string &key, const Document &d);

private:
	DocStore(const DocStore &);
	DocStore &operator=(const DocStore &);

	typedef std::list<std::string> LruList;
	struct Entry {
		Document doc;
		long long gen;         // completion generation of the key
		long long staleSinceMs;
		LruList::iterator lru;
		size_t size;
	};
	struct Done {
		long long gen;
		long long atMs;
		int status;
		std::string error;
		std::string message;
		bool hasDoc;           // not cached (larger than the limit)
		Document doc;
	};

	// Under lock_.
	bool enqueueLocked(const std::string &key, int format, const std::string &spec, bool waiter,
		long long notBeforeMs, long long nowMs);
	void storeLocked(const std::string &key, const Document &d, long long gen);
	void eraseLocked(std::map<std::string, Entry>::iterator it);
	void evictLocked();
	void pruneDoneLocked(long long nowMs);
	long minIntervalLocked(int format) const;
	static int rank(const DocJob &j);
	static bool before(const DocJob &a, const DocJob &b);

	SpinLock lock_;
	DocSettings s_;
	std::map<std::string, Entry> cache_;
	LruList lru_;
	size_t bytes_;
	std::map<std::string, DocJob> queue_;     // queued, by key
	std::set<std::string> running_;
	std::map<std::string, long long> gen_;
	std::map<std::string, Done> done_;
	long long seq_;
	unsigned long evictions_;
	unsigned long rejected_;
	DocFormatStats st_[DOC_FORMAT_COUNT];
	void (*wake_)(void *);
	void *wakeArg_;
	bool disabled_;
	void (*disabledHook_)(const std::string &);
};

// Format version (V-TVM-3): grows when the application saves its print
// settings (bump(), called from the save point) and when the modification
// time of a watched file (format file, additional text files) changes.
// The files are checked at most once per interval; the first check only
// records the times. Thread safe.
class FormatVersion {
public:
	// Modification time of a file in any unit; -1 if it does not exist.
	typedef long long (*MtimeFn)(const std::string &path);

	FormatVersion(MtimeFn fn, long intervalMs);
	void setFiles(const std::vector<std::string> &paths);
	void setInterval(long intervalMs);
	void bump();
	long long current(long long nowMs);

private:
	FormatVersion(const FormatVersion &);
	FormatVersion &operator=(const FormatVersion &);

	SpinLock lock_;
	MtimeFn fn_;
	long intervalMs_;
	long long version_;
	long long checkedAtMs_;
	bool checked_;
	std::vector<std::string> files_;
	std::vector<long long> mtimes_;
};

#pragma pack(pop)

} // namespace rest

#endif
