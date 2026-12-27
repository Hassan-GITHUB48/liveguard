#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "core/stream_stats.hpp"

namespace liveguard {

// A decoded picture that owns its pixels, so it can move between threads.
struct Frame {
    std::uint64_t sequence = 0;
    Clock::time_point received_at;
    Clock::time_point decoded_at;
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> luma;  // Brightness, width * height bytes, no row padding.
};

// Two consecutive frames. Motion is the difference between them, so a worker needs nothing else
// and pairs can be processed in any order. Each frame is shared by the pair before and after it,
// and is freed when the last of them is done.
struct FramePair {
    std::shared_ptr<const Frame> previous;
    std::shared_ptr<const Frame> current;
};

// Joins each frame with the one before it.
class FramePairer {
  public:
    // Returns nullopt when there is nothing valid to compare with: the first frame of a
    // connection, or the first after a resolution change.
    std::optional<FramePair> add(Frame frame, bool starts_stream) {
        auto current = std::make_shared<const Frame>(std::move(frame));
        const auto previous = std::exchange(previous_, current);
        if (starts_stream || !previous || previous->width != current->width ||
            previous->height != current->height) {
            return std::nullopt;
        }
        return FramePair{.previous = previous, .current = std::move(current)};
    }

  private:
    std::shared_ptr<const Frame> previous_;
};

}  // namespace liveguard
