// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// native_corpus_select: native.index minus this port's native.exclude lines
// (NativeCorpusExclusionWorkOrder.md D-1..D-4), on scratch index/exclude files.
// The selection is CMake's (NativeCorpus.cmake, run at configure time), so each
// case drives it through `cmake -P native_corpus_probe.cmake` and reads back the
// selection, the excluded-with-reason lines, and the failure message.

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifndef CMAKE_COMMAND
#define CMAKE_COMMAND "cmake"
#endif

static int failures = 0;

#define CHECK(cond, ...)                                          \
    do {                                                          \
        if (!(cond)) {                                            \
            failures++;                                           \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);  \
            fprintf(stderr, __VA_ARGS__);                         \
            fprintf(stderr, "\n");                                \
        }                                                         \
    } while (0)

static const char *const INDEX = "# header comment\nadd.txt\npow.txt\n\npown.txt\n";

static void writeFile(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(2);
    }
    fputs(text, f);
    fclose(f);
}

// A scratch rosetta dir holding INDEX, the given exclude text, and native/ with
// the indexed files.
static const char *scratch(const char *exclude) {
    static char dir[1024];
    char path[1200];
    snprintf(dir, sizeof dir, "%s/native_corpus_scratch", NATIVE_SCRATCH_DIR);
    mkdir(dir, 0755);
    snprintf(path, sizeof path, "%s/native", dir);
    mkdir(path, 0755);
    static const char *const files[] = {"add.txt", "pow.txt", "pown.txt"};
    for (int i = 0; i < 3; i++) {
        snprintf(path, sizeof path, "%s/native/%s", dir, files[i]);
        writeFile(path, "");
    }
    snprintf(path, sizeof path, "%s/native.index", dir);
    writeFile(path, INDEX);
    snprintf(path, sizeof path, "%s/native.exclude", dir);
    writeFile(path, exclude);
    return dir;
}

// One selection: the probe's combined output into out, the exit status returned.
static int selectIn(const char *rosettaDir, const char *runner, char *out, size_t cap) {
    char cmd[4096];
    snprintf(cmd, sizeof cmd,
             "\"%s\" -DNATIVE_CORPUS_CMAKE=\"%s\" -DROSETTA_DIR=\"%s\" -DPORT=c -DRUNNER=%s -P \"%s\" 2>&1",
             CMAKE_COMMAND, NATIVE_CORPUS_CMAKE, rosettaDir, runner, NATIVE_CORPUS_PROBE);
    FILE *p = popen(cmd, "r");
    if (p == NULL) {
        fprintf(stderr, "cannot run %s\n", cmd);
        exit(2);
    }
    size_t n = fread(out, 1, cap - 1, p);
    out[n] = '\0';
    return pclose(p);
}

static int selectExclude(const char *exclude, const char *runner, char *out, size_t cap) {
    return selectIn(scratch(exclude), runner, out, cap);
}

// True iff the probe succeeded and its run list is exactly `want` (CMake list).
static bool runIs(const char *out, int status, const char *want) {
    char line[512];
    snprintf(line, sizeof line, "RUN:%s\n", want);
    return status == 0 && strstr(out, line) != NULL;
}

static void test_noExclusionsRunsTheIndexInOrder(void) {
    char out[8192];
    int st = selectExclude("# nothing excluded\n", "core", out, sizeof out);
    CHECK(runIs(out, st, "add.txt;pow.txt;pown.txt"), "selection: %s", out);
    CHECK(strstr(out, "excluded ") == NULL || strstr(out, "0 excluded") != NULL, "unexpected exclusion: %s", out);
}

static void test_portWideExclusionAppliesToEveryRunner(void) {
    const char *exclude = "c  pow.txt  still on D38; remove at the D48 switch\n";
    static const char *const runners[] = {"core", "wrapper"};
    for (int i = 0; i < 2; i++) {
        char out[8192];
        int st = selectExclude(exclude, runners[i], out, sizeof out);
        CHECK(runIs(out, st, "add.txt;pown.txt"), "%s selection: %s", runners[i], out);
        CHECK(strstr(out, "excluded pow.txt: still on D38; remove at the D48 switch") != NULL,
              "%s exclusion reason: %s", runners[i], out);
    }
}

static void test_runnerExclusionAppliesToThatRunnerOnly(void) {
    const char *exclude = "c:wrapper pown.txt not exposed on the wrapper\n";
    char out[8192];
    int st = selectExclude(exclude, "wrapper", out, sizeof out);
    CHECK(runIs(out, st, "add.txt;pow.txt"), "wrapper selection: %s", out);
    st = selectExclude(exclude, "core", out, sizeof out);
    CHECK(runIs(out, st, "add.txt;pow.txt;pown.txt"), "core selection: %s", out);
}

static void test_otherPortsLinesAreIgnored(void) {
    const char *exclude = "kotlin pow.txt a Kotlin reason\n"
                          "csharp pow.txt a name starting with ours is another port\n"
                          "go gone.txt another port's stale line is not ours to report\n";
    char out[8192];
    int st = selectExclude(exclude, "core", out, sizeof out);
    CHECK(runIs(out, st, "add.txt;pow.txt;pown.txt"), "selection: %s", out);
}

static void test_staleExclusionFails(void) {
    char out[8192];
    int st = selectExclude("# comment\nc gone.txt removed long ago\n", "core", out, sizeof out);
    CHECK(st != 0, "stale exclusion accepted: %s", out);
    CHECK(strstr(out, "native.exclude:2: gone.txt is not in native.index") != NULL, "stale message: %s", out);
}

static void test_exclusionWithoutReasonFails(void) {
    char out[8192];
    int st = selectExclude("c:core pow.txt\n", "core", out, sizeof out);
    CHECK(st != 0, "reasonless exclusion accepted: %s", out);
    CHECK(strstr(out, "native.exclude:1: exclusion has no reason") != NULL, "missing-reason message: %s", out);
}

static void test_realIndexLoadsAndEveryFileExists(void) {
    char out[65536];
    int st = selectIn(ROSETTA_DATA_DIR, "core", out, sizeof out);
    CHECK(st == 0, "real selection failed: %s", out);
    CHECK(strstr(out, "transcendental_pown.txt") != NULL, "real selection lacks transcendental_pown.txt");
}

int main(void) {
    test_noExclusionsRunsTheIndexInOrder();
    test_portWideExclusionAppliesToEveryRunner();
    test_runnerExclusionAppliesToThatRunnerOnly();
    test_otherPortsLinesAreIgnored();
    test_staleExclusionFails();
    test_exclusionWithoutReasonFails();
    test_realIndexLoadsAndEveryFileExists();
    if (failures != 0) {
        fprintf(stderr, "test_native_corpus: %d failures\n", failures);
        return 1;
    }
    printf("test_native_corpus: OK\n");
    return 0;
}
