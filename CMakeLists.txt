# capsule: a motion sensor on a USB cable. The firmware, and what a PC needs to read it.

cmake_minimum_required(VERSION 3.25)
project(capsule VERSION 0.1.0 LANGUAGES C)

# Directory scope: capsule's targets only, also when it is a subdirectory of another project.
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(CAPSULE_WARNINGS_AS_ERRORS "Treat warnings in capsule's own targets as errors" ${PROJECT_IS_TOP_LEVEL})

# Linked PRIVATE into capsule's own targets.
add_library(capsule_options INTERFACE)
target_compile_options(capsule_options INTERFACE
    -Wall -Wextra -Wshadow -Wdouble-promotion -Wpedantic -Wconversion
    -Wstrict-prototypes -Wmissing-prototypes
    $<$<BOOL:${CAPSULE_WARNINGS_AS_ERRORS}>:-Werror>)

if(CMAKE_CROSSCOMPILING)
    add_compile_options(-ffunction-sections -fdata-sections)  # the linker drops what is not used
endif()

add_subdirectory(external/pl EXCLUDE_FROM_ALL SYSTEM)

add_subdirectory(firmware)
