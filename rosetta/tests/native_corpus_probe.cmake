# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
# test_native_corpus.c's driver: runs native_corpus_select (NativeCorpus.cmake)
# in script mode and prints the selection as `RUN:<file;file;...>`. Errors are
# its FATAL_ERRORs (non-zero exit).
#
#   cmake -DNATIVE_CORPUS_CMAKE=<file> -DROSETTA_DIR=<dir> -DPORT=<port>
#         -DRUNNER=<runner> -P native_corpus_probe.cmake
include("${NATIVE_CORPUS_CMAKE}")
native_corpus_select("${ROSETTA_DIR}" "${PORT}" "${RUNNER}" selection)
message(STATUS "RUN:${selection}")
