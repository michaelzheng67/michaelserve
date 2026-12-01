add_executable(michaelserve_bench
  noop_bench.cpp
  block_manager_bench.cpp
)
target_link_libraries(michaelserve_bench PRIVATE michaelserve_core benchmark::benchmark_main)
