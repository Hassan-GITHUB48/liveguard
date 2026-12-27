#include "app/detection.hpp"

#include <thread>
#include <utility>

#include "detect/motion_detector.hpp"

namespace liveguard {

PipelineTotals run_detection(const std::stop_token& stop, const Options& options,
                             const DetectionConfig& config, EventTracker::Sink sink) {
    EventTracker tracker(config, std::move(sink));

    // Each worker gets its own detector, so only the tracker is shared.
    const auto make_handler = [&]() -> PairHandler {
        return [&, detector = MotionDetector(config)](const FramePair& pair) mutable {
            std::this_thread::sleep_for(options.simulated_work);
            tracker.update(pair.current->received_at, detector.detect(pair));
        };
    };
    const auto totals = run_pipeline(stop, options, make_handler);
    tracker.flush();
    return totals;
}

}  // namespace liveguard
