#!/usr/bin/env bash
# Starts or stops the fake camera at rtsp://localhost:8554/cam1
#   scripts/test-stream.sh [start|stop]
set -euo pipefail
cd "$(dirname "$0")/.."

# Parking lot clip: Intel IoT DevKit sample-videos, CC BY 4.0. Pinned by checksum.
CLIP_URL=https://github.com/intel-iot-devkit/sample-videos/raw/master/person-bicycle-car-detection.mp4
CLIP_SHA256=452b11b7e0efbd019f1d9570d0c790e90416ad4ad29eec6003872d08443140ef

prepare_clip() {
    [[ -f media/test.mp4 ]] && return
    mkdir -p media
    echo "downloading test clip"
    curl -fsSL -o media/source.mp4 "$CLIP_URL"
    echo "$CLIP_SHA256  media/source.mp4" | shasum -a 256 -c - >/dev/null
    # No audio and no B-frames, like a low-latency camera. A keyframe every 2 s (24 frames at
    # 12 fps) limits how long a new viewer waits for a picture.
    ffmpeg -hide_banner -loglevel error -y -i media/source.mp4 -an \
        -c:v libx264 -preset veryfast -bf 0 -g 24 -pix_fmt yuv420p media/partial.mp4
    mv media/partial.mp4 media/test.mp4
}

case "${1:-start}" in
    start)
        prepare_clip
        docker compose up -d
        echo "streaming at rtsp://localhost:8554/cam1"
        ;;
    stop) docker compose down ;;
    *)
        echo "usage: $0 [start|stop]" >&2
        exit 1
        ;;
esac
