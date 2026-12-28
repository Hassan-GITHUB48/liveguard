# LiveGuard

[![CI](https://github.com/Hassan-GITHUB48/liveguard/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Hassan-GITHUB48/liveguard/actions/workflows/ci.yml)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](CMakeLists.txt)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

A real-time CCTV stream analyser in modern C++. It connects to an RTSP stream, decodes it, detects
motion on worker threads fed by a bounded queue, and pushes events and a preview to a web page over
WebSocket.
It reconnects when the stream drops.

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

Then open <http://127.0.0.1:8080> to see live events, stats and a preview with the zones and the
current motion outlined. Use `--port` to change the port.

Motion is reported once when it starts and once when it ends. The log shows the same events,
in local time like the page:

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

### Dashboard and WebSocket

The dashboard is one HTML file built into the program. It connects to `/ws`, which sends JSON text
messages. A new connection first gets the zones, then the events that are still open.

```json
{"type": "event", "id": 1, "state": "started", "zone": "driveway",
 "first_motion": "2026-12-27T11:34:17.443Z", "last_motion": "2026-12-27T11:34:17.443Z",
 "region": {"x": 592, "y": 200, "width": 48, "height": 96},
 "current_region": {"x": 592, "y": 200, "width": 48, "height": 96}, "peak_magnitude": 0.008}
{"type": "stats", "fps": 12.0, "decode_ms": {"p50": 0.62, "p95": 1.46, "max": 1.49},
 "queue": {"depth": 1, "capacity": 8}, "processed": 275, "dropped": 0}
{"type": "zones", "zones": [{"name": "gate", "polygon": [[0, 0], [0.5, 0], [0.5, 1]]}]}
{"type": "snapshot", "width": 768, "height": 432}
```

Times in messages are UTC, and the page shows them in local time. While motion continues, its event
is sent again with the state `ongoing`, at most every 250 ms. `region` covers the whole event and
`current_region` only the latest motion. Each `snapshot` message is followed by a binary one with
the JPEG. Regions are in pixels of the `width` and `height` given there.

- Snapshots are made about once a second, and only while a page is open. A separate low-priority
  thread scales and encodes them. The decoder only leaves it a reference to the latest picture, so
  it never waits for a snapshot.
- The server listens on 127.0.0.1 only, because it has no login. It also refuses WebSocket
  connections from pages that were not served from this machine.
- A slow client misses snapshots, but no events. One that stops reading is disconnected once 1 MB is
  waiting for it. The page reconnects by itself.
- Ctrl-C ends the open events, sends them, closes every connection and joins every thread.
- Events are not stored: a page shows what happened since it was opened.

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

## Benchmarks

Results, with the machine and the method: [bench/results/results.md](bench/results/results.md).

To run them (needs Docker, `ffmpeg` and Python 3; about 5 minutes on an idle machine):

```sh
cmake --preset release && cmake --build --preset release
bench/run.py                  # Everything, or name some: latency overload throughput queue
```

`bench/run.py --before OLD_BINARY` also compares with a `liveguard_bench` built from an earlier
commit. The published comparison used commit 0758fa6, the last one before the optimisation.

## Format

Format before committing:

```sh
git ls-files '*.cpp' '*.hpp' | xargs clang-format -i
```
