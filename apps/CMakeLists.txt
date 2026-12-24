# The programs for a PC.

add_library(capsule_summary STATIC summary.cpp)
target_link_libraries(capsule_summary PUBLIC capsule::decoder PRIVATE capsule_options)

add_executable(capsule-info info.cpp)
target_link_libraries(capsule-info PRIVATE capsule_summary pl::record capsule_options)

if(CAPSULE_BUILD_TESTS)
    add_executable(capsule_summary_test summary.test.cpp)
    target_link_libraries(capsule_summary_test PRIVATE
        capsule_summary capsule_options GTest::gmock_main)
    gtest_discover_tests(capsule_summary_test)

    function(capsule_info_test name expected)
        add_test(NAME Info.${name} COMMAND capsule-info ${ARGN})
        set_tests_properties(Info.${name} PROPERTIES PASS_REGULAR_EXPRESSION "${expected}")
    endfunction()
    set(recordings ${PROJECT_SOURCE_DIR}/testdata)
    capsule_info_test(SaysThatNothingIsMissing "400 increments in 00:00:01.000, 2.*missing +nothing"
        ${recordings}/at-rest.bsr)
    capsule_info_test(SaysWhatIsMissingAndWhy
        "missing +0.5959 s at 00:00:00.772.*not come at their times: 1.*started again: 10"
        ${recordings}/loose-wire.bsr)
    capsule_info_test(SaysThatAFileIsNoRecording "README.md.*not a recording" ${PROJECT_SOURCE_DIR}/README.md)
    add_test(NAME Info.FailsWithoutAFile COMMAND capsule-info)
    set_tests_properties(Info.FailsWithoutAFile PROPERTIES WILL_FAIL TRUE)
endif()
