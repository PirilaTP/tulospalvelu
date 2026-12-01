# REST API load test: 2026-12-01-relay-many-direct

| | |
|---|---|
| Time | 2026-12-01 00:51 |
| API | http://127.0.0.1:8080 (direct) |
| Domain | relay, 100 classes, 3000 teams |
| Clients | 50 standings, 5 passings, 5 competitor, 1 search |
| Measured | 120 s after 10 s warm-up |

## Response times (ms)

| Operation | Requests | 200 | 304 | Errors | Median | 95 % | 99 % | Max |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| passings | 600 | 600 | 0 | 0 | 2.0 | 4.3 | 6.4 | 19.9 |
| search | 24 | 24 | 0 | 0 | 4.5 | 7.2 | 7.3 | 7.3 |
| standings | 3960 | 3914 | 46 | 0 | 2.6 | 5.1 | 6.8 | 27.5 |
| standings+splits | 2040 | 2029 | 11 | 0 | 3.6 | 6.1 | 7.7 | 21.0 |
| team leg | 300 | 300 | 0 | 0 | 2.1 | 3.9 | 5.4 | 7.5 |

## Read models and cache (/api/v1/status/api, change during the run)

| Value | Before | After |
|---|--:|--:|
| builds | 0 | 233 |
| failures | 0 | 0 |
| stale_answers | 0 | 0 |
| waits | 0 | 0 |
| build_ms_avg | 0 | 0 |
| build_ms_max | 0 | 7 |
| lock_ms_avg | 0 | 0 |
| lock_ms_max | 0 | 3 |
| data_version | 0 | 0 |
| hits | 0 | 6398 |
| misses | 0 | 366 |
| stores | 0 | 6764 |
| evictions | 0 | 0 |
| entries | 0 | 366 |
| bytes | 0 | 1490435 |

## Program process

CPU 10.3 s in 130 s (8 % of one core); working set 46032 -> 54208 KB.

## Acceptance (V-KUO-5)

| Limit | Result | |
|---|---|---|
| standings 95 % < 200 ms | 6.1 ms | ok |
| no errors | 0 | ok |
| lock held in a build <= 20 ms | 3 ms | ok |

Not measured in phase 2: safety, WebSocket and documents (later phases), and the result
stream through the timing connection (V-KUO-2), so the data do not change during the run.
