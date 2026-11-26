add_executable(michaelserve_tests
  version_test.cpp
)
target_link_libraries(michaelserve_tests PRIVATE michaelserve_core GTest::gtest_main)
michaelserve_set_warnings(michaelserve_tests)

# gtest_discover_tests registers each TEST() as its own ctest entry, so
# `ctest -R BlockManager` runs just those and failures are reported per test.
include(GoogleTest)
gtest_discover_tests(michaelserve_tests)
