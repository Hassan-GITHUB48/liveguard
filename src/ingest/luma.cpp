#include "ingest/luma.hpp"

extern "C" {
#include <libavutil/pixdesc.h>
}

namespace liveguard {
namespace {

bool has_8bit_luma_plane(int format) {
    const AVPixFmtDescriptor* desc = av_pix_fmt_desc_get(static_cast<AVPixelFormat>(format));
    constexpr std::uint64_t kNotLuma =
        AV_PIX_FMT_FLAG_RGB | AV_PIX_FMT_FLAG_PAL | AV_PIX_FMT_FLAG_HWACCEL;
    return desc != nullptr && (desc->flags & kNotLuma) == 0 && desc->comp[0].plane == 0 &&
           desc->comp[0].depth == 8 && desc->comp[0].step == 1;
}

}  // namespace

Frame copy_luma(const DecodedFrame& decoded, std::uint64_t sequence) {
    const AVFrame& picture = *decoded.picture;
    if (!has_8bit_luma_plane(picture.format)) {
        throw StreamError("unsupported pixel format");
    }

    Frame frame{.sequence = sequence,
                .received_at = decoded.received_at,
                .decoded_at = decoded.decoded_at,
                .width = picture.width,
                .height = picture.height,
                .luma = {}};
    frame.luma.reserve(static_cast<std::size_t>(picture.width) *
                       static_cast<std::size_t>(picture.height));
    // FFmpeg pads rows for alignment, so copy row by row: linesize is the stride, not the width.
    const std::uint8_t* row = picture.data[0];
    for (int y = 0; y < picture.height; ++y, row += picture.linesize[0]) {
        frame.luma.insert(frame.luma.end(), row, row + picture.width);
    }
    return frame;
}

}  // namespace liveguard
