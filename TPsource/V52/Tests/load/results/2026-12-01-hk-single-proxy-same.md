# REST API load test: 2026-12-01-hk-single-proxy-same

| | |
|---|---|
| Time | 2026-12-01 00:45 |
| API | http://127.0.0.1:8090 (proxy) |
| Domain | individual, 1 classes, 3000 competitors |
| Clients | 50 standings (all on the largest class), 5 passings, 5 competitor, 1 search |
| Measured | 120 s after 10 s warm-up |

## Response times (ms)

| Operation | Requests | 200 | 304 | Errors | Median | 95 % | 99 % | Max |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| competitor | 300 | 300 | 0 | 0 | 3.4 | 40.1 | 70.5 | 109.1 |
| passings | 600 | 600 | 0 | 0 | 3.4 | 24.7 | 41.2 | 57.3 |
| search | 24 | 24 | 0 | 0 | 9.3 | 52.9 | 60.9 | 60.9 |
| standings | 3960 | 3960 | 0 | 0 | 11.8 | 54.8 | 78.9 | 129.4 |
| standings+splits | 2041 | 2041 | 0 | 0 | 24.1 | 72.1 | 106.6 | 133.3 |

## Read models and cache (/api/v1/status/api, change during the run)

| Value | Before | After |
|---|--:|--:|
| builds | 0 | 1 |
| failures | 0 | 0 |
| stale_answers | 0 | 0 |
| waits | 0 | 0 |
| build_ms_avg | 0 | 9 |
| build_ms_max | 0 | 9 |
| lock_ms_avg | 0 | 4 |
| lock_ms_max | 0 | 4 |
| data_version | 0 | 0 |
| hits | 0 | 6515 |
| misses | 0 | 310 |
| stores | 0 | 587 |
| evictions | 0 | 0 |
| entries | 0 | 310 |
| bytes | 0 | 3955295 |

## Program process

CPU 43.3 s in 130 s (33 % of one core); working set 69084 -> 77272 KB.

## Acceptance (V-KUO-5)

| Limit | Result | |
|---|---|---|
| standings 95 % < 200 ms | 72.1 ms | ok |
| no errors | 0 | ok |
| lock held in a build <= 20 ms | 4 ms | ok |

Not measured in phase 2: safety, WebSocket and documents (later phases), and the result
stream through the timing connection (V-KUO-2), so the data do not change during the run.
