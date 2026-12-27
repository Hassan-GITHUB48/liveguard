#include "server/messages.hpp"

#include <format>
#include <nlohmann/json.hpp>

namespace liveguard {
namespace {

std::string to_utc(Clock::time_point time, const ClockPair& now) {
    const auto wall = now.wall + std::chrono::duration_cast<std::chrono::system_clock::duration>(
                                     time - now.steady);
    return std::format("{:%FT%TZ}", std::chrono::floor<std::chrono::milliseconds>(wall));
}

}  // namespace

std::string to_json(const MotionEvent& event, const ClockPair& now) {
    const Region& region = event.region;
    return nlohmann::json{
        {"type", "event"},
        {"id", event.id},
        {"state", event.state == MotionEvent::State::kStarted ? "started" : "ended"},
        {"zone", event.zone},
        {"first_motion", to_utc(event.first_motion, now)},
        {"last_motion", to_utc(event.last_motion, now)},
        {"region",
         {{"x", region.x}, {"y", region.y}, {"width", region.width}, {"height", region.height}}},
        {"peak_magnitude", event.peak_magnitude}}
        .dump();
}

std::string to_json(const PipelineStats& stats) {
    const auto ms = [](Clock::duration d) {
        return std::chrono::duration<double, std::milli>(d).count();
    };
    const StreamReport& stream = stats.stream;
    return nlohmann::json{
        {"type", "stats"},
        {"fps", stream.fps},
        {"decode_ms",
         {{"p50", ms(stream.decode_p50)},
          {"p95", ms(stream.decode_p95)},
          {"max", ms(stream.decode_max)}}},
        {"queue", {{"depth", stats.queue_depth}, {"capacity", stats.queue_capacity}}},
        {"processed", stats.processed},
        {"dropped", stats.dropped}}
        .dump();
}

}  // namespace liveguard
