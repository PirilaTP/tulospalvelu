# REST API load test: 2026-12-01-relay-single-direct-same

| | |
|---|---|
| Time | 2026-12-01 00:53 |
| API | http://127.0.0.1:8080 (direct) |
| Domain | relay, 1 classes, 3000 teams |
| Clients | 50 standings (all on the largest class), 5 passings, 5 competitor, 1 search |
| Measured | 120 s after 10 s warm-up |

## Response times (ms)

| Operation | Requests | 200 | 304 | Errors | Median | 95 % | 99 % | Max |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| passings | 600 | 600 | 0 | 0 | 1.9 | 19.2 | 34.2 | 46.6 |
| search | 24 | 24 | 0 | 0 | 51.4 | 77.9 | 89.5 | 89.5 |
| standings | 3960 | 3959 | 1 | 0 | 6.6 | 48.7 | 72.3 | 154.1 |
| standings+splits | 2041 | 2040 | 1 | 0 | 20.6 | 70.5 | 98.0 | 137.0 |
| team leg | 300 | 300 | 0 | 0 | 2.0 | 8.5 | 19.2 | 33.2 |

## Read models and cache (/api/v1/status/api, change during the run)

| Value | Before | After |
|---|--:|--:|
| builds | 0 | 3 |
| failures | 0 | 0 |
| stale_answers | 0 | 0 |
| waits | 0 | 0 |
| build_ms_avg | 0 | 12 |
| build_ms_max | 0 | 13 |
| lock_ms_avg | 0 | 8 |
| lock_ms_max | 0 | 10 |
| data_version | 0 | 0 |
| hits | 0 | 6504 |
| misses | 0 | 319 |
| stores | 0 | 718 |
| evictions | 0 | 0 |
| entries | 0 | 319 |
| bytes | 0 | 4152404 |

## Program process

CPU 39.8 s in 130 s (31 % of one core); working set 43772 -> 58332 KB.

## Acceptance (V-KUO-5)

| Limit | Result | |
|---|---|---|
| standings 95 % < 200 ms | 70.5 ms | ok |
| no errors | 0 | ok |
| lock held in a build <= 20 ms | 10 ms | ok |

Not measured in phase 2: safety, WebSocket and documents (later phases), and the result
stream through the timing connection (V-KUO-2), so the data do not change during the run.
