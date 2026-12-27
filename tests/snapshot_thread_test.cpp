#include "ingest/snapshot_thread.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <latch>
#include <stop_token>
#include <string>

#include "app/pipeline.hpp"
#include "ingest/video_stream.hpp"
#include "test_clip.hpp"

namespace {

using namespace std::chrono_literals;
using liveguard::FramePair;
using liveguard::Options;
using liveguard::OverflowPolicy;
using liveguard::Snapshot;
using liveguard::SnapshotThread;
using liveguard::VideoStream;
using liveguard::testing::TestClip;

TEST(SnapshotThread, MakesAJpegOfThePicture) {
    const TestClip clip(1, [](int) {
        return std::string(std::size_t{TestClip::kWidth} * TestClip::kHeight, '\xC8');
    });
    VideoStream stream(clip.url(), std::stop_token{}, 1s);
    const auto frame = stream.next();
    ASSERT_TRUE(frame);

    std::promise<Snapshot> made;
    auto result = made.get_future();
    SnapshotThread snapshots(1h, [&](Snapshot snapshot) { made.set_value(std::move(snapshot)); });
    snapshots.offer(*frame->picture);
    snapshots.offer(*frame->picture);  // Too soon. A second set_value would throw and be logged.
    ASSERT_EQ(result.wait_for(10s), std::future_status::ready);
    const Snapshot snapshot = result.get();
    EXPECT_EQ(snapshot.width, TestClip::kWidth);
    EXPECT_EQ(snapshot.height, TestClip::kHeight);

    // Read it back with FFmpeg.
    const auto path = std::filesystem::path(clip.url()).replace_extension(".jpg");
    std::ofstream(path, std::ios::binary) << snapshot.jpeg;
    VideoStream jpeg(path.string(), std::stop_token{}, 1s);
    std::filesystem::remove(path);
    EXPECT_EQ(jpeg.description(), "mjpeg 64x48");
    const auto decoded = jpeg.next();
    ASSERT_TRUE(decoded);
    // 200 on video's scale of 16 to 235 is 214 on JPEG's scale of 0 to 255.
    EXPECT_NEAR(decoded->picture->data[0][0], 214, 2);
}

// The snapshot thread hangs in the middle of a snapshot. The pipeline must still process every
// frame. If anything in it waited for a snapshot, this test would hang until its timeout.
TEST(SnapshotThread, CannotBlockThePipeline) {
    std::latch snapshot_started(1);
    std::latch pipeline_finished(1);
    std::atomic<int> snapshots_made = 0;
    SnapshotThread snapshots(0ms, [&](const Snapshot&) {
        if (++snapshots_made == 1) {
            snapshot_started.count_down();
            pipeline_finished.wait();
        }
    });

    const TestClip clip(100);
    std::stop_source stop;
    std::atomic<int> seen = 0;
    const auto handle = [&](const FramePair&) {
        snapshot_started.wait();  // From here on, the snapshot thread is stuck.
        if (++seen == 90) {
            stop.request_stop();
        }
    };
    const auto totals = liveguard::run_pipeline(
        stop.get_token(), Options{.url = clip.url(), .overflow = OverflowPolicy::kBlock},
        [&] { return handle; }, [](const liveguard::PipelineStats&) {},
        [&](const AVFrame& picture) { snapshots.offer(picture); });

    EXPECT_GE(totals.processed, 90U);
    EXPECT_EQ(totals.dropped, 0U);
    EXPECT_EQ(snapshots_made, 1) << "the snapshot thread was not stuck, so this proves nothing";
    pipeline_finished.count_down();
}

}  // namespace
