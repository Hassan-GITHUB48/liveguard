#include "ingest/luma.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <new>

namespace {

using liveguard::DecodedFrame;
using liveguard::FramePtr;

FramePtr make_picture(AVPixelFormat format, int width, int height) {
    FramePtr picture(av_frame_alloc());
    picture->format = format;
    picture->width = width;
    picture->height = height;
    if (av_frame_get_buffer(picture.get(), 64) < 0) {
        throw std::bad_alloc();
    }
    return picture;
}

TEST(CopyLuma, RemovesRowPadding) {
    const auto picture = make_picture(AV_PIX_FMT_YUV420P, 50, 4);
    const int stride = picture->linesize[0];
    ASSERT_GT(stride, 50);  // Otherwise this test proves nothing.
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < stride; ++x) {
            const int pixel = x < 50 ? y * 50 + x : 255;
            picture->data[0][y * stride + x] = static_cast<std::uint8_t>(pixel);
        }
    }

    const auto frame = liveguard::copy_luma(
        DecodedFrame{
            .picture = picture.get(), .received_at = {}, .decoded_at = {}, .starts_stream = true},
        7);

    EXPECT_EQ(frame.sequence, 7U);
    EXPECT_EQ(frame.width, 50);
    EXPECT_EQ(frame.height, 4);
    ASSERT_EQ(frame.luma.size(), 200U);
    for (std::size_t i = 0; i < frame.luma.size(); ++i) {
        ASSERT_EQ(frame.luma[i], i);
    }
}

TEST(CopyLuma, RejectsFormatsWithoutALumaPlane) {
    const auto picture = make_picture(AV_PIX_FMT_RGB24, 8, 8);
    const DecodedFrame decoded{
        .picture = picture.get(), .received_at = {}, .decoded_at = {}, .starts_stream = true};
    EXPECT_THROW(liveguard::copy_luma(decoded, 0), liveguard::StreamError);
}

}  // namespace
