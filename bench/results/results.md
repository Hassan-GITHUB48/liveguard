# Benchmark results

Written by `bench/run.py`; every number is the median of 3 runs. All runs are in [raw.json](raw.json).

| Machine |  |
|---|---|
| compiler | Apple clang version 21.0.0 (clang-2100.0.123.102), -O3 |
| CPU | Apple M4 (4 performance + 6 efficiency cores, model Mac16,12) |
| date | 2026-12-28 |
| FFmpeg | 9.1 |
| load average before | 2.9 |
| memory | 16 GB |
| OS | macOS 26.6.2 |
| power | mains |

Measured at commit: latency 5cc6c77, overload 5cc6c77, throughput 0b3cc77, queue 0b3cc77, optimisation 0b3cc77.

## Latency, frame received to alert

One 1080p H.264 stream at 25 fps, 2 workers. The clock starts when the frame's packet has fully arrived, so camera and network delay are **not** included. It stops when the alert has been handed to the server, or when it reaches a WebSocket client on the same machine that stands in for an open page. Every frame raises an alert: about 500 per run.

| Dashboard page | Clock stops | p50 ms | p95 ms | p99 ms | max ms | CPU, % of one core |
|---|---|---|---|---|---|---|
| closed | alert published | 7.9 | 18.5 | 22.8 | 25.1 | 22 |
| open | alert published | 7.7 | 17.8 | 22.6 | 25.3 | 22 |
| open | alert at the page | 7.8 | 17.9 | 22.7 | 25.4 | 22 |

Decoding is most of it: the median frame takes 7.0 ms to decode. That is much slower than when decoding a file at full speed, probably because macOS runs a mostly idle program on slower clocks or cores (not verified). These numbers also drift between sessions: 15 minutes earlier, the same setup with the page closed gave p50 10.1, p95 23.1 and p99 29.6 ms. So compare only numbers within one table. With a page open, the CPU figure includes the test client.

## Overload

The same stream, with each of the 2 workers slowed to at least 120 ms per frame, so they can handle at most 16.7 of the 25 frames per second. Queue capacity 8, measured after 14 s.

| Policy | Dropped | Alert p50 ms | Alert p99 ms | Decoder behind the camera |
|---|---|---|---|---|
| drop-oldest | 36% | 428.3 | 598.0 | 5 ms |
| block | 0% | 690.2 | 758.0 | 4,819 ms |

Alert times still start when a frame is received. With `block`, frames also wait unread before that, which is the last column. The workers handle only two thirds of the frames, so it grows by about 1 s for every 3 s of overload.

## Throughput by worker count

1080p frames per second. "Whole pipeline" decodes a file as fast as it can. "Detection only" feeds the same queue and workers from memory.

![Throughput by worker count](throughput.svg)

| Workers | Whole pipeline | Detection only |
|---|---|---|
| 1 | 386 | 5,976 |
| 2 | 387 | 11,567 |
| 4 | 386 | 20,621 |
| 8 | 385 | 29,950 |

## Is the mutex queue a bottleneck?

Time spent waiting for the queue's lock, with frames fed from memory as fast as the workers take them, which is far more pressure than one camera.

| Workers | Lock wait per frame, µs | Detection per frame, µs | Lock wait / detection | Lock taken by another thread |
|---|---|---|---|---|
| 1 | 0.000 | 168 | 0.000% | 0.0% |
| 2 | 0.011 | 175 | 0.006% | 0.2% |
| 4 | 0.582 | 191 | 0.304% | 3.3% |
| 8 | 0.226 | 263 | 0.086% | 1.7% |

## Optimisation: the pixel loop in the motion detector

|  | Before | After | After / before |
|---|---|---|---|
| Detection, one 1080p frame, one thread, p50 µs | 540 | 161 | 0.30x |
| Detection only, 4 workers, fps | 6,821 | 20,669 | 3.03x |
| Whole pipeline from a file, 2 workers, fps | 386 | 389 | 1.01x |
| Live stream, alert p50 ms | 8.7 | 7.8 | 0.89x |
| Live stream, CPU % of one core | 24.3 | 21.8 | 0.90x |

The whole pipeline is no faster, because decoding on one thread limits it. The gain is spare worker time. The live-stream rows differ by less than the same setup drifts between sessions, so they are weak evidence.
