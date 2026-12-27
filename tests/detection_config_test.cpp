#include "detect/detection_config.hpp"

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>

namespace {

using namespace std::chrono_literals;
using liveguard::parse_detection_config;

std::string error_from(const std::string& json) {
    try {
        parse_detection_config(json);
    } catch (const std::runtime_error& error) {
        return error.what();
    }
    return "no error";
}

TEST(DetectionConfig, ReadsEveryField) {
    const auto config = parse_detection_config(R"({
        "pixel_threshold": 40, "merge_window_ms": 500,
        "zones": [{"name": "gate", "polygon": [[0, 0], [0.5, 0], [0.5, 1]], "min_magnitude": 0.1}]
    })");
    EXPECT_EQ(config.pixel_threshold, 40);
    EXPECT_EQ(config.merge_window, 500ms);
    ASSERT_EQ(config.zones.size(), 1U);
    EXPECT_EQ(config.zones[0].name, "gate");
    ASSERT_EQ(config.zones[0].polygon.size(), 3U);
    EXPECT_EQ(config.zones[0].polygon[1].x, 0.5);
    EXPECT_EQ(config.zones[0].min_magnitude, 0.1);
}

TEST(DetectionConfig, DefaultsToOneZoneOverTheWholeFrame) {
    const auto config = parse_detection_config("{}");
    EXPECT_EQ(config.pixel_threshold, 25);
    EXPECT_EQ(config.merge_window, 2s);
    ASSERT_EQ(config.zones.size(), 1U);
    EXPECT_EQ(config.zones[0].name, "frame");
}

TEST(DetectionConfig, ExplainsWhatIsWrong) {
    const auto zone = [](const std::string& fields) { return R"({"zones": [{)" + fields + "}]}"; };
    const std::string square = R"("polygon": [[0, 0], [1, 0], [1, 1], [0, 1]])";

    EXPECT_NE(error_from("{").find("parse error"), std::string::npos);
    EXPECT_EQ(error_from("[]"), "expected a JSON object");
    EXPECT_EQ(error_from(R"({"treshold": 3})"), "unknown key \"treshold\"");
    EXPECT_EQ(error_from(R"({"pixel_threshold": 0})"), "pixel_threshold must be from 1 to 254");
    EXPECT_EQ(error_from(R"({"zones": []})"), "zones must not be empty");
    EXPECT_NE(error_from(zone(square)).find("name"), std::string::npos);
    EXPECT_EQ(error_from(zone(R"("name": "a", "polygon": [[0, 0], [768, 0], [768, 432]])")),
              "zone \"a\": points must be fractions from 0 to 1");
    EXPECT_EQ(error_from(zone(R"("name": "a", "polygon": [[0, 0], [1, 1]])")),
              "zone \"a\": polygon must cover at least 0.1% of the frame");
    EXPECT_EQ(error_from(zone(R"("name": "a", )" + square + R"(, "min_magnitude": 5)")),
              "zone \"a\": min_magnitude must be above 0 and at most 1");
    EXPECT_EQ(error_from(R"({"zones": [{"name": "a", )" + square + R"(}, {"name": "a", )" + square +
                         "}]}"),
              "zone \"a\" is defined twice");
}

TEST(DetectionConfig, TheExampleFileIsValid) {
    const auto config = liveguard::load_detection_config(LIVEGUARD_EXAMPLE_CONFIG);
    EXPECT_EQ(config.zones.size(), 2U);
}

TEST(DetectionConfig, ReportsAMissingFile) {
    EXPECT_THROW(liveguard::load_detection_config("/nonexistent.json"), std::runtime_error);
}

}  // namespace
