# REST API load test: 2026-12-01-hk-many-direct

| | |
|---|---|
| Time | 2026-12-01 00:38 |
| API | http://127.0.0.1:8080 (direct) |
| Domain | individual, 100 classes, 3000 competitors |
| Clients | 50 standings, 5 passings, 5 competitor, 1 search |
| Measured | 120 s after 10 s warm-up |

## Response times (ms)

| Operation | Requests | 200 | 304 | Errors | Median | 95 % | 99 % | Max |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| competitor | 300 | 300 | 0 | 0 | 2.0 | 4.2 | 5.9 | 7.1 |
| passings | 600 | 600 | 0 | 0 | 2.1 | 5.1 | 17.1 | 22.7 |
| search | 24 | 24 | 0 | 0 | 3.7 | 7.8 | 7.9 | 7.9 |
| standings | 3960 | 3943 | 17 | 0 | 2.5 | 5.3 | 7.3 | 23.6 |
| standings+splits | 2040 | 2040 | 0 | 0 | 3.6 | 6.3 | 9.4 | 24.9 |

## Read models and cache (/api/v1/status/api, change during the run)

| Value | Before | After |
|---|--:|--:|
| builds | 0 | 100 |
| failures | 0 | 0 |
| stale_answers | 0 | 0 |
| waits | 0 | 0 |
| build_ms_avg | 0 | 0 |
| build_ms_max | 0 | 3 |
| lock_ms_avg | 0 | 0 |
| lock_ms_max | 0 | 3 |
| data_version | 0 | 0 |
| hits | 0 | 6450 |
| misses | 0 | 358 |
| stores | 0 | 6808 |
| evictions | 0 | 0 |
| entries | 0 | 358 |
| bytes | 0 | 1419909 |

## Program process

CPU 10.7 s in 130 s (8 % of one core); working set 68212 -> 73040 KB.

## Acceptance (V-KUO-5)

| Limit | Result | |
|---|---|---|
| standings 95 % < 200 ms | 6.3 ms | ok |
| no errors | 0 | ok |
| lock held in a build <= 20 ms | 3 ms | ok |

Not measured in phase 2: safety, WebSocket and documents (later phases), and the result
stream through the timing connection (V-KUO-2), so the data do not change during the run.
