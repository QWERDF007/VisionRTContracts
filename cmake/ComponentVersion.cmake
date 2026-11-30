include_guard(GLOBAL)

# Generates a private C++ header with component version, git identity, and UTC build timestamp.
# Only the component's own Version.cpp should include the generated header so public headers stay stable.
function(visionrt_generate_version_data)
    cmake_parse_arguments(ARG "" "PREFIX;VERSION;REPO_DIR;OUTPUT" "" ${ARGN})
    if(NOT ARG_PREFIX OR NOT ARG_OUTPUT)
        message(FATAL_ERROR "visionrt_generate_version_data requires PREFIX and OUTPUT")
    endif()

    set(_commit "unknown")
    set(_branch "unknown")
    find_package(Git QUIET)
    if(GIT_FOUND AND ARG_REPO_DIR AND EXISTS "${ARG_REPO_DIR}")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${ARG_REPO_DIR}" rev-parse HEAD
            OUTPUT_VARIABLE _git_commit
            RESULT_VARIABLE _commit_rc
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        if(_commit_rc EQUAL 0 AND _git_commit MATCHES "^[0-9a-fA-F]+$")
            set(_commit "${_git_commit}")
        endif()

        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${ARG_REPO_DIR}" rev-parse --abbrev-ref HEAD
            OUTPUT_VARIABLE _git_branch
            RESULT_VARIABLE _branch_rc
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        if(_branch_rc EQUAL 0 AND NOT _git_branch STREQUAL "")
            set(_branch "${_git_branch}")
        endif()
    endif()

    string(TIMESTAMP _built_at_epoch "%s" UTC)
    if(NOT _built_at_epoch MATCHES "^[0-9]+$")
        set(_built_at_epoch 0)
    endif()
    string(TIMESTAMP _build_time_utc "%Y-%m-%d %H:%M:%S UTC" UTC)

    foreach(_var IN ITEMS ARG_VERSION _commit _branch _build_time_utc)
        string(REPLACE "\\" "\\\\" ${_var} "${${_var}}")
        string(REPLACE "\"" "\\\"" ${_var} "${${_var}}")
    endforeach()

    get_filename_component(_out_dir "${ARG_OUTPUT}" DIRECTORY)
    file(MAKE_DIRECTORY "${_out_dir}")

    set(_content
"#pragma once

#define ${ARG_PREFIX}_VERSION_LITERAL \"${ARG_VERSION}\"
#define ${ARG_PREFIX}_COMMIT_LITERAL \"${_commit}\"
#define ${ARG_PREFIX}_BRANCH_LITERAL \"${_branch}\"
#define ${ARG_PREFIX}_BUILD_TIME_UTC_LITERAL \"${_build_time_utc}\"
#define ${ARG_PREFIX}_BUILT_AT_EPOCH ${_built_at_epoch}LL
")
    set(_stamp_tmp "${ARG_OUTPUT}.tmp")
    file(WRITE "${_stamp_tmp}" "${_content}")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_stamp_tmp}" "${ARG_OUTPUT}"
    )
    file(REMOVE "${_stamp_tmp}")
endfunction()
