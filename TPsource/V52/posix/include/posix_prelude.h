/*
 * Force-included first in every translation unit of the POSIX build (see Makefile).
 *
 * The C and C++ standard headers are included here, before anything of ours, because
 * the Windows-era headers (butil.h, windows.h) define min and max as macros and the
 * compatibility layer redefines a few C library names (swprintf, wcstok, ...) as
 * macros.  Once a standard header has been read, its include guard keeps those
 * macros out of it.
 */
#ifndef POSIX_PRELUDE_H
#define POSIX_PRELUDE_H

#include <cctype>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <cwctype>

#include <algorithm>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

/* The unit tests (doctest) read these too. */
#ifdef TP_PRELUDE_TESTS
#include <atomic>
#include <cfloat>
#include <chrono>
#include <csignal>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <type_traits>
#endif

#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#include <windows.h>

#endif
