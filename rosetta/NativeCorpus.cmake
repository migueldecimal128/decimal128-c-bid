# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
#
# The native corpus files a Rosetta runner runs: every file in
# resources/rosetta/native.index, minus this port's lines in
# resources/rosetta/native.exclude (NativeCorpusExclusionWorkOrder.md). Ports
# never list native/ themselves, so excluding or re-enabling a file is a change
# in decimal128-resources only.
#
# native.exclude lines: `<port>[:<runner>] <file> <reason>`, `#` comments. A line
# without a runner applies to every runner of the port. Errors (D-4), reported at
# configure time: an exclusion of ours naming a file not in the index, an
# exclusion with no reason, an index entry with no file on disk.
#
#   native_corpus_select(<rosetta dir> <port> <runner> <out var>)
#
# sets <out var> to the files to run, in index order, prints each exclusion with
# its reason, and re-runs configure when either file changes.

function(native_corpus_select ROSETTA_DIR PORT RUNNER OUT_VAR)
    set(index_file "${ROSETTA_DIR}/native.index")
    set(exclude_file "${ROSETTA_DIR}/native.exclude")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${index_file}" "${exclude_file}")

    # Index: one file name per content line.
    file(STRINGS "${index_file}" index_lines)
    set(indexed "")
    foreach(line IN LISTS index_lines)
        string(STRIP "${line}" line)
        if(line STREQUAL "" OR line MATCHES "^#")
            continue()
        endif()
        list(APPEND indexed "${line}")
    endforeach()

    # Exclusions for this port and runner.
    file(STRINGS "${exclude_file}" exclude_lines)
    set(excluded "")
    set(n 0)
    foreach(line IN LISTS exclude_lines)
        math(EXPR n "${n} + 1")
        string(STRIP "${line}" line)
        if(line STREQUAL "" OR line MATCHES "^#")
            continue()
        endif()
        if(NOT line MATCHES "^([^ \t:]+)(:([^ \t]+))?([ \t]+([^ \t]+))?([ \t]+(.*))?$")
            message(FATAL_ERROR "native.exclude:${n}: cannot parse '${line}'")
        endif()
        set(line_port "${CMAKE_MATCH_1}")
        set(line_runner "${CMAKE_MATCH_3}")
        set(line_file "${CMAKE_MATCH_5}")
        set(line_reason "${CMAKE_MATCH_7}")
        if(NOT line_port STREQUAL PORT)
            continue()  # another port's line
        endif()
        if(NOT line_runner STREQUAL "" AND NOT line_runner STREQUAL RUNNER)
            continue()  # another runner's line
        endif()
        if(line_file STREQUAL "" OR line_reason STREQUAL "")
            message(FATAL_ERROR "native.exclude:${n}: exclusion has no reason")
        endif()
        list(FIND indexed "${line_file}" at)
        if(at EQUAL -1)
            message(FATAL_ERROR "native.exclude:${n}: ${line_file} is not in native.index (stale exclusion)")
        endif()
        list(FIND excluded "${line_file}" seen)
        if(seen EQUAL -1)
            list(APPEND excluded "${line_file}")
            message(STATUS "native ${RUNNER}: excluded ${line_file}: ${line_reason}")
        endif()
    endforeach()

    set(run "")
    foreach(f IN LISTS indexed)
        list(FIND excluded "${f}" at)
        if(NOT at EQUAL -1)
            continue()
        endif()
        if(NOT EXISTS "${ROSETTA_DIR}/native/${f}")
            message(FATAL_ERROR "native.index lists ${f}, which is not in native/")
        endif()
        list(APPEND run "${f}")
    endforeach()
    list(LENGTH run n_run)
    list(LENGTH excluded n_excluded)
    message(STATUS "native ${RUNNER}: ${n_run} files, ${n_excluded} excluded")
    if(n_run EQUAL 0)
        message(FATAL_ERROR "native.index selects no files for ${PORT}:${RUNNER}")
    endif()
    set(${OUT_VAR} "${run}" PARENT_SCOPE)
endfunction()
