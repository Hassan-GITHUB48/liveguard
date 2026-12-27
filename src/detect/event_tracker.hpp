#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "detect/detection_config.hpp"
#include "detect/motion_detector.hpp"

namespace liveguard {

// One continuous period of motion in one zone.
struct MotionEvent {
    enum class State : std::uint8_t { kStarted, kOngoing, kEnded };

    std::uint64_t id = 0;
    State state = State::kStarted;
    std::string zone;
    Clock::time_point first_motion;
    Clock::time_point last_motion;
    Region region;            // Covers all motion so far.
    Region current_region{};  // Covers only the motion since the previous report.
    double peak_magnitude = 0.0;
};

// Debounces motion: merges motion in a zone into one event until the zone has been still for the
// merge window. Each event is reported at once when it starts, so that merging never delays an
// alert, then at most every kUpdateInterval while motion continues, and again when it ends.
//
// Safe to call from several workers. Frames may arrive slightly out of order. No motion is lost,
// but a worker that lags at just the wrong moment can split one event into two.
class EventTracker {
  public:
    // `sink` runs while the tracker is locked, which keeps reports in order. It must be quick and
    // must not call the tracker.
    using Sink = std::function<void(const MotionEvent&)>;

    static constexpr std::chrono::milliseconds kUpdateInterval{250};

    EventTracker(const DetectionConfig& config, Sink sink);

    // Call for every frame, including those without motion, since they show that time has passed.
    void update(Clock::time_point frame_time, const std::vector<Motion>& motions);

    // Ends all open events. Call at shutdown.
    void flush();

  private:
    struct ZoneState {
        std::string name;
        std::optional<MotionEvent> open;
        Clock::time_point reported_at;     // When the open event was last reported.
        std::optional<Region> unreported;  // Covers the motion since then.
    };

    void add_motion(Clock::time_point frame_time, const Motion& motion);
    void end(ZoneState& zone);  // Does nothing if no event is open.

    const Clock::duration merge_window_;
    const Sink sink_;
    std::mutex mutex_;  // Guards the members below.
    std::vector<ZoneState> zones_;
    std::uint64_t next_id_ = 1;
};

// One line for the log.
std::string describe(const MotionEvent& event);

}  // namespace liveguard
