# LiveGuard

[![CI](https://github.com/Hassan-GITHUB48/liveguard/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Hassan-GITHUB48/liveguard/actions/workflows/ci.yml)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](CMakeLists.txt)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

A real-time CCTV stream analyser in modern C++. Work in progress: so far this is
the build, test and CI skeleton.

## Build

macOS:

```sh
brew install cmake ninja pkgconf ffmpeg
```

Ubuntu 24.04:

```sh
sudo apt-get install cmake ninja-build pkg-config g++ \
  libavformat-dev libavcodec-dev libavutil-dev libswscale-dev
```

Then:

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Other presets: `release`, `asan` (AddressSanitizer + UBSan) and `tsan` (ThreadSanitizer).

Format before committing:

```sh
git ls-files '*.cpp' '*.hpp' | xargs clang-format -i
```
