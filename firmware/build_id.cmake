# Writes build_id.h, with the first 8 digits of the commit that is built. 0 means that a file was changed
# since then. Runs in every build, and touches the header only if the number has changed.

execute_process(
    COMMAND git describe --always --exclude=* --abbrev=8 --dirty
    WORKING_DIRECTORY ${SOURCE_DIR}
    OUTPUT_VARIABLE commit
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)

if(commit MATCHES "^[0-9a-f]+$")
    string(SUBSTRING ${commit} 0 8 commit)
else()
    set(commit 0)
endif()

file(CONFIGURE OUTPUT ${HEADER} CONTENT "#define BUILD_ID 0x@commit@u\n" @ONLY)
