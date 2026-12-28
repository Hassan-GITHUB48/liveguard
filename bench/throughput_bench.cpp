#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <random>
#include <stop_token>
#include <thread>
#include <vector>

#include "app/detection.hpp"
#include "bench.hpp"
#include "core/bounded_queue.hpp"
#include "detect/motion_detector.hpp"

namespace liveguard::bench {
namespace {

// Times how long threads wait for the lock. Only one queue uses it at a time, and the lock itself
// guards the counters.
class TimedMutex {
  public:
    void lock() {
        if (!mutex_.try_lock()) {
            const auto start = Clock::now();
            mutex_.lock();
            waited += Clock::now() - start;
            ++contended;
        }
        ++locked;
    }
    void unlock() { mutex_.unlock(); }

    inline static Clock::duration waited{};
    inline static std::uint64_t contended = 0;
    inline static std::uint64_t locked = 0;

  private:
    std::mutex mutex_;
};

// 1080p pairs with slight noise and a moving block. There are enough frames (64 MB) that they do
// not all fit in the CPU cache, just as real frames arrive in fresh memory.
std::vector<FramePair> make_pairs() {
    constexpr int kWidth = 1920;
    constexpr int kHeight = 1080;
    constexpr int kFrames = 32;
    std::minstd_rand random(1);  // Fixed seed: the same frames every time.
    FramePairer pairer;
    std::vector<FramePair> pairs;
    for (int i = 0; i < kFrames; ++i) {
        Frame frame{.sequence = static_cast<std::uint64_t>(i),
                    .received_at = Clock::now(),
                    .decoded_at = {},
                    .width = kWidth,
                    .height = kHeight,
                    .luma = {}};
        frame.luma.reserve(std::size_t{kWidth} * kHeight);
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                const bool block = x / 160 == i % 12 && y / 160 == 3;
                frame.luma.push_back(static_cast<std::uint8_t>((block ? 200 : 100) + random() % 8));
            }
        }
        if (auto pair = pairer.add(std::move(frame), false)) {
            pairs.push_back(std::move(*pair));
        }
    }
    return pairs;
}

// Pushes `frames` pairs through the queue to the workers as fast as they can take them.
template <typename Mutex>
nlohmann::json time_stage(std::size_t workers, std::size_t frames) {
    const auto pairs = make_pairs();
    BoundedQueue<FramePair, Mutex> queue(Options{}.queue_capacity, OverflowPolicy::kBlock);
    std::vector<Clock::duration> busy(workers);  // One slot per worker.

    const auto start = Clock::now();
    {
        std::vector<std::jthread> threads;
        for (std::size_t i = 0; i < workers; ++i) {
            threads.emplace_back([&queue, &total = busy[i]] {
                MotionDetector detector{DetectionConfig{}};
                Clock::duration mine{};
                while (const auto pair = queue.pop()) {
                    const auto begin = Clock::now();
                    detector.detect(*pair);
                    mine += Clock::now() - begin;
                }
                total = mine;
            });
        }
        for (std::size_t i = 0; i < frames; ++i) {
            queue.push(pairs[i % pairs.size()]);
        }
        queue.close();
    }
    const auto elapsed = Clock::now() - start;

    Clock::duration work{};
    for (const auto duration : busy) {
        work += duration;
    }
    const auto count = static_cast<double>(frames);
    return {{"fps", count / to_seconds(elapsed)}, {"work_us_per_frame", to_us(work) / count}};
}

}  // namespace

nlohmann::json run_stage(const Args& args) {
    const auto workers = static_cast<std::size_t>(args.number("workers"));
    const auto frames = static_cast<std::size_t>(args.number("frames"));
    if (args.number("time-lock") == 0) {
        return time_stage<std::mutex>(workers, frames);
    }
    auto result = time_stage<TimedMutex>(workers, frames);
    result["lock_wait_us_per_frame"] = to_us(TimedMutex::waited) / static_cast<double>(frames);
    result["contended_percent"] = 100.0 * static_cast<double>(TimedMutex::contended) /
                                  static_cast<double>(TimedMutex::locked);
    return result;
}

nlohmann::json run_detect(const Args& args) {
    const auto pairs = make_pairs();
    MotionDetector detector{DetectionConfig{}};
    std::vector<Clock::duration> times;
    for (int i = 0; i < args.number("frames"); ++i) {
        const auto begin = Clock::now();
        detector.detect(pairs[static_cast<std::size_t>(i) % pairs.size()]);
        times.push_back(Clock::now() - begin);
    }
    return summarise(times);
}

// The whole pipeline, reading a file as fast as the workers allow.
nlohmann::json run_file(const Args& args) {
    const Options options{.url = args.text("url"),
                          .workers = static_cast<std::size_t>(args.number("workers")),
                          .overflow = OverflowPolicy::kBlock};
    const int frames = args.number("frames");  // Must be fewer than the file has.
    std::stop_source stop;
    int decoded = 0;
    Clock::time_point start;
    const auto totals = run_detection(
        stop.get_token(), options, DetectionConfig{}, [](const MotionEvent&) {},
        [](const PipelineStats&) {},
        [&](const AVFrame&) {
            if (++decoded == 1) {
                start = Clock::now();  // Leaves out opening the file.
            } else if (decoded == frames) {
                stop.request_stop();
            }
        });
    return {{"fps", static_cast<double>(totals.processed) / to_seconds(Clock::now() - start)},
            {"processed", totals.processed}};
}

}  // namespace liveguard::bench
