cmake_minimum_required(VERSION 3.20)
project(michaelserve VERSION 0.1.0 LANGUAGES CXX)

# ---- Language standard --------------------------------------------------------
# C++23 for std::expected (error handling without exceptions in the engine core).
# CXX_EXTENSIONS OFF => -std=c++23, not -std=gnu++23, so we write portable C++.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # for clangd / clang-tidy

option(MICHAELSERVE_BUILD_TESTS "Build unit tests" ON)
option(MICHAELSERVE_BUILD_BENCH "Build Google Benchmark micro-benchmarks" OFF)
option(MICHAELSERVE_SANITIZE "Build with ASan + UBSan" OFF)
option(MICHAELSERVE_NATIVE "Compile with -march=native (release perf runs)" OFF)

include(cmake/CompilerOptions.cmake)
include(cmake/Dependencies.cmake)

# ---- Core library -------------------------------------------------------------
# Everything that isn't a main() lives here, so tests, benchmarks and both binaries
# link the exact same code.
add_library(michaelserve_core STATIC
  src/util/version.cpp
  src/util/clock.cpp
  src/engine/sequence.cpp
  src/engine/static_engine.cpp
  src/engine/trace.cpp
  src/engine/continuous_engine.cpp
  src/memory/block_manager.cpp
  src/backend/sim_backend.cpp
  src/metrics/report.cpp
)
target_include_directories(michaelserve_core PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_compile_definitions(michaelserve_core PUBLIC
  MICHAELSERVE_VERSION="${PROJECT_VERSION}")
michaelserve_set_warnings(michaelserve_core)

# ---- Binaries -----------------------------------------------------------------
add_executable(michaelserve_server apps/michaelserve_server.cpp)
target_link_libraries(michaelserve_server PRIVATE michaelserve_core)
michaelserve_set_warnings(michaelserve_server)

add_executable(loadgen apps/loadgen.cpp)
target_link_libraries(loadgen PRIVATE michaelserve_core)
michaelserve_set_warnings(loadgen)

# ---- Tests / benchmarks -------------------------------------------------------
if(MICHAELSERVE_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(MICHAELSERVE_BUILD_BENCH)
  add_subdirectory(bench/micro)
endif()
