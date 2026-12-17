// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see Tp/RestApp.h.
//
// Request log helpers (review of #113, finding 5): the request log must
// not be able to fill the disk that also holds KILP.DAT.
//
//   LogFile     a log file with a size limit and one backup (<file>.1).
//   LineBudget  at most N lines per minute; the rest are counted and
//               reported as one line when the minute has passed.
//   shortenTarget  cuts a request target to a given length.
//
// Header-only, portable C++03 (stdio only), so g++ tests them too.

#ifndef RESTLOG_H
#define RESTLOG_H

#include <stdio.h>
#include <string>

namespace rest {

#pragma pack(push, 8)

// Log file with a size limit. When the next line would take the file over
// maxBytes the file is renamed to <path>.1 (replacing an older backup) and a
// new file is started, so the log never takes more than about twice
// maxBytes. maxBytes = 0 means no limit.
class LogFile {
public:
	LogFile() : f_(0), maxBytes_(0), size_(0), rotations_(0) {}
	~LogFile() { close(); }

	bool open(const std::string &path, long maxBytes)
	{
		close();
		path_ = path;
		maxBytes_ = maxBytes;
		rotations_ = 0;
		if (path_.empty())
			return false;
		f_ = fopen(path_.c_str(), "ab");
		if (!f_)
			return false;
		fseek(f_, 0, SEEK_END);
		long s = ftell(f_);
		size_ = s < 0 ? 0 : s;
		return true;
	}

	void close()
	{
		if (f_) {
			fclose(f_);
			f_ = 0;
		}
		size_ = 0;
	}

	bool isOpen() const { return f_ != 0; }
	long size() const { return size_; }
	int rotations() const { return rotations_; }
	const std::string &path() const { return path_; }

	// Writes one line (a newline is added) and flushes it.
	void writeLine(const std::string &line)
	{
		if (!f_)
			return;
		long need = (long)line.size() + 1;
		if (maxBytes_ > 0 && size_ > 0 && size_ + need > maxBytes_)
			rotate();
		if (!f_)
			return;
		fwrite(line.data(), 1, line.size(), f_);
		fputc('\n', f_);
		fflush(f_);
		size_ += need;
	}

private:
	void rotate()
	{
		fclose(f_);
		f_ = 0;
		std::string backup = path_ + ".1";
		remove(backup.c_str());
		if (rename(path_.c_str(), backup.c_str()) != 0)
			f_ = fopen(path_.c_str(), "wb");     // cannot rename: truncate
		else
			f_ = fopen(path_.c_str(), "ab");
		size_ = 0;
		rotations_++;
	}

	FILE *f_;
	std::string path_;
	long maxBytes_;
	long size_;
	int rotations_;
};

// At most perMinute lines in each minute (window starts at the first line).
// allow() returns false for a line over the budget. When a later call finds
// that the window has passed, summary gets a text for the suppressed lines
// of the previous window (empty if there were none), and a new window starts.
// perMinute = 0 allows everything.
class LineBudget {
public:
	explicit LineBudget(unsigned perMinute)
		: limit_(perMinute), windowStart_(0), used_(0), suppressed_(0), started_(false) {}

	void setLimit(unsigned perMinute) { limit_ = perMinute; }

	bool allow(long long nowMs, std::string &summary)
	{
		summary.clear();
		if (!started_ || nowMs - windowStart_ >= 60000 || nowMs < windowStart_) {
			if (suppressed_ > 0) {
				char b[64];
				sprintf(b, "%lu", suppressed_);
				summary = std::string("log_suppressed ") + b + " request lines in the last minute";
			}
			started_ = true;
			windowStart_ = nowMs;
			used_ = 0;
			suppressed_ = 0;
		}
		if (limit_ == 0 || used_ < limit_) {
			used_++;
			return true;
		}
		suppressed_++;
		return false;
	}

private:
	unsigned limit_;
	long long windowStart_;
	unsigned used_;
	unsigned long suppressed_;
	bool started_;
};

// Cuts a request target to at most maxChars characters; a cut target ends
// in "..." (the result is at most maxChars + 3 characters). 0 = no cut.
inline std::string shortenTarget(const std::string &target, size_t maxChars)
{
	if (maxChars == 0 || target.size() <= maxChars)
		return target;
	return target.substr(0, maxChars) + "...";
}

#pragma pack(pop)

} // namespace rest

#endif
