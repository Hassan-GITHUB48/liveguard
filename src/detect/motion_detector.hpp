#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/frame.hpp"
#include "detect/detection_config.hpp"

namespace liveguard {

// In pixels.
struct Region {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    bool operator==(const Region&) const = default;
};

// Motion seen in one zone between two frames.
struct Motion {
    std::size_t zone = 0;  // Index into DetectionConfig::zones.
    Region region;
    double magnitude = 0.0;  // Fraction of the zone that changed, 0 to 1.
};

// Finds motion by comparing two frames. The frame is divided into 8x8 pixel cells, and a cell
// counts only if enough of its pixels changed, so isolated noisy pixels are ignored.
//
// Not thread-safe, because it reuses its buffers: give each worker its own copy.
class MotionDetector {
  public:
    explicit MotionDetector(const DetectionConfig& config);

    // At most one Motion per zone.
    std::vector<Motion> detect(const FramePair& pair);

  private:
    void resize(int width, int height);
    void find_changed_cells(const Frame& previous, const Frame& current);

    int pixel_threshold_;
    std::vector<Zone> zones_;
    int width_ = 0;
    int height_ = 0;
    int columns_ = 0;
    int rows_ = 0;
    std::vector<std::uint8_t> changed_;              // Per cell: 1 if it changed.
    std::vector<std::uint8_t> column_counts_;        // Scratch space for find_changed_cells().
    std::vector<std::vector<std::size_t>> members_;  // Per zone: the cells inside its polygon.
};

}  // namespace liveguard
