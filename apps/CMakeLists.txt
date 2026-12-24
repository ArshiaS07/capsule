# The programs for a PC.

add_library(capsule_summary STATIC summary.cpp)
target_link_libraries(capsule_summary PUBLIC capsule::decoder PRIVATE capsule_options)

if(CAPSULE_BUILD_TESTS)
    add_executable(capsule_summary_test summary.test.cpp)
    target_link_libraries(capsule_summary_test PRIVATE
        capsule_summary capsule_options GTest::gmock_main)
    gtest_discover_tests(capsule_summary_test)
endif()
