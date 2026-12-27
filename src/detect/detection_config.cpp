#include "detect/detection_config.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace liveguard {
namespace {

using nlohmann::json;

void require(bool ok, const std::string& message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

// A misspelt key would otherwise be ignored silently, and a zone would quietly use defaults.
void reject_unknown_keys(const json& object, std::initializer_list<std::string_view> known) {
    require(object.is_object(), "expected a JSON object");
    for (const auto& [key, value] : object.items()) {
        require(std::ranges::find(known, key) != known.end(), "unknown key \"" + key + "\"");
    }
}

// Shoelace formula.
double area(const std::vector<Point>& polygon) {
    double twice_area = 0.0;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const Point& a = polygon[i];
        const Point& b = polygon[(i + 1) % polygon.size()];
        twice_area += a.x * b.y - b.x * a.y;
    }
    return std::abs(twice_area) / 2.0;
}

Zone parse_zone(const json& object) {
    reject_unknown_keys(object, {"name", "polygon", "min_magnitude"});
    Zone zone;
    zone.name = object.at("name").get<std::string>();
    require(!zone.name.empty(), "a zone needs a name");
    for (const auto& point : object.at("polygon")) {
        const auto [x, y] = point.get<std::pair<double, double>>();
        require(x >= 0 && x <= 1 && y >= 0 && y <= 1,
                "zone \"" + zone.name + "\": points must be fractions from 0 to 1");
        zone.polygon.push_back({.x = x, .y = y});
    }
    require(area(zone.polygon) >= 0.001,
            "zone \"" + zone.name + "\": polygon must cover at least 0.1% of the frame");
    zone.min_magnitude = object.value("min_magnitude", zone.min_magnitude);
    require(zone.min_magnitude > 0 && zone.min_magnitude <= 1,
            "zone \"" + zone.name + "\": min_magnitude must be above 0 and at most 1");
    return zone;
}

}  // namespace

DetectionConfig parse_detection_config(std::string_view text) {
    try {
        const json root = json::parse(text);
        reject_unknown_keys(root, {"pixel_threshold", "merge_window_ms", "zones"});

        DetectionConfig config;
        config.pixel_threshold = root.value("pixel_threshold", config.pixel_threshold);
        require(config.pixel_threshold >= 1 && config.pixel_threshold <= 254,
                "pixel_threshold must be from 1 to 254");
        const auto window = root.value("merge_window_ms", config.merge_window.count());
        require(window >= 0 && window <= 3'600'000, "merge_window_ms must be from 0 to 3600000");
        config.merge_window = std::chrono::milliseconds(window);

        if (root.contains("zones")) {
            config.zones.clear();
            for (const auto& object : root.at("zones")) {
                Zone zone = parse_zone(object);
                require(
                    std::ranges::find(config.zones, zone.name, &Zone::name) == config.zones.end(),
                    "zone \"" + zone.name + "\" is defined twice");
                config.zones.push_back(std::move(zone));
            }
            require(!config.zones.empty(), "zones must not be empty");
        }
        return config;
    } catch (const json::exception& error) {
        throw std::runtime_error(error.what());
    }
}

DetectionConfig load_detection_config(const std::filesystem::path& path) {
    std::ifstream file(path);
    require(file.is_open(), "cannot open " + path.string());
    const std::string text(std::istreambuf_iterator<char>(file), {});
    try {
        return parse_detection_config(text);
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

}  // namespace liveguard
