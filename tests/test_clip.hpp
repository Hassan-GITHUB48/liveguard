#pragma once

#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <system_error>

namespace liveguard::testing {

// A clip in Y4M, an uncompressed format simple enough to write by hand, so no media file has to
// be committed. By default the brightness of every pixel in frame i is i.
class TestClip {
  public:
    static constexpr int kWidth = 64;
    static constexpr int kHeight = 48;

    // Returns the brightness plane of a frame: kWidth * kHeight bytes.
    using Painter = std::function<std::string(int frame)>;

    explicit TestClip(int frames, const Painter& paint = flat)
        : path_(std::filesystem::temp_directory_path() /
                ("liveguard_" + std::to_string(getpid()) + ".y4m")) {
        std::ofstream out(path_, std::ios::binary);
        out << "YUV4MPEG2 W64 H48 F25:1 C420\n";
        for (int i = 0; i < frames; ++i) {
            out << "FRAME\n" << paint(i) << std::string(2UL * 32 * 24, '\x80');  // Y, then U and V
        }
    }
    TestClip(const TestClip&) = delete;
    TestClip& operator=(const TestClip&) = delete;
    TestClip(TestClip&&) = delete;
    TestClip& operator=(TestClip&&) = delete;
    ~TestClip() {
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
    }

    [[nodiscard]] std::string url() const { return path_.string(); }

  private:
    static std::string flat(int frame) {
        return std::string(std::size_t{kWidth} * kHeight, static_cast<char>(frame));
    }

    std::filesystem::path path_;
};

}  // namespace liveguard::testing
