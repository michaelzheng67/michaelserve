add_executable(michaelserve_tests
  version_test.cpp
  clock_test.cpp
  sequence_test.cpp
  sim_backend_test.cpp
  static_engine_test.cpp
  report_test.cpp
  trace_test.cpp
  continuous_engine_test.cpp
  block_manager_test.cpp
)
target_link_libraries(michaelserve_tests PRIVATE michaelserve_core GTest::gtest_main)
michaelserve_set_warnings(michaelserve_tests)

# gtest_discover_tests registers each TEST() as its own ctest entry, so
# `ctest -R Sequence` runs just those and failures are reported per test.
include(GoogleTest)
gtest_discover_tests(michaelserve_tests)
