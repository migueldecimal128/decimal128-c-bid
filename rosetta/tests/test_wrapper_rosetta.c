// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Rosetta — the public-API (wrapper) runner (RosettaHarnessAlignmentWorkOrder.md): the same
// corpora and files as the core runner, minus this port's wrapper exclusions,
// driven through the public API (built against rosetta_pub). One ctest per
// source, one per native file (native.index minus native.exclude,
// NativeCorpus.cmake), and a native selection check; every file's counts must
// equal its expected.tsv row and no case may fail.

#include "rosetta_run.h"

static int test_rosettaWrapperDectest(void) { return runSource("dectest"); }
static int test_rosettaWrapperFptest(void) { return runSource("fptest"); }
static int test_rosettaWrapperIntel(void) { return runSource("intel"); }
static int test_rosettaWrapperCairo(void) { return runSource("cairo"); }

// The native files run are exactly expected.tsv's native rows.
static int test_rosettaWrapperNativeSelection(void) {
    return checkNativeSelection((const char *const *)nativeArgv, nativeArgc);
}

// One native file per ctest, checked against its own row.
static int test_rosettaWrapperNative(void) { return runNativeFile(nativeArgv[0]); }

int main(int argc, char **argv) {
    return rosettaMain(argc, argv, test_rosettaWrapperDectest, test_rosettaWrapperFptest, test_rosettaWrapperIntel, test_rosettaWrapperCairo,
                       test_rosettaWrapperNativeSelection, test_rosettaWrapperNative);
}
