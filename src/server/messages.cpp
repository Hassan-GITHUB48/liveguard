#include "server/messages.hpp"

#include <format>
#include <nlohmann/json.hpp>
#include <utility>

namespace liveguard {
namespace {

const char* name(MotionEvent::State state) {
    switch (state) {
        case MotionEvent::State::kStarted:
            return "started";
        case MotionEvent::State::kOngoing:
            return "ongoing";
        case MotionEvent::State::kEnded:
            break;
    }
    return "ended";
}

nlohmann::json to_object(const Region& region) {
    return {{"x", region.x}, {"y", region.y}, {"width", region.width}, {"height", region.height}};
}

std::string to_utc(Clock::time_point time, const ClockPair& now) {
    const auto wall = now.wall + std::chrono::duration_cast<std::chrono::system_clock::duration>(
                                     time - now.steady);
    return std::format("{:%FT%TZ}", std::chrono::floor<std::chrono::milliseconds>(wall));
}

}  // namespace

std::string to_json(const MotionEvent& event, const ClockPair& now) {
    return nlohmann::json{{"type", "event"},
                          {"id", event.id},
                          {"state", name(event.state)},
                          {"zone", event.zone},
                          {"first_motion", to_utc(event.first_motion, now)},
                          {"last_motion", to_utc(event.last_motion, now)},
                          {"region", to_object(event.region)},
                          {"current_region", to_object(event.current_region)},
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

std::string to_json(const std::vector<Zone>& zones) {
    auto list = nlohmann::json::array();
    for (const Zone& zone : zones) {
        auto polygon = nlohmann::json::array();
        for (const Point& point : zone.polygon) {
            polygon.push_back({point.x, point.y});
        }
        list.push_back({{"name", zone.name}, {"polygon", std::move(polygon)}});
    }
    return nlohmann::json{{"type", "zones"}, {"zones", std::move(list)}}.dump();
}

std::string to_json(const Snapshot& snapshot) {
    return nlohmann::json{
        {"type", "snapshot"}, {"width", snapshot.width}, {"height", snapshot.height}}
        .dump();
}

}  // namespace liveguard
