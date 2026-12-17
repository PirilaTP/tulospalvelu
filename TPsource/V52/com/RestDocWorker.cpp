// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// Document worker thread (V-TLS-4); see RestDocWorker.h.

#include <windows.h>
#include <process.h>
#include "RestDocWorker.h"

namespace rest {

namespace {

// Milliseconds since 1970 UTC, as the request side (RestServer nowMs).
long long clockMs()
{
	FILETIME ft;
	GetSystemTimeAsFileTime(&ft);
	ULARGE_INTEGER u;
	u.LowPart = ft.dwLowDateTime;
	u.HighPart = ft.dwHighDateTime;
	return (long long)(u.QuadPart / 10000ULL) - 11644473600000LL;
}

// Longest sleep without a wake-up: keeps the thread responsive to stop.
const DWORD MAX_SLEEP_MS = 1000;

} // namespace

struct DocWorker::Impl {
	DocStore *store;
	DocBuilder *builder;
	HANDLE thread;
	HANDLE wake;
	volatile LONG stopping;
	volatile LONG inside;      // 1 while the thread runs
};

static void wakeWorker(void *arg)
{
	SetEvent((HANDLE)arg);
}

static unsigned __stdcall workerMain(void *arg)
{
	DocWorker::Impl *p = (DocWorker::Impl *)arg;
	InterlockedExchange(&p->inside, 1);
	while (!p->stopping) {
		if (p->store->runOnce(*p->builder, clockMs))
			continue;
		long long due = p->store->msUntilDue(clockMs());
		DWORD wait = (due < 0 || due > (long long)MAX_SLEEP_MS) ? MAX_SLEEP_MS : (DWORD)due;
		if (wait == 0)
			wait = 1;
		WaitForSingleObject(p->wake, wait);
	}
	InterlockedExchange(&p->inside, 0);
	return 0;
}

DocWorker::DocWorker(DocStore *store, DocBuilder *builder)
	: impl_(new Impl), abandoned_(false)
{
	impl_->store = store;
	impl_->builder = builder;
	impl_->thread = 0;
	impl_->wake = CreateEvent(NULL, FALSE, FALSE, NULL);
	impl_->stopping = 0;
	impl_->inside = 0;
}

DocWorker::~DocWorker()
{
	if (!stop(5000))
		return;   // the thread still uses impl_: leave it (see stop())
	if (impl_->wake)
		CloseHandle(impl_->wake);
	delete impl_;
}

bool DocWorker::start()
{
	if (impl_->thread || !impl_->wake)
		return impl_->thread != 0;
	impl_->stopping = 0;
	impl_->store->setWakeup(wakeWorker, impl_->wake);
	unsigned id = 0;
	impl_->thread = (HANDLE)_beginthreadex(NULL, 0, workerMain, impl_, 0, &id);
	return impl_->thread != 0;
}

bool DocWorker::stop(int waitMs)
{
	if (abandoned_)
		return false;
	if (!impl_->thread)
		return true;
	InterlockedExchange(&impl_->stopping, 1);
	SetEvent(impl_->wake);
	if (WaitForSingleObject(impl_->thread, waitMs < 0 ? 0 : (DWORD)waitMs) != WAIT_OBJECT_0) {
		// A build is still running: the store keeps calling the wake-up,
		// so it stays set; the caller keeps the store and the builder.
		abandoned_ = true;
		return false;
	}
	impl_->store->setWakeup(0, 0);
	CloseHandle(impl_->thread);
	impl_->thread = 0;
	return true;
}

bool DocWorker::running() const
{
	return impl_->thread != 0 && impl_->inside != 0;
}

} // namespace rest
