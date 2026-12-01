# REST API load test: 2026-12-01b-relay-single-proxy-same

| | |
|---|---|
| Time | 2026-12-01 01:15 |
| API | http://127.0.0.1:8090 (proxy) |
| Domain | relay, 1 classes, 3000 teams |
| Clients | 50 standings (all on the largest class), 5 passings, 5 competitor, 1 search |
| Measured | 120 s after 10 s warm-up |

## Response times (ms)

| Operation | Requests | 200 | 304 | Errors | Median | 95 % | 99 % | Max |
|---|--:|--:|--:|--:|--:|--:|--:|--:|
| passings | 600 | 600 | 0 | 0 | 3.2 | 24.6 | 37.6 | 60.6 |
| search | 24 | 24 | 0 | 0 | 50.2 | 79.2 | 87.4 | 87.4 |
| standings | 3960 | 3933 | 27 | 0 | 8.4 | 54.8 | 84.2 | 128.3 |
| standings+splits | 2041 | 2018 | 23 | 0 | 25.9 | 79.8 | 104.1 | 157.1 |
| team leg | 300 | 300 | 0 | 0 | 3.0 | 36.3 | 54.7 | 71.0 |

## Read models and cache (/api/v1/status/api, change during the run)

| Value | Before | After |
|---|--:|--:|
| builds | 0 | 3 |
| failures | 0 | 0 |
| stale_answers | 0 | 0 |
| waits | 0 | 0 |
| build_ms_avg | 0 | 11 |
| build_ms_max | 0 | 12 |
| lock_ms_avg | 0 | 1 |
| lock_ms_max | 0 | 2 |
| data_version | 0 | 0 |
| hits | 0 | 6455 |
| misses | 0 | 319 |
| stores | 0 | 718 |
| evictions | 0 | 0 |
| entries | 0 | 319 |
| bytes | 0 | 4152404 |

## Program process

CPU 38.7 s in 130 s (30 % of one core); working set 43844 -> 57968 KB.

## Acceptance (V-KUO-5)

| Limit | Result | |
|---|---|---|
| standings 95 % < 200 ms | 79.8 ms | ok |
| no errors | 0 | ok |
| lock held in a build <= 20 ms | 2 ms | ok |

Not measured in phase 2: safety, WebSocket and documents (later phases), and the result
stream through the timing connection (V-KUO-2), so the data do not change during the run.
