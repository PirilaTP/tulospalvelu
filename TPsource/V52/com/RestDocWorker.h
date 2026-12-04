// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// REST API, phase 4 batch 2: the document worker thread (V-TLS-4,
// decision 12.4/3). One thread takes the queued jobs of a DocStore
// (Tp/RestDocs.h) in priority order and builds them with a DocBuilder.
// The builder takes the program's locks itself (print_CriticalSection,
// then tall_CriticalSection, H-091 fixed). The thread sleeps until a job
// is queued (DocStore wake-up) or the next job is due.
//
// stop() waits at most waitMs. A build that does not finish in time (a
// stuck printer driver) leaves the thread running; stop() then returns
// false and the caller must keep the store and the builder in memory
// (as RestServer::stop, review of #113, finding 3).
// Windows only (C++03, bcc32 and MSVC).

#ifndef RESTDOCWORKER_DEFINED
#define RESTDOCWORKER_DEFINED

#include "RestDocs.h"

namespace rest {

class DocWorker {
public:
	DocWorker(DocStore *store, DocBuilder *builder);
	~DocWorker();   // stop(5000); leaks the thread state if it did not stop

	bool start();
	bool stop(int waitMs);
	bool running() const;
	bool abandoned() const { return abandoned_; }

	struct Impl;   // thread state (public for the thread function)

private:
	DocWorker(const DocWorker &);
	DocWorker &operator=(const DocWorker &);

	Impl *impl_;
	bool abandoned_;
};

} // namespace rest

#endif
