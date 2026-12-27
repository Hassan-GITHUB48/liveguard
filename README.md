# LiveGuard

[![CI](https://github.com/Hassan-GITHUB48/liveguard/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Hassan-GITHUB48/liveguard/actions/workflows/ci.yml)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](CMakeLists.txt)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

A real-time CCTV stream analyser in modern C++. Work in progress: so far it
connects to an RTSP stream, decodes it, and hands frames to worker threads through a bounded
queue. It reconnects when the stream drops. The workers do not detect motion yet.

## Build

macOS:

```sh
brew install cmake ninja pkgconf ffmpeg
```

Ubuntu 24.04:

```sh
sudo apt-get install cmake ninja-build pkg-config g++ \
  libavformat-dev libavcodec-dev libavutil-dev libswscale-dev
```

Then:

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Other presets: `release`, `asan` (AddressSanitizer + UBSan) and `tsan` (ThreadSanitizer).

## Run

The test stream needs Docker and the `ffmpeg` command. It loops a public clip, so no camera is needed.

```sh
scripts/test-stream.sh start
./build/debug/liveguard rtsp://localhost:8554/cam1   # Ctrl-C to stop
scripts/test-stream.sh stop
```

When the workers cannot keep up, `--overflow` decides what happens:

| Policy | When the queue is full | Trade-off |
|---|---|---|
| `drop-oldest` (default) | The oldest waiting frame is discarded | Stays close to live, loses frames |
| `block` | The decoder waits for space | Loses no queued frames, falls behind live |

To see it, slow the workers down on purpose:

```sh
./build/debug/liveguard rtsp://localhost:8554/cam1 --simulate-work-ms 500 --overflow block
```

Run `./build/debug/liveguard` with no arguments to list every option.

Test clip: [person-bicycle-car-detection](https://github.com/intel-iot-devkit/sample-videos) by
Intel IoT DevKit, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), re-encoded without audio.

## Format

Format before committing:

```sh
git ls-files '*.cpp' '*.hpp' | xargs clang-format -i
```
