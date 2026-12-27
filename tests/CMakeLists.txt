include(FetchContent)
FetchContent_Declare(googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.18.0.tar.gz
  URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
  SYSTEM)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

add_executable(core_tests backoff_test.cpp bounded_queue_test.cpp frame_pairer_test.cpp log_test.cpp options_test.cpp
                          stream_stats_test.cpp version_test.cpp)
target_link_libraries(core_tests PRIVATE liveguard_core liveguard_warnings GTest::gtest_main)
gtest_discover_tests(core_tests PROPERTIES TIMEOUT 60)

add_executable(ingest_tests ingest_test.cpp luma_test.cpp pipeline_test.cpp)
target_link_libraries(ingest_tests PRIVATE liveguard_app liveguard_ingest liveguard_warnings GTest::gtest_main)
gtest_discover_tests(ingest_tests PROPERTIES TIMEOUT 30)

# Runs the real binary, which also proves the FFmpeg libraries load.
add_test(NAME liveguard_smoke COMMAND liveguard --version)
set_tests_properties(liveguard_smoke PROPERTIES
  PASS_REGULAR_EXPRESSION "liveguard ${PROJECT_VERSION} \\(FFmpeg ")
