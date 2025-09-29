cmake_minimum_required(VERSION 3.20)
project(avl_bench_suite CXX)

# --- Компилятор и флаги (важно для perf/flamegraph) ---
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-O3 -g -fno-omit-frame-pointer -march=native)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# --- AVL ---
include_directories(${CMAKE_SOURCE_DIR}/include)
add_library(avl_tree_map STATIC
    ${CMAKE_SOURCE_DIR}/src/avl_tree_map.cpp
)
target_include_directories(avl_tree_map PUBLIC ${CMAKE_SOURCE_DIR}/include)

# --- Google Benchmark ---
include(FetchContent)
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  benchmark
  GIT_REPOSITORY https://github.com/google/benchmark.git
  GIT_TAG        v1.8.4
)
FetchContent_MakeAvailable(benchmark)

# --- Общий модуль для бенчей ---
add_library(bench_common STATIC
    ${CMAKE_SOURCE_DIR}/bench/common_bench.cpp
)
target_include_directories(bench_common PUBLIC ${CMAKE_SOURCE_DIR}/bench)
# ВАЖНО: чтобы <benchmark/benchmark.h> виделся внутри bench_common.cpp
target_link_libraries(bench_common PUBLIC benchmark::benchmark)

# --- bench ---
add_executable(bench_insert
    ${CMAKE_SOURCE_DIR}/bench/bench_insert.cpp
)

target_link_libraries(bench_insert
    PRIVATE
      avl_tree_map
      bench_common
      benchmark::benchmark
      benchmark::benchmark_main
      pthread
)

add_executable(bench_find
    ${CMAKE_SOURCE_DIR}/bench/bench_find.cpp
)

target_link_libraries(bench_find
    PRIVATE
      avl_tree_map
      bench_common
      benchmark::benchmark
      benchmark::benchmark_main
      pthread
)

add_executable(bench_remove
    ${CMAKE_SOURCE_DIR}/bench/bench_remove.cpp
)

target_link_libraries(bench_remove
    PRIVATE
      avl_tree_map
      bench_common
      benchmark::benchmark
      benchmark::benchmark_main
      pthread
)


message(STATUS "Configure done. Build with:")
message(STATUS "  cmake -S . -B build -G Ninja && cmake --build build -j")
message(STATUS "Run example:")
message(STATUS "  taskset -c 2 ./build/bench_insert --benchmark_filter='BM_Insert_Average/32768' --benchmark_min_time=2s --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_out=bench.json --benchmark_out_format=json")
