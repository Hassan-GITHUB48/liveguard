#pragma once

#include <string>

namespace liveguard {

// One picture for the dashboard's preview.
struct Snapshot {
    // Size of the camera's frame, which motion regions refer to. The JPEG may be smaller.
    int width = 0;
    int height = 0;
    std::string jpeg{};
};

}  // namespace liveguard
