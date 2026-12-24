# capsule: a motion sensor on a USB cable. The firmware, and what a PC needs to read it.
#
# With the toolchain of the chip this builds the firmware, without one the tests on a PC.

cmake_minimum_required(VERSION 3.25)
project(capsule VERSION 0.1.0 LANGUAGES C)

# Directory scope: capsule's targets only, also when it is a subdirectory of another project.
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CAPSULE_WARNINGS_AS_ERRORS "Treat warnings in capsule's own targets as errors" ${PROJECT_IS_TOP_LEVEL})
option(CAPSULE_BUILD_APPS "Build the programs for a PC (needs pl-record)" ${PROJECT_IS_TOP_LEVEL})
option(CAPSULE_BUILD_TESTS "Build the tests for a PC (needs GoogleTest)" ${PROJECT_IS_TOP_LEVEL})
set(CAPSULE_SANITIZERS "" CACHE STRING "Sanitizers for capsule's own targets, e.g. address,undefined")

# Linked PRIVATE into capsule's own targets.
add_library(capsule_options INTERFACE)
target_compile_options(capsule_options INTERFACE
    -Wall -Wextra -Wshadow -Wpedantic -Wconversion
    $<$<COMPILE_LANGUAGE:C>:-Wdouble-promotion>  # the chip calculates with float only
    $<$<COMPILE_LANGUAGE:C>:-Wstrict-prototypes>
    $<$<COMPILE_LANGUAGE:C>:-Wmissing-prototypes>
    $<$<BOOL:${CAPSULE_WARNINGS_AS_ERRORS}>:-Werror>)
if(CAPSULE_SANITIZERS)
    target_compile_options(capsule_options INTERFACE
        -fsanitize=${CAPSULE_SANITIZERS} -fno-sanitize-recover=all -fno-omit-frame-pointer)
    target_link_options(capsule_options INTERFACE -fsanitize=${CAPSULE_SANITIZERS})
endif()

if(CMAKE_CROSSCOMPILING)
    add_compile_options(-ffunction-sections -fdata-sections)  # the linker drops what is not used
    set(CAPSULE_BUILD_TESTS OFF)
else()
    enable_language(CXX)
endif()
if(CAPSULE_BUILD_TESTS)
    enable_testing()
    find_package(GTest REQUIRED)
    include(GoogleTest)
endif()

add_subdirectory(external/pl EXCLUDE_FROM_ALL SYSTEM)
add_subdirectory(external/pl-link EXCLUDE_FROM_ALL SYSTEM)

add_subdirectory(core)
if(CMAKE_CROSSCOMPILING)
    add_subdirectory(firmware)
else()
    add_subdirectory(capsule)
    if(CAPSULE_BUILD_APPS)
        add_subdirectory(external/pl-record EXCLUDE_FROM_ALL SYSTEM)
        add_subdirectory(apps)
    endif()
endif()
