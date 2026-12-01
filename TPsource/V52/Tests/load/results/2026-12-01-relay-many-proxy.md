# REST API load test: 2026-12-01-relay-many-proxy

| | |
|---|---|
| Time | 2026-12-01 00:55 |
| API | http://127.0.0.1:8090 (proxy) |
| Domain | relay, 100 classes, 3000 teams |
| Clients | 50 standings, 5 passings, 5 competitor, 1 search |
| Measured | 120 s after 10 s warm-up |

## Response times (ms)

| Operation | Requests | 200 | 304 | Errors | Median | 95 % | 99 % | Max |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| passings | 600 | 600 | 0 | 0 | 3.1 | 5.6 | 9.1 | 24.7 |
| search | 24 | 24 | 0 | 0 | 6.1 | 18.4 | 22.5 | 22.5 |
| standings | 3960 | 3911 | 49 | 0 | 3.9 | 7.5 | 20.1 | 28.4 |
| standings+splits | 2040 | 2040 | 0 | 0 | 4.9 | 8.1 | 21.5 | 27.7 |
| team leg | 300 | 300 | 0 | 0 | 3.4 | 5.9 | 9.1 | 24.0 |

## Read models and cache (/api/v1/status/api, change during the run)

| Value | Before | After |
|---|--:|--:|
| builds | 0 | 233 |
| failures | 0 | 0 |
| stale_answers | 0 | 0 |
| waits | 0 | 0 |
| build_ms_avg | 0 | 0 |
| build_ms_max | 0 | 2 |
| lock_ms_avg | 0 | 0 |
| lock_ms_max | 0 | 2 |
| data_version | 0 | 0 |
| hits | 0 | 6406 |
| misses | 0 | 366 |
| stores | 0 | 6772 |
| evictions | 0 | 0 |
| entries | 0 | 366 |
| bytes | 0 | 1490435 |

## Program process

CPU 10.5 s in 130 s (8 % of one core); working set 46072 -> 53944 KB.

## Acceptance (V-KUO-5)

| Limit | Result | |
|---|---|---|
| standings 95 % < 200 ms | 8.1 ms | ok |
| no errors | 0 | ok |
| lock held in a build <= 20 ms | 2 ms | ok |

Not measured in phase 2: safety, WebSocket and documents (later phases), and the result
stream through the timing connection (V-KUO-2), so the data do not change during the run.
