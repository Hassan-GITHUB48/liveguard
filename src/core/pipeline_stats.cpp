#include "core/pipeline_stats.hpp"

#include <chrono>
#include <format>

namespace liveguard {

std::string describe(const PipelineStats& stats) {
    const auto ms = [](Clock::duration d) {
        return std::chrono::duration<double, std::milli>(d).count();
    };
    const StreamReport& stream = stats.stream;
    return std::format(
        "fps={:.1f} decode_ms p50={:.2f} p95={:.2f} max={:.2f} queue={}/{} processed={} dropped={}",
        stream.fps, ms(stream.decode_p50), ms(stream.decode_p95), ms(stream.decode_max),
        stats.queue_depth, stats.queue_capacity, stats.processed, stats.dropped);
}

}  // namespace liveguard
