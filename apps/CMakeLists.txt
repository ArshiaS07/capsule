# The programs for a PC.

add_library(capsule_apps STATIC summary.cpp table.cpp)
target_link_libraries(capsule_apps PUBLIC capsule::decoder PRIVATE capsule_options)

foreach(name IN ITEMS decode info)
    add_executable(capsule-${name} ${name}.cpp)
    target_link_libraries(capsule-${name} PRIVATE capsule_apps pl::record capsule_options)
endforeach()

if(CAPSULE_BUILD_TESTS)
    add_executable(capsule_apps_test summary.test.cpp table.test.cpp)
    target_link_libraries(capsule_apps_test PRIVATE
        capsule_apps capsule_options GTest::gmock_main)
    gtest_discover_tests(capsule_apps_test)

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

    function(capsule_decode_test name expected)
        add_test(NAME Decode.${name} COMMAND capsule-decode ${ARGN})
        set_tests_properties(Decode.${name} PROPERTIES PASS_REGULAR_EXPRESSION "${expected}")
    endfunction()
    capsule_decode_test(WritesEveryIncrement "started: 20[-0-9]+ [:0-9]+ UTC.*rows: 400.*gaps: 0.*missing .s.: 0.0000.*clipped: 0"
        ${recordings}/at-rest.bsr)
    capsule_decode_test(SaysWhatIsMissing "rows: 964.*gaps: 1.*missing .s.: 0.5959"
        ${recordings}/loose-wire.bsr)
    capsule_decode_test(SaysTheRangesInSiUnits "17.4533.*78.4532" ${recordings}/at-rest.bsr)
    capsule_decode_test(SaysThatAFileIsNoRecording "not a recording" ${PROJECT_SOURCE_DIR}/README.md)
    capsule_decode_test(NeedsAFile "usage:")
endif()
