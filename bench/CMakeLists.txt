foreach(b bench_queue bench_book)
  add_executable(${b} ${b}.cpp)
  target_link_libraries(${b} PRIVATE ob_core benchmark::benchmark_main)
endforeach()
