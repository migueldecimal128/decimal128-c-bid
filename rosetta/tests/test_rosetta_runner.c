// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Rosetta — the core runner (RosettaHarnessAlignmentWorkOrder.md). One ctest per
// source, one per native file (native.index minus native.exclude,
// NativeCorpus.cmake), and a native selection check; every file's counts must
// equal its expected.tsv row and no case may fail.

#include "rosetta_run.h"

static int test_rosettaCoreDectest(void) { return runSource("dectest"); }
static int test_rosettaCoreFptest(void) { return runSource("fptest"); }
static int test_rosettaCoreIntel(void) { return runSource("intel"); }
static int test_rosettaCoreCairo(void) { return runSource("cairo"); }

// The native files run are exactly expected.tsv's native rows.
static int test_rosettaCoreNativeSelection(void) {
    return checkNativeSelection((const char *const *)nativeArgv, nativeArgc);
}

// One native file per ctest, checked against its own row.
static int test_rosettaCoreNative(void) { return runNativeFile(nativeArgv[0]); }

int main(int argc, char **argv) {
    return rosettaMain(argc, argv, test_rosettaCoreDectest, test_rosettaCoreFptest, test_rosettaCoreIntel, test_rosettaCoreCairo,
                       test_rosettaCoreNativeSelection, test_rosettaCoreNative);
}
