# LiveGuard

[![CI](https://github.com/Hassan-GITHUB48/liveguard/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Hassan-GITHUB48/liveguard/actions/workflows/ci.yml)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](CMakeLists.txt)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

**A real-time CCTV stream analyser in C++20: it decodes a live camera stream, detects motion in the
zones you define, and shows alerts on a web page as they happen.**

![A car drives in: a red box marks the motion and a new row appears in the table](docs/demo.gif)

## Problem

My first project, the CCTV Incident Summariser, reviews recorded footage after the
fact: upload a clip, get an incident report. That's useful the next morning, but it
can't tell anyone something is happening *now*.

LiveGuard is the live half. It watches a camera stream as it arrives and raises an
alert within tens of milliseconds of receiving a frame when something moves in a zone
you care about. The hard parts are keeping up with the stream without falling behind,
deciding what to drop when the system is overloaded, and shutting down cleanly while
threads are mid-frame. I built it in C++ to work on those problems directly and measure
the key decisions.

## Architecture

```mermaid
flowchart TB
    camera["RTSP camera"] -->|H.264| ingest["Ingest thread<br/>receive, decode, reconnect"]
    ingest -->|frame pairs| queue[["Bounded queue<br/>drop-oldest or block"]]
    queue --> workers["Worker threads<br/>motion per zone"]
    workers --> tracker["Event tracker<br/>merges motion into events"]
    tracker -->|events| server["Server thread<br/>HTTP + WebSocket"]
    ingest -->|stats| server
    ingest -.->|latest picture only| snapshots["Snapshot thread<br/>JPEG, low priority"]
    snapshots -.-> server
    server --> page["Dashboard"]
```

## Benchmarks

1080p H.264 on an Apple M4 MacBook Air, median of 3 runs.

| | |
|---|---|
| Alert latency, live 25 fps stream | p50 7.9 ms, p95 18.5 ms, p99 22.8 ms |
| Whole pipeline, reading a file at full speed | 386 fps, the same with 1 to 8 workers |
| Detection only, fed from memory, 1 / 2 / 4 / 8 workers | 5,976 / 11,567 / 20,621 / 29,950 fps |
| Overloaded, `drop-oldest` | drops 36% of frames, stays 5 ms behind the camera |
| Overloaded, `block` | drops nothing, 4.8 s behind the camera after 14 s |
| Detection of one frame, before and after optimising | 540 µs → 161 µs |

- **Latency starts when a frame has been fully received.** It does not include the camera or the
  network. It ends when the alert is handed to the server.
- **Throughput is decode-bound.** One thread decodes the stream, so more workers do not make the whole
  pipeline faster, and neither did the faster detection. They only help when detection is the slow part.
- Latency drifts between sessions. Another session with the same setup gave p50 10.1 ms and p99 29.6 ms.
- "Overloaded" means that the workers were slowed on purpose to handle 16.7 of 25 frames per second.

![Throughput by worker count](bench/results/throughput.svg)

Method, machine and all results: [bench/results/results.md](bench/results/results.md).

## Design decisions

- **Old frames are dropped by default.** For live alerts, a recent frame is worth more than an old one.
  `--overflow block` keeps every queued frame, but falls further and further behind.
- **The queue uses a mutex, not a lock-free design.** I measured it first: waiting for the lock takes at
  most 0.3% of the detection time, under far more load than one camera.
- **Workers get pairs of frames.** Motion is the difference between two frames, so a pair is all a
  worker needs. Workers share no frame history and can finish in any order.
- **One thread owns all connections.** Workers hand it a message and never wait for the network. A
  client that stops reading is disconnected.
- **The preview cannot slow down detection.** The snapshot thread holds one waiting picture, and a newer
  one replaces it.
- **The decoder favours latency over throughput.** FFmpeg could decode several frames at once, but each
  extra thread delays the output by a frame.
- **No OpenCV.** Comparing 8x8 pixel cells is enough to ignore noise and locate motion. The cost is that
  camera shake and sudden light changes also count as motion.
- **Every pull request is checked** with 77 tests, also under AddressSanitizer, UBSan and
  ThreadSanitizer, plus clang-tidy.

## Setup

On macOS, with Docker running. The test stream loops a public clip, so no camera is needed.

```sh
brew install cmake ninja pkgconf ffmpeg
git clone https://github.com/Hassan-GITHUB48/liveguard.git && cd liveguard
cmake --preset release && cmake --build --preset release
scripts/test-stream.sh start
./build/release/liveguard rtsp://localhost:8554/cam1 --config config/parking-lot.json
```

Then open <http://127.0.0.1:8080>. Ctrl-C stops the program, and `scripts/test-stream.sh stop` the stream.

On Ubuntu 24.04, replace the first command with:

```sh
sudo apt-get install cmake ninja-build pkg-config g++ ffmpeg \
  libavformat-dev libavcodec-dev libavutil-dev libswscale-dev
```

Options, zones, the WebSocket messages and the benchmarks are in [docs/reference.md](docs/reference.md).

## How I built this

I designed LiveGuard and used [Claude Code](https://claude.com/claude-code) as a pair programmer. I
reviewed and tested every pull request before merging it.

## What I'd do next

- **Smarter detection.** Motion detection reacts to camera shake and lighting changes.
  Next steps are image stabilisation and a background model, or running a small
  object detector only on frames where motion fires.
- **Multiple cameras.** Decoding is the bottleneck at about 386 fps on one thread.
  One decoder per camera feeding a shared worker pool would scale to several streams.
- **Hardware decoding.** Use VideoToolbox (macOS) or NVDEC to take decoding off the
  CPU, which is the step that currently limits throughput.
- **Event history and auth.** Store events so the dashboard can show the past, and
  add login so it can run beyond localhost.
- **Connect the two projects.** Send LiveGuard's alerts to the CCTV Summariser so
  each live alert gets a written incident report.

## Credits

Test clip: [person-bicycle-car-detection](https://github.com/intel-iot-devkit/sample-videos) by
Intel IoT DevKit, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), re-encoded without audio.
