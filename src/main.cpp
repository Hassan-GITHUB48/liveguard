#include <cstdlib>
#include <iostream>

#include "core/version.hpp"

// FFmpeg is a C library whose headers have no C++ linkage guards.
extern "C" {
#include <libavutil/avutil.h>
}

int main() {
    std::cout << "liveguard " << liveguard::kVersion << " (FFmpeg " << av_version_info() << ")\n";
    return EXIT_SUCCESS;
}
