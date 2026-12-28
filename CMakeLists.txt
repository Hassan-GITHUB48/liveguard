cmake_minimum_required(VERSION 3.28)
project(liveguard VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# We use no C++20 modules, and the scan adds flags that clang-tidy cannot read.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

option(LIVEGUARD_WERROR "Treat compiler warnings as errors" ON)
set(LIVEGUARD_SANITIZE "" CACHE STRING "Value for -fsanitize=, e.g. 'thread' or 'address,undefined'")

# Sanitizers must cover every object in the program, including GoogleTest,
# so these flags are global rather than per target.
if(LIVEGUARD_SANITIZE)
  add_compile_options(-fsanitize=${LIVEGUARD_SANITIZE} -fno-omit-frame-pointer
                      -fno-sanitize-recover=all)
  add_link_options(-fsanitize=${LIVEGUARD_SANITIZE})
endif()

# Warnings apply to our targets only, not to third-party code.
add_library(liveguard_warnings INTERFACE)
target_compile_options(liveguard_warnings INTERFACE
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wnon-virtual-dtor
  $<$<BOOL:${LIVEGUARD_WERROR}>:-Werror>)

find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil libswscale)
add_library(liveguard_ffmpeg INTERFACE)
target_link_libraries(liveguard_ffmpeg INTERFACE PkgConfig::FFMPEG)
# FFmpeg 6 (Ubuntu 24.04) refuses to compile as C++ without this; newer versions do not need it.
target_compile_definitions(liveguard_ffmpeg INTERFACE __STDC_CONSTANT_MACROS)

# Core: no FFmpeg or OpenCV, so tests under TSan run only instrumented code.
configure_file(src/core/version.hpp.in generated/core/version.hpp @ONLY)
add_library(liveguard_core STATIC src/core/options.cpp src/core/pipeline_stats.cpp
                                  src/core/stream_stats.cpp)
target_include_directories(liveguard_core PUBLIC src ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(liveguard_core PUBLIC Threads::Threads PRIVATE liveguard_warnings)

include(FetchContent)
FetchContent_Declare(nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
  SYSTEM)
# uWebSockets is header-only, but needs uSockets, a C library. Neither has a CMakeLists.txt, and
# uSockets is a git submodule that release archives leave out, so it is pinned to the same commit.
FetchContent_Declare(uwebsockets
  URL https://github.com/uNetworking/uWebSockets/archive/refs/tags/v20.81.0.tar.gz
  URL_HASH SHA256=1f33f5d633a912e8c819925ca949d78723c65c66bd82a1214a273bc721a2d7ba)
FetchContent_Declare(usockets
  URL https://github.com/uNetworking/uSockets/archive/86097c490263ab662d62e8e7b541390bdec7d149.tar.gz
  URL_HASH SHA256=0d341b94157720d9081d47348a8cba87ae350b6607c2f7d2ccf102353cbda553)
FetchContent_MakeAvailable(nlohmann_json uwebsockets usockets)

add_library(liveguard_uwebsockets STATIC
  ${usockets_SOURCE_DIR}/src/bsd.c
  ${usockets_SOURCE_DIR}/src/context.c
  ${usockets_SOURCE_DIR}/src/eventing/epoll_kqueue.c
  ${usockets_SOURCE_DIR}/src/loop.c
  ${usockets_SOURCE_DIR}/src/socket.c)
target_include_directories(liveguard_uwebsockets SYSTEM PUBLIC
  ${uwebsockets_SOURCE_DIR}/src ${usockets_SOURCE_DIR}/src)
# The server is local only, so it needs neither TLS nor compression.
target_compile_definitions(liveguard_uwebsockets PUBLIC LIBUS_NO_SSL UWS_NO_ZLIB)
target_link_libraries(liveguard_uwebsockets PUBLIC Threads::Threads)
# uSockets calls callbacks through a cast function type, which UBSan reports. Only that check is
# off, and only for its own files.
target_compile_options(liveguard_uwebsockets PRIVATE
  $<$<C_COMPILER_ID:Clang,AppleClang>:-fno-sanitize=function>)

# Detection: like core, free of FFmpeg and OpenCV.
add_library(liveguard_detect STATIC src/detect/detection_config.cpp src/detect/event_tracker.cpp
                                    src/detect/motion_detector.cpp)
target_link_libraries(liveguard_detect PUBLIC liveguard_core
                                       PRIVATE liveguard_warnings nlohmann_json::nlohmann_json)

# Server: also free of FFmpeg, so TSan can check the hand-over from the workers.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/server/dashboard.html)
file(READ src/server/dashboard.html LIVEGUARD_DASHBOARD_HTML)
configure_file(src/server/dashboard.hpp.in generated/server/dashboard.hpp @ONLY)
add_library(liveguard_server STATIC src/server/messages.cpp src/server/web_server.cpp)
target_link_libraries(liveguard_server PUBLIC liveguard_core liveguard_detect
                                       PRIVATE liveguard_warnings liveguard_uwebsockets
                                               nlohmann_json::nlohmann_json)

add_library(liveguard_ingest STATIC src/ingest/ingest_loop.cpp src/ingest/luma.cpp
                                    src/ingest/snapshot_thread.cpp
                                    src/ingest/video_stream.cpp)
target_link_libraries(liveguard_ingest PUBLIC liveguard_core liveguard_ffmpeg
                                       PRIVATE liveguard_warnings)

add_library(liveguard_app STATIC src/app/detection.cpp src/app/pipeline.cpp)
target_link_libraries(liveguard_app PUBLIC liveguard_core liveguard_detect
                                    PRIVATE liveguard_ingest liveguard_warnings)

add_executable(liveguard src/main.cpp)
target_link_libraries(liveguard PRIVATE liveguard_app liveguard_ingest liveguard_server
                                        liveguard_warnings)

add_subdirectory(bench)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
