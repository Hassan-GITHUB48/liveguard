FetchContent_Declare(googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.18.0.tar.gz
  URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
  SYSTEM)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

add_executable(core_tests backoff_test.cpp bounded_queue_test.cpp frame_pairer_test.cpp log_test.cpp
                          options_test.cpp pipeline_stats_test.cpp stream_stats_test.cpp version_test.cpp)
target_link_libraries(core_tests PRIVATE liveguard_core liveguard_warnings GTest::gtest_main)
gtest_discover_tests(core_tests PROPERTIES TIMEOUT 60)

add_executable(detect_tests detection_config_test.cpp event_tracker_test.cpp
                            motion_detector_test.cpp)
target_link_libraries(detect_tests PRIVATE liveguard_detect liveguard_warnings GTest::gtest_main)
target_compile_definitions(detect_tests PRIVATE
  LIVEGUARD_EXAMPLE_CONFIG="${PROJECT_SOURCE_DIR}/config/parking-lot.json")
gtest_discover_tests(detect_tests PROPERTIES TIMEOUT 60)

add_executable(server_tests messages_test.cpp web_server_test.cpp)
target_link_libraries(server_tests PRIVATE liveguard_server liveguard_warnings
                                           nlohmann_json::nlohmann_json GTest::gtest_main)
gtest_discover_tests(server_tests PROPERTIES TIMEOUT 60)

add_executable(ingest_tests detection_test.cpp ingest_test.cpp luma_test.cpp pipeline_test.cpp
                            snapshot_thread_test.cpp)
target_link_libraries(ingest_tests PRIVATE liveguard_app liveguard_ingest liveguard_warnings GTest::gtest_main)
gtest_discover_tests(ingest_tests PROPERTIES TIMEOUT 30)

# Not a measurement: only checks that the benchmark still works.
add_test(NAME liveguard_bench_smoke
         COMMAND liveguard_bench stage --workers 2 --frames 20 --time-lock 1)
set_tests_properties(liveguard_bench_smoke PROPERTIES
  TIMEOUT 60 PASS_REGULAR_EXPRESSION "lock_wait_us_per_frame")

# Runs the real binary, which also proves the FFmpeg libraries load.
add_test(NAME liveguard_smoke COMMAND liveguard --version)
set_tests_properties(liveguard_smoke PROPERTIES
  PASS_REGULAR_EXPRESSION "liveguard ${PROJECT_VERSION} \\(FFmpeg ")
