# REST API load test: 2026-12-01-hk-many-proxy

| | |
|---|---|
| Time | 2026-12-01 00:43 |
| API | http://127.0.0.1:8090 (proxy) |
| Domain | individual, 100 classes, 3000 competitors |
| Clients | 50 standings, 5 passings, 5 competitor, 1 search |
| Measured | 120 s after 10 s warm-up |

## Response times (ms)

| Operation | Requests | 200 | 304 | Errors | Median | 95 % | 99 % | Max |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| competitor | 300 | 300 | 0 | 0 | 3.0 | 6.8 | 16.7 | 24.6 |
| passings | 600 | 600 | 0 | 0 | 2.9 | 6.2 | 19.1 | 24.9 |
| search | 24 | 24 | 0 | 0 | 5.4 | 9.8 | 22.1 | 22.1 |
| standings | 3960 | 3912 | 48 | 0 | 3.7 | 7.0 | 20.0 | 26.3 |
| standings+splits | 2040 | 2029 | 11 | 0 | 4.6 | 7.9 | 21.4 | 27.2 |

## Read models and cache (/api/v1/status/api, change during the run)

| Value | Before | After |
|---|--:|--:|
| builds | 0 | 100 |
| failures | 0 | 0 |
| stale_answers | 0 | 0 |
| waits | 0 | 0 |
| build_ms_avg | 0 | 0 |
| build_ms_max | 0 | 2 |
| lock_ms_avg | 0 | 0 |
| lock_ms_max | 0 | 2 |
| data_version | 0 | 0 |
| hits | 0 | 6404 |
| misses | 0 | 358 |
| stores | 0 | 6762 |
| evictions | 0 | 0 |
| entries | 0 | 358 |
| bytes | 0 | 1419909 |

## Program process

CPU 9.8 s in 130 s (8 % of one core); working set 68196 -> 73076 KB.

## Acceptance (V-KUO-5)

| Limit | Result | |
|---|---|---|
| standings 95 % < 200 ms | 7.9 ms | ok |
| no errors | 0 | ok |
| lock held in a build <= 20 ms | 2 ms | ok |

Not measured in phase 2: safety, WebSocket and documents (later phases), and the result
stream through the timing connection (V-KUO-2), so the data do not change during the run.
