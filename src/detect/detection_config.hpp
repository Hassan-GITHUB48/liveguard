#pragma once

#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace liveguard {

// Position as a fraction of the frame, 0 to 1, so zones work at any resolution.
struct Point {
    double x = 0.0;
    double y = 0.0;
};

struct Zone {
    std::string name;
    std::vector<Point> polygon;
    // Motion counts once this fraction of the zone has changed.
    double min_magnitude = 0.002;
};

struct DetectionConfig {
    // How much a pixel's brightness (0 to 255) must change. Lower values pick up noise.
    int pixel_threshold = 25;
    // Motion in a zone within this time of the last motion there belongs to the same event.
    std::chrono::milliseconds merge_window{2000};
    // Defaults to one zone covering the whole frame.
    std::vector<Zone> zones{{.name = "frame", .polygon = {{0, 0}, {1, 0}, {1, 1}, {0, 1}}}};
};

// Both throw std::runtime_error with a readable message if the config is invalid.
DetectionConfig parse_detection_config(std::string_view json);
DetectionConfig load_detection_config(const std::filesystem::path& path);

}  // namespace liveguard
