#include "detect/motion_detector.hpp"

#include <algorithm>
#include <cstdlib>

namespace liveguard {
namespace {

constexpr int kCellSize = 8;
constexpr int kMinChangedPixels = kCellSize * kCellSize / 4;

// Even-odd rule: a point is inside if a ray going right from it crosses the outline an odd
// number of times.
bool contains(const std::vector<Point>& polygon, Point p) {
    bool inside = false;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const Point& a = polygon[i];
        const Point& b = polygon[(i + 1) % polygon.size()];
        if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + (b.x - a.x) * (p.y - a.y) / (b.y - a.y)) {
            inside = !inside;
        }
    }
    return inside;
}

// The centre of cell `index` along an axis of `length` pixels, as a fraction of that axis.
// The last cell is cut short when the length is not a multiple of the cell size.
double cell_centre(int index, int length) {
    const int begin = index * kCellSize;
    const int end = std::min(begin + kCellSize, length);
    return (begin + end) / 2.0 / length;
}

}  // namespace

MotionDetector::MotionDetector(const DetectionConfig& config)
    : pixel_threshold_(config.pixel_threshold), zones_(config.zones) {}

// Works out which cells belong to each zone. Needed only when the resolution changes.
void MotionDetector::resize(int width, int height) {
    width_ = width;
    height_ = height;
    columns_ = (width + kCellSize - 1) / kCellSize;
    rows_ = (height + kCellSize - 1) / kCellSize;
    changed_.assign(static_cast<std::size_t>(columns_) * static_cast<std::size_t>(rows_), 0);

    members_.assign(zones_.size(), {});
    for (std::size_t cell = 0; cell < changed_.size(); ++cell) {
        const Point centre{.x = cell_centre(static_cast<int>(cell) % columns_, width),
                           .y = cell_centre(static_cast<int>(cell) / columns_, height)};
        for (std::size_t zone = 0; zone < zones_.size(); ++zone) {
            if (contains(zones_[zone].polygon, centre)) {
                members_[zone].push_back(cell);
            }
        }
    }
}

void MotionDetector::find_changed_cells(const Frame& previous, const Frame& current) {
    for (std::size_t cell = 0; cell < changed_.size(); ++cell) {
        const int left = static_cast<int>(cell) % columns_ * kCellSize;
        const int top = static_cast<int>(cell) / columns_ * kCellSize;
        const int right = std::min(left + kCellSize, width_);
        const int bottom = std::min(top + kCellSize, height_);

        int changed_pixels = 0;
        for (int y = top; y < bottom; ++y) {
            const auto row = static_cast<std::size_t>(y) * static_cast<std::size_t>(width_);
            for (int x = left; x < right; ++x) {
                const std::size_t i = row + static_cast<std::size_t>(x);
                const int difference = std::abs(current.luma[i] - previous.luma[i]);
                changed_pixels += difference > pixel_threshold_ ? 1 : 0;
            }
        }
        changed_[cell] = changed_pixels >= kMinChangedPixels ? 1 : 0;
    }
}

std::vector<Motion> MotionDetector::detect(const FramePair& pair) {
    const Frame& current = *pair.current;
    if (current.width != width_ || current.height != height_) {
        resize(current.width, current.height);
    }
    find_changed_cells(*pair.previous, current);

    std::vector<Motion> motions;
    for (std::size_t zone = 0; zone < zones_.size(); ++zone) {
        std::size_t count = 0;
        int left = columns_;
        int top = rows_;
        int right = 0;
        int bottom = 0;
        for (const std::size_t cell : members_[zone]) {
            if (changed_[cell] == 0) {
                continue;
            }
            const int column = static_cast<int>(cell) % columns_;
            const int row = static_cast<int>(cell) / columns_;
            left = std::min(left, column);
            top = std::min(top, row);
            right = std::max(right, column + 1);
            bottom = std::max(bottom, row + 1);
            ++count;
        }
        if (count == 0) {
            continue;
        }
        const double magnitude =
            static_cast<double>(count) / static_cast<double>(members_[zone].size());
        if (magnitude >= zones_[zone].min_magnitude) {
            const int x = left * kCellSize;
            const int y = top * kCellSize;
            motions.push_back({.zone = zone,
                               .region = {.x = x,
                                          .y = y,
                                          .width = std::min(right * kCellSize, width_) - x,
                                          .height = std::min(bottom * kCellSize, height_) - y},
                               .magnitude = magnitude});
        }
    }
    return motions;
}

}  // namespace liveguard
