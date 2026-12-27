#pragma once

#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace liveguard::testing {

// A clip in Y4M, an uncompressed format simple enough to write by hand. The luma of frame i
// is i, so a test can tell the frames apart. No media file has to be committed.
class TestClip {
  public:
    explicit TestClip(int frames)
        : path_(std::filesystem::temp_directory_path() /
                ("liveguard_" + std::to_string(getpid()) + ".y4m")) {
        std::ofstream out(path_, std::ios::binary);
        out << "YUV4MPEG2 W64 H48 F25:1 C420\n";
        for (int i = 0; i < frames; ++i) {
            out << "FRAME\n" << std::string(64UL * 48, static_cast<char>(i));  // Y
            out << std::string(2UL * 32 * 24, '\x80');                         // U and V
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
    std::filesystem::path path_;
};

}  // namespace liveguard::testing
