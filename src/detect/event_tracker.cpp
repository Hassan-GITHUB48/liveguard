#include "detect/event_tracker.hpp"

#include <algorithm>
#include <chrono>
#include <format>
#include <utility>

namespace liveguard {
namespace {

Region cover(const Region& a, const Region& b) {
    const int x = std::min(a.x, b.x);
    const int y = std::min(a.y, b.y);
    return {.x = x,
            .y = y,
            .width = std::max(a.x + a.width, b.x + b.width) - x,
            .height = std::max(a.y + a.height, b.y + b.height) - y};
}

}  // namespace

EventTracker::EventTracker(const DetectionConfig& config, Sink sink)
    : merge_window_(config.merge_window), sink_(std::move(sink)) {
    zones_.reserve(config.zones.size());
    for (const Zone& zone : config.zones) {
        zones_.push_back({.name = zone.name, .open = {}, .reported_at = {}, .unreported = {}});
    }
}

void EventTracker::update(Clock::time_point frame_time, const std::vector<Motion>& motions) {
    const std::scoped_lock lock(mutex_);
    for (ZoneState& zone : zones_) {
        if (zone.open && frame_time > zone.open->last_motion + merge_window_) {
            end(zone);
        }
    }
    for (const Motion& motion : motions) {
        add_motion(frame_time, motion);
    }
}

void EventTracker::add_motion(Clock::time_point frame_time, const Motion& motion) {
    ZoneState& zone = zones_.at(motion.zone);
    if (!zone.open) {
        zone.open = MotionEvent{.id = next_id_++,
                                .state = MotionEvent::State::kStarted,
                                .zone = zone.name,
                                .first_motion = frame_time,
                                .last_motion = frame_time,
                                .region = motion.region,
                                .current_region = motion.region,
                                .peak_magnitude = motion.magnitude};
        zone.reported_at = frame_time;
        zone.unreported.reset();
        sink_(*zone.open);
        return;
    }
    // min and max, because a slower worker may deliver an older frame after a newer one.
    MotionEvent& event = *zone.open;
    event.first_motion = std::min(event.first_motion, frame_time);
    event.last_motion = std::max(event.last_motion, frame_time);
    event.region = cover(event.region, motion.region);
    event.peak_magnitude = std::max(event.peak_magnitude, motion.magnitude);

    const Region recent = zone.unreported ? cover(*zone.unreported, motion.region) : motion.region;
    if (frame_time < zone.reported_at + kUpdateInterval) {
        zone.unreported = recent;
        return;
    }
    event.state = MotionEvent::State::kOngoing;
    event.current_region = recent;
    zone.reported_at = frame_time;
    zone.unreported.reset();
    sink_(event);
}

void EventTracker::end(ZoneState& zone) {
    if (!zone.open) {
        return;
    }
    zone.open->state = MotionEvent::State::kEnded;
    sink_(*zone.open);
    zone.open.reset();
}

void EventTracker::flush() {
    const std::scoped_lock lock(mutex_);
    for (ZoneState& zone : zones_) {
        end(zone);
    }
}

std::string describe(const MotionEvent& event) {
    const Region& r = event.region;
    const auto where = std::format("region={},{} {}x{} peak={:.1f}%", r.x, r.y, r.width, r.height,
                                   event.peak_magnitude * 100);
    if (event.state != MotionEvent::State::kEnded) {
        const char* verb = event.state == MotionEvent::State::kStarted ? "started" : "ongoing";
        return std::format("motion #{} {} in {}: {}", event.id, verb, event.zone, where);
    }
    const std::chrono::duration<double> length = event.last_motion - event.first_motion;
    return std::format("motion #{} ended in {}: lasted {:.1f}s {}", event.id, event.zone,
                       length.count(), where);
}

}  // namespace liveguard
