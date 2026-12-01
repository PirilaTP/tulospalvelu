# REST API load test: 2026-12-01b-relay-single-direct-same

| | |
|---|---|
| Time | 2026-12-01 01:13 |
| API | http://127.0.0.1:8080 (direct) |
| Domain | relay, 1 classes, 3000 teams |
| Clients | 50 standings (all on the largest class), 5 passings, 5 competitor, 1 search |
| Measured | 120 s after 10 s warm-up |

## Response times (ms)

| Operation | Requests | 200 | 304 | Errors | Median | 95 % | 99 % | Max |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| passings | 600 | 600 | 0 | 0 | 2.8 | 39.5 | 51.7 | 86.4 |
| search | 24 | 24 | 0 | 0 | 4.4 | 34.2 | 50.7 | 50.7 |
| standings | 3960 | 3960 | 0 | 0 | 6.5 | 42.4 | 65.9 | 104.0 |
| standings+splits | 2041 | 2041 | 0 | 0 | 19.8 | 64.2 | 84.7 | 118.5 |
| team leg | 300 | 300 | 0 | 0 | 1.8 | 6.7 | 18.3 | 29.7 |

## Read models and cache (/api/v1/status/api, change during the run)

| Value | Before | After |
|---|--:|--:|
| builds | 0 | 3 |
| failures | 0 | 0 |
| stale_answers | 0 | 0 |
| waits | 0 | 0 |
| build_ms_avg | 0 | 13 |
| build_ms_max | 0 | 14 |
| lock_ms_avg | 0 | 1 |
| lock_ms_max | 0 | 1 |
| data_version | 0 | 0 |
| hits | 0 | 6505 |
| misses | 0 | 319 |
| stores | 0 | 717 |
| evictions | 0 | 0 |
| entries | 0 | 319 |
| bytes | 0 | 4152404 |

## Program process

CPU 37.8 s in 130 s (29 % of one core); working set 52324 -> 66168 KB.

## Acceptance (V-KUO-5)

| Limit | Result | |
|---|---|---|
| standings 95 % < 200 ms | 64.2 ms | ok |
| no errors | 0 | ok |
| lock held in a build <= 20 ms | 1 ms | ok |

Not measured in phase 2: safety, WebSocket and documents (later phases), and the result
stream through the timing connection (V-KUO-2), so the data do not change during the run.
