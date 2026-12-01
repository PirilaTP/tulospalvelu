# REST API load test: 2026-12-01-relay-single-proxy-same

| | |
|---|---|
| Time | 2026-12-01 00:58 |
| API | http://127.0.0.1:8090 (proxy) |
| Domain | relay, 1 classes, 3000 teams |
| Clients | 50 standings (all on the largest class), 5 passings, 5 competitor, 1 search |
| Measured | 120 s after 10 s warm-up |

## Response times (ms)

| Operation | Requests | 200 | 304 | Errors | Median | 95 % | 99 % | Max |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| passings | 600 | 600 | 0 | 0 | 3.8 | 38.6 | 50.0 | 80.0 |
| search | 24 | 24 | 0 | 0 | 11.8 | 44.1 | 51.8 | 51.8 |
| standings | 3961 | 3954 | 7 | 0 | 8.3 | 50.5 | 70.2 | 99.9 |
| standings+splits | 2041 | 2023 | 18 | 0 | 23.0 | 74.8 | 95.3 | 131.0 |
| team leg | 300 | 300 | 0 | 0 | 2.8 | 17.9 | 24.8 | 36.2 |

## Read models and cache (/api/v1/status/api, change during the run)

| Value | Before | After |
|---|--:|--:|
| builds | 0 | 3 |
| failures | 0 | 0 |
| stale_answers | 0 | 0 |
| waits | 0 | 0 |
| build_ms_avg | 0 | 15 |
| build_ms_max | 0 | 22 |
| lock_ms_avg | 0 | 12 |
| lock_ms_max | 0 | 20 |
| data_version | 0 | 0 |
| hits | 0 | 6480 |
| misses | 0 | 319 |
| stores | 0 | 717 |
| evictions | 0 | 0 |
| entries | 0 | 319 |
| bytes | 0 | 4152404 |

## Program process

CPU 38.1 s in 130 s (29 % of one core); working set 43808 -> 58016 KB.

## Acceptance (V-KUO-5)

| Limit | Result | |
|---|---|---|
| standings 95 % < 200 ms | 74.8 ms | ok |
| no errors | 0 | ok |
| lock held in a build <= 20 ms | 20 ms | ok |

Not measured in phase 2: safety, WebSocket and documents (later phases), and the result
stream through the timing connection (V-KUO-2), so the data do not change during the run.
