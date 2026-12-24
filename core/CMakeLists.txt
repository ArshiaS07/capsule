# capsule::core, what the firmware decides and calculates. It touches no register, pin or clock of the
# chip, so it is tested on a PC. Every source has its unit test beside it, <source>.test.cpp, and these
# become one program.

set(parts
    acquisition
    integrator
    lsm6dsv16x
    message
    sample_clock
    strapdown)

list(TRANSFORM parts APPEND .c OUTPUT_VARIABLE sources)
add_library(capsule_core STATIC ${sources})
add_library(capsule::core ALIAS capsule_core)
target_include_directories(capsule_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(capsule_core PRIVATE pl::byteorder capsule_options)

if(NOT CMAKE_CROSSCOMPILING)
    list(TRANSFORM parts APPEND .test.cpp OUTPUT_VARIABLE tests)
    add_executable(capsule_core_test ${tests})
    target_compile_definitions(capsule_core_test PRIVATE REPOSITORY="${PROJECT_SOURCE_DIR}")
    target_link_libraries(capsule_core_test PRIVATE capsule::core capsule_options GTest::gmock_main)
    gtest_discover_tests(capsule_core_test)
endif()
