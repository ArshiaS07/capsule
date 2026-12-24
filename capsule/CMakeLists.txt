# capsule::decoder, what a PC needs to read the capsule: from bytes to increments and reports.

add_library(capsule_decoder STATIC decoder.cpp)
add_library(capsule::decoder ALIAS capsule_decoder)
target_include_directories(capsule_decoder PUBLIC ${PROJECT_SOURCE_DIR})
target_compile_features(capsule_decoder PUBLIC cxx_std_23)
target_link_libraries(capsule_decoder PRIVATE capsule::core pl::byteorder pl::link capsule_options)

if(CAPSULE_BUILD_TESTS)
    add_executable(capsule_decoder_test decoder.test.cpp)
    target_compile_definitions(capsule_decoder_test PRIVATE REPOSITORY="${PROJECT_SOURCE_DIR}")
    target_link_libraries(capsule_decoder_test PRIVATE
        capsule::decoder capsule::core pl::link capsule_options GTest::gmock_main)
    gtest_discover_tests(capsule_decoder_test)
endif()
