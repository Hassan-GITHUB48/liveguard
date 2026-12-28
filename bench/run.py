#!/usr/bin/env python3
"""Runs the benchmarks and writes bench/results.

    bench/run.py [--before OLD_BINARY] [latency] [overload] [throughput] [queue] [optimisation]
    bench/run.py report      # Only rewrite the tables and the chart from raw.json

Every configuration runs 3 times, and the tables show medians. The runs take turns (A B C, A B C,
...) instead of repeating one (A A A), so that a machine that warms up affects all of them equally.
"""

import json
import os
import platform
import statistics
import subprocess
import sys
from datetime import date
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RESULTS = ROOT / "bench/results"
BINARY = ROOT / "build/release/bench/liveguard_bench"
CLIP = ROOT / "media/bench.mp4"
STREAM = "rtsp://localhost:8554/bench"
ROUNDS = 3
WORKERS = (1, 2, 4, 8)


def output(*command):
    return subprocess.run(command, check=True, capture_output=True, text=True).stdout.strip()


def bench(name, binary=BINARY, **options):
    flags = [part for key, value in options.items() for part in (f"--{key.replace('_', '-')}", str(value))]
    return json.loads(output(str(binary), name, *flags))


def stream(binary=BINARY, page=0, overflow="drop-oldest", work=0, seconds=20):
    return bench("stream", binary, url=STREAM, workers=2, overflow=overflow, simulate_work_ms=work,
                 page=page, seconds=seconds)


def groups(before):
    """Per group: a name for each configuration, and how to run it once."""
    def file(workers, binary=BINARY):
        return lambda: bench("file", binary, url=CLIP, workers=workers, frames=1000)

    def stage(workers, binary=BINARY, lock=0):
        return lambda: bench("stage", binary, workers=workers, frames=3000, time_lock=lock)

    result = {
        "latency": {"closed": lambda: stream(), "open": lambda: stream(page=1)},
        "overload": {policy: lambda policy=policy: stream(overflow=policy, work=120, seconds=10)
                     for policy in ("drop-oldest", "block")},
        "throughput": {f"{name}-{n}": make(n) for n in WORKERS
                       for name, make in (("file", file), ("stage", stage))},
        "queue": {str(n): stage(n, lock=1) for n in WORKERS},
    }
    if before:
        result["optimisation"] = {
            f"{name}-{when}": make(binary)
            for when, binary in (("before", before), ("after", BINARY))
            for name, make in (
                ("detect", lambda b: lambda: bench("detect", b, frames=2000)),
                ("stage", lambda b: stage(4, b)),
                ("file", lambda b: file(2, b)),
                ("stream", lambda b: lambda: stream(b)),
            )
        }
    return result


def prepare():
    if not CLIP.exists():
        subprocess.run([ROOT / "scripts/test-stream.sh", "start"], check=True)  # Downloads the source.
        print("encoding the benchmark clip")
        # The test clip as a 1080p camera would send it: 25 fps, 4 Mbit/s, slight sensor noise, and a
        # box that flashes on every second frame so that every frame has motion.
        partial = CLIP.with_suffix(".partial.mp4")
        subprocess.run(
            ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-stream_loop", "2",
             "-i", ROOT / "media/source.mp4", "-an", "-vf",
             "setpts=N/25/TB,scale=1920:1080,noise=alls=6:allf=t,"
             "drawbox=w=192:h=216:color=white:t=fill:enable='mod(n,2)'",
             "-r", "25", "-c:v", "libx264", "-preset", "veryfast", "-bf", "0", "-g", "50",
             "-b:v", "4M", "-maxrate", "4M", "-bufsize", "4M", "-pix_fmt", "yuv420p", partial],
            check=True)
        partial.rename(CLIP)
    subprocess.run(["docker", "compose", "up", "-d"], cwd=ROOT, check=True, capture_output=True)


def machine():
    specs = {"date": date.today().isoformat(), "load average before": round(os.getloadavg()[0], 1),
             "FFmpeg": output("ffmpeg", "-version").split()[2]}
    if sys.platform == "darwin":
        def sysctl(name):
            return output("sysctl", "-n", name)
        specs |= {
            "CPU": f"{sysctl('machdep.cpu.brand_string')} ({sysctl('hw.perflevel0.physicalcpu')} performance + "
                   f"{sysctl('hw.perflevel1.physicalcpu')} efficiency cores, model {sysctl('hw.model')})",
            "memory": f"{int(sysctl('hw.memsize')) >> 30} GB",
            "OS": f"macOS {platform.mac_ver()[0]}",
            "power": "mains" if "AC Power" in output("pmset", "-g", "batt") else "BATTERY",
            "compiler": output("c++", "--version").splitlines()[0] + ", -O3",
        }
    else:
        specs |= {"CPU": f"{platform.processor()} ({os.cpu_count()} threads)", "OS": platform.platform()}
    return specs


def median(runs, *path):
    values = []
    for run in runs:
        for key in path:
            run = run[key]
        values.append(run)
    return statistics.median(values)


def table(header, rows):
    lines = ["| " + " | ".join(header) + " |", "|---" * len(header) + "|"]
    return "\n".join(lines + ["| " + " | ".join(str(cell) for cell in row) + " |" for row in rows]) + "\n"


def report(raw):
    text = ["# Benchmark results\n", "Written by `bench/run.py`; every number is the median of 3 runs. "
            "All runs are in [raw.json](raw.json).\n",
            table(("Machine", ""), sorted(raw["machine"].items(), key=lambda item: item[0].lower())),
            "Measured at commit: " + ", ".join(f"{name} {commit}" for name, commit in raw["commits"].items()) + ".\n"]
    ms = lambda runs, *path: f"{median(runs, *path) / 1000:.1f}"

    if group := raw.get("latency"):
        text += ["## Latency, frame received to alert\n",
                 "One 1080p H.264 stream at 25 fps, 2 workers. The clock starts when the frame's packet has fully "
                 "arrived, so camera and network delay are **not** included. It stops when the alert has been handed "
                 "to the server, or when it reaches a WebSocket client on the same machine that stands in for an "
                 "open page. Every frame raises an alert: about 500 per run.\n",
                 table(("Dashboard page", "Clock stops", "p50 ms", "p95 ms", "p99 ms", "max ms", "CPU, % of one core"),
                       [(page, where, *(ms(group[key], point, p) for p in ("p50_us", "p95_us", "p99_us", "max_us")),
                         f"{median(group[key], 'cpu_percent_of_one_core'):.0f}")
                        for page, key, where, point in (
                            ("closed", "closed", "alert published", "alert_published"),
                            ("open", "open", "alert published", "alert_published"),
                            ("open", "open", "alert at the page", "alert_at_page"))]),
                 f"Decoding is most of it: the median frame takes {ms(group['closed'], 'decode_p50_us')} ms to decode. "
                 "That is much slower than when decoding a file at full speed, probably because macOS runs a mostly idle "
                 "program on slower clocks or cores (not verified). These numbers also drift between "
                 "sessions: 15 minutes earlier, the same setup with the page closed gave p50 10.1, p95 23.1 and p99 "
                 "29.6 ms. So compare only numbers within one table. With a page open, the CPU figure "
                 "includes the test client.\n"]
    if group := raw.get("overload"):
        text += ["## Overload\n",
                 "The same stream, with each of the 2 workers slowed to at least 120 ms per frame, so they can handle "
                 "at most 16.7 of the 25 frames per second. Queue capacity 8, measured after 14 s.\n",
                 table(("Policy", "Dropped", "Alert p50 ms", "Alert p99 ms", "Decoder behind the camera"),
                       [(policy, f"{100 * statistics.median(r['dropped'] / r['queued'] for r in runs):.0f}%",
                         ms(runs, "alert_published", "p50_us"), ms(runs, "alert_published", "p99_us"),
                         f"{median(runs, 'behind_camera_ms'):,.0f} ms")
                        for policy, runs in group.items()]),
                 "Alert times still start when a frame is received. With `block`, frames also wait unread before "
                 "that, which is the last column. The workers handle only two thirds of the frames, so it grows by about 1 s "
                 "for every 3 s of overload.\n"]
    if group := raw.get("throughput"):
        fps = lambda key: f"{median(group[key], 'fps'):,.0f}"
        text += ["## Throughput by worker count\n",
                 "1080p frames per second. \"Whole pipeline\" decodes a file as fast as it can. \"Detection only\" "
                 "feeds the same queue and workers from memory.\n", "![Throughput by worker count](throughput.svg)\n",
                 table(("Workers", "Whole pipeline", "Detection only"),
                       [(n, fps(f"file-{n}"), fps(f"stage-{n}")) for n in WORKERS])]
        (RESULTS / "throughput.svg").write_text(chart(group))
    if group := raw.get("queue"):
        text += ["## Is the mutex queue a bottleneck?\n",
                 "Time spent waiting for the queue's lock, with frames fed from memory as fast as the workers take "
                 "them, which is far more pressure than one camera.\n",
                 table(("Workers", "Lock wait per frame, µs", "Detection per frame, µs", "Lock wait / detection",
                        "Lock taken by another thread"),
                       [(n, f"{median(runs, 'lock_wait_us_per_frame'):.3f}", f"{median(runs, 'work_us_per_frame'):.0f}",
                         f"{100 * statistics.median(r['lock_wait_us_per_frame'] / r['work_us_per_frame'] for r in runs):.3f}%",
                         f"{median(runs, 'contended_percent'):.1f}%") for n, runs in group.items()])]
    if group := raw.get("optimisation"):
        def row(name, key, *path, scale=1.0, digits=0):
            before, after = (median(group[f"{key}-{when}"], *path) * scale for when in ("before", "after"))
            return name, f"{before:,.{digits}f}", f"{after:,.{digits}f}", f"{after / before:.2f}x"
        text += ["## Optimisation: the pixel loop in the motion detector\n",
                 table(("", "Before", "After", "After / before"),
                       [row("Detection, one 1080p frame, one thread, p50 µs", "detect", "p50_us"),
                        row("Detection only, 4 workers, fps", "stage", "fps"),
                        row("Whole pipeline from a file, 2 workers, fps", "file", "fps"),
                        row("Live stream, alert p50 ms", "stream", "alert_published", "p50_us", scale=1e-3, digits=1),
                        row("Live stream, CPU % of one core", "stream", "cpu_percent_of_one_core", digits=1)]),
                 "The whole pipeline is no faster, because decoding on one thread limits it. The gain is spare "
                 "worker time. The live-stream rows differ by less than the same setup drifts between sessions, "
                 "so they are weak evidence.\n"]
    (RESULTS / "results.md").write_text("\n".join(text))


def chart(group):
    """Two lines on a log scale, since the two differ by more than 10 times."""
    import math
    left, right, top, bottom = 64, 560, 84, 340
    x = lambda i: left + 30 + i * (right - left - 60) / (len(WORKERS) - 1)
    y = lambda fps: bottom - (math.log10(fps) - 2) / 3 * (bottom - top)  # 100 to 100,000
    ink, muted, grid = "#191919", "#666666", "#e6e6e6"
    parts = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 760 400" width="760" '
             f'font-family="system-ui, sans-serif" font-size="13" role="img" '
             f'aria-label="Throughput by worker count">',
             '<rect width="760" height="400" fill="#ffffff"/>',
             f'<text x="{left}" y="28" font-size="16" font-weight="600" fill="{ink}">'
             'Detection scales with workers; the whole pipeline is limited by decoding</text>',
             f'<text x="{left}" y="50" fill="{muted}">1080p frames per second, log scale. Median of 3 runs.</text>']
    for tick in (100, 1000, 10_000, 100_000):
        parts += [f'<line x1="{left}" x2="{right}" y1="{y(tick):.1f}" y2="{y(tick):.1f}" stroke="{grid}"/>',
                  f'<text x="{left - 8}" y="{y(tick) + 4:.1f}" text-anchor="end" fill="{muted}">{tick:,}</text>']
    for i, workers in enumerate(WORKERS):
        parts.append(f'<text x="{x(i):.1f}" y="{bottom + 22}" text-anchor="middle" fill="{muted}">{workers}</text>')
    parts.append(f'<text x="{(left + right) / 2}" y="{bottom + 44}" text-anchor="middle" fill="{muted}">'
                 'Worker threads</text>')
    for name, key, color in (("Detection only", "stage", "#257de0"), ("Whole pipeline", "file", "#f47230")):
        values = [median(group[f"{key}-{n}"], "fps") for n in WORKERS]
        points = " ".join(f"{x(i):.1f},{y(v):.1f}" for i, v in enumerate(values))
        parts.append(f'<polyline points="{points}" fill="none" stroke="{color}" stroke-width="2" '
                     'stroke-linejoin="round" stroke-linecap="round"/>')
        for i, value in enumerate(values):
            parts.append(f'<circle cx="{x(i):.1f}" cy="{y(value):.1f}" r="5" fill="{color}" stroke="#ffffff" '
                         f'stroke-width="2"><title>{name}, {WORKERS[i]} workers: {value:,.0f} fps</title></circle>')
        parts += [f'<text x="{right + 8}" y="{y(values[-1]) - 2:.1f}" font-weight="600" fill="{ink}">{name}</text>',
                  f'<text x="{right + 8}" y="{y(values[-1]) + 15:.1f}" fill="{muted}">{values[-1]:,.0f} fps with 8</text>']
    return "\n".join(parts + ["</svg>", ""])


def main():
    arguments = sys.argv[1:]
    before = None
    if "--before" in arguments:
        at = arguments.index("--before")
        before = Path(arguments[at + 1]).resolve()
        del arguments[at:at + 2]
    RESULTS.mkdir(exist_ok=True)
    path = RESULTS / "raw.json"
    raw = json.loads(path.read_text()) if path.exists() else {}
    if arguments != ["report"]:
        available = groups(before)
        prepare()
        raw["machine"] = machine()
        for name in arguments or available:
            runs = {key: [] for key in available[name]}
            for round_number in range(ROUNDS):
                for key, run in available[name].items():
                    print(f"{name} {key}, round {round_number + 1}", flush=True)
                    runs[key].append(run())
            raw[name] = runs
            raw.setdefault("commits", {})[name] = output("git", "-C", str(ROOT), "rev-parse", "--short", "HEAD")
            path.write_text(json.dumps(raw, indent=1) + "\n")
    report(raw)


if __name__ == "__main__":
    main()
