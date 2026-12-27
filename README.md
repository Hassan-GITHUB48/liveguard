# LiveGuard

[![CI](https://github.com/Hassan-GITHUB48/liveguard/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Hassan-GITHUB48/liveguard/actions/workflows/ci.yml)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](CMakeLists.txt)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

A real-time CCTV stream analyser in modern C++. Work in progress: so far it
connects to an RTSP stream, decodes it, and detects motion on worker threads fed by a bounded
queue. It reconnects when the stream drops. Events go to the log; there is no web page yet.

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
./build/debug/liveguard rtsp://localhost:8554/cam1 --config config/parking-lot.json   # Ctrl-C to stop
scripts/test-stream.sh stop
```

Motion is reported once when it starts and once when it ends:

```text
11:08:32.311 motion #1 started in driveway: region=592,200 48x96 peak=0.8%
11:08:35.787 motion #1 ended in driveway: lasted 1.4s region=592,176 152x120 peak=0.9%
```

### Detection zones

`--config` takes a JSON file, such as [config/parking-lot.json](config/parking-lot.json). Without
one, the whole frame is a single zone.

| Key | Meaning | Default |
|---|---|---|
| `pixel_threshold` | How much a pixel's brightness (0 to 255) must change | 25 |
| `merge_window_ms` | Motion this soon after the last motion in a zone joins the same event | 2000 |
| `zones[].name` | Name shown in events | required |
| `zones[].polygon` | Corners as `[x, y]` fractions of the frame, 0 to 1 | required |
| `zones[].min_magnitude` | Fraction of the zone that must change | 0.002 |

Detection compares consecutive frames, so it also reacts to camera shake and sudden lighting
changes. On the test clip, expect a false event from a small camera shake, and more each time the
clip jumps back to its start.

### Overload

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
