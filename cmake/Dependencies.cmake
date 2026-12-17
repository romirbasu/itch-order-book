include(FetchContent)

# Some MinGW builds of CMake ship a curl with no default CA path, so HTTPS downloads fail with
# "certificate signer not trusted". Use the CA bundle that sits next to the compiler instead
# of turning verification off.
if(MINGW AND NOT CMAKE_TLS_CAINFO)
  get_filename_component(_ob_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
  if(EXISTS "${_ob_bin}/curl-ca-bundle.crt")
    set(CMAKE_TLS_CAINFO "${_ob_bin}/curl-ca-bundle.crt")
  endif()
endif()

# SYSTEM marks the dependencies' headers as system headers, so our -Wall -Wshadow etc.
# don't produce warnings from inside GoogleTest or Google Benchmark.

if(OB_BUILD_TESTS)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM)
  FetchContent_MakeAvailable(googletest)
endif()

if(OB_BUILD_BENCH)
  set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_WERROR OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(benchmark
    URL https://github.com/google/benchmark/archive/refs/tags/v1.9.1.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM)
  FetchContent_MakeAvailable(benchmark)
endif()
