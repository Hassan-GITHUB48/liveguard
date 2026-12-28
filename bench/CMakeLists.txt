add_executable(liveguard_bench main.cpp stream_bench.cpp throughput_bench.cpp)
# The dashboard client from the tests stands in for an open page.
target_include_directories(liveguard_bench PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(liveguard_bench PRIVATE liveguard_app liveguard_ingest liveguard_server
                                              liveguard_warnings nlohmann_json::nlohmann_json)
