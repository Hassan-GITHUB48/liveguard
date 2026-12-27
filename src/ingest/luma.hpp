#pragma once

#include <cstdint>

#include "core/frame.hpp"
#include "ingest/video_stream.hpp"

namespace liveguard {

// Copies the brightness plane out of FFmpeg's buffer. Cameras send YUV video, so this is
// already the greyscale image and needs no colour conversion.
// Throws StreamError if the pixel format has no 8-bit luma plane.
Frame copy_luma(const DecodedFrame& decoded, std::uint64_t sequence);

}  // namespace liveguard
