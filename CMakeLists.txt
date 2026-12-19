cmake_minimum_required(VERSION 3.25)
project(itch_orderbook VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(OB_BUILD_TESTS "Build unit tests (GoogleTest)" ON)
option(OB_BUILD_BENCH "Build microbenchmarks (Google Benchmark)" ON)
option(OB_NATIVE "Compile for this machine's CPU (-march=native)" ON)
set(OB_SANITIZE "" CACHE STRING
    "Sanitizers, e.g. address,undefined or thread. Linux/macOS only (MinGW has no sanitizers).")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Sanitizers apply to everything, dependencies included: TSan reports false positives
# when only part of the program is instrumented.
if(OB_SANITIZE)
  add_compile_options(-fsanitize=${OB_SANITIZE} -fno-omit-frame-pointer -g)
  add_link_options(-fsanitize=${OB_SANITIZE})
endif()
if(OB_NATIVE AND NOT MSVC)
  add_compile_options(-march=native)
endif()

include(cmake/Dependencies.cmake)

add_library(ob_core
  src/common/platform.cpp
  src/itch/mapped_file.cpp
  src/itch/parser.cpp
  src/book/price_level.cpp
  src/book/order_book.cpp
  src/book/book_builder.cpp
  src/engine/matching_engine.cpp
  src/stats/histogram.cpp
)
target_include_directories(ob_core PUBLIC src)
find_package(Threads REQUIRED)
target_link_libraries(ob_core PUBLIC Threads::Threads)
if(MSVC)
  target_compile_options(ob_core PUBLIC /W4)
else()
  target_compile_options(ob_core PUBLIC
    -Wall -Wextra -Wpedantic -Wshadow
    # Frame pointers make perf/VTune call stacks reliable, for a very small cost.
    -fno-omit-frame-pointer)
endif()

add_executable(itch_stats apps/itch_stats.cpp)
target_link_libraries(itch_stats PRIVATE ob_core)

add_executable(replay apps/replay.cpp)
target_link_libraries(replay PRIVATE ob_core)

add_executable(day_audit apps/day_audit.cpp)
target_link_libraries(day_audit PRIVATE ob_core)

add_executable(gen_itch tools/gen_itch.cpp)
target_link_libraries(gen_itch PRIVATE ob_core)
target_include_directories(gen_itch PRIVATE tests)  # reuses the test message builder

if(OB_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
if(OB_BUILD_BENCH)
  add_subdirectory(bench)
endif()
