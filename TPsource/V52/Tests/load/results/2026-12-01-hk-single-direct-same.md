# REST API load test: 2026-12-01-hk-single-direct-same

| | |
|---|---|
| Time | 2026-12-01 00:41 |
| API | http://127.0.0.1:8080 (direct) |
| Domain | individual, 1 classes, 3000 competitors |
| Clients | 50 standings (all on the largest class), 5 passings, 5 competitor, 1 search |
| Measured | 120 s after 10 s warm-up |

## Response times (ms)

| Operation | Requests | 200 | 304 | Errors | Median | 95 % | 99 % | Max |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| competitor | 300 | 300 | 0 | 0 | 2.0 | 36.0 | 56.4 | 59.8 |
| passings | 600 | 600 | 0 | 0 | 4.9 | 49.1 | 74.7 | 103.2 |
| search | 24 | 24 | 0 | 0 | 5.9 | 27.4 | 27.8 | 27.8 |
| standings | 3961 | 3961 | 0 | 0 | 9.4 | 49.2 | 77.5 | 156.4 |
| standings+splits | 2041 | 2018 | 23 | 0 | 19.6 | 66.0 | 90.7 | 123.9 |

## Read models and cache (/api/v1/status/api, change during the run)

| Value | Before | After |
|---|--:|--:|
| builds | 0 | 1 |
| failures | 0 | 0 |
| stale_answers | 0 | 0 |
| waits | 0 | 0 |
| build_ms_avg | 0 | 1 |
| build_ms_max | 0 | 1 |
| lock_ms_avg | 0 | 1 |
| lock_ms_max | 0 | 1 |
| data_version | 0 | 0 |
| hits | 0 | 6490 |
| misses | 0 | 310 |
| stores | 0 | 587 |
| evictions | 0 | 0 |
| entries | 0 | 310 |
| bytes | 0 | 3955295 |

## Program process

CPU 42.6 s in 130 s (33 % of one core); working set 67316 -> 75784 KB.

## Acceptance (V-KUO-5)

| Limit | Result | |
|---|---|---|
| standings 95 % < 200 ms | 66.0 ms | ok |
| no errors | 0 | ok |
| lock held in a build <= 20 ms | 1 ms | ok |

Not measured in phase 2: safety, WebSocket and documents (later phases), and the result
stream through the timing connection (V-KUO-2), so the data do not change during the run.
