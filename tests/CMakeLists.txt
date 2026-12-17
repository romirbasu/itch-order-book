include(GoogleTest)

# One executable per area, each labelled with its phase, so `ctest -L phase2` runs exactly
# the checks that define "phase 2 done". phase0 is test infrastructure and passes from day one.
function(ob_add_test name label)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE ob_core GTest::gtest_main)
  gtest_discover_tests(${name}
    PROPERTIES LABELS ${label} TIMEOUT 60
    DISCOVERY_TIMEOUT 30)
endfunction()

ob_add_test(test_infra               phase0)
ob_add_test(test_parser              phase1)
ob_add_test(test_order_book          phase2)
ob_add_test(test_book_builder        phase2)
ob_add_test(test_matching_engine     phase3)
ob_add_test(test_engine_differential phase3)
ob_add_test(test_spsc_queue          phase4)
ob_add_test(test_histogram           phase5)
ob_add_test(test_order_index         phase6)
