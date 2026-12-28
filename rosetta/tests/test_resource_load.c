// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// The shared corpora are reachable: dqAdd.decTest loads and has content.

#include <stdio.h>
#include <string.h>

#ifndef ROSETTA_DATA_DIR
#define ROSETTA_DATA_DIR "."
#endif

static int failures = 0;

static void test_loadDqAdd(void) {
    FILE *f = fopen(ROSETTA_DATA_DIR "/dectest/dqAdd.decTest", "r");
    if (f == NULL) {
        failures++;
        fprintf(stderr, "FAIL dqAdd.decTest not found under %s\n", ROSETTA_DATA_DIR);
        return;
    }
    char line[512];
    long bytes = 0;
    int sawDqadd = 0;
    while (fgets(line, sizeof line, f) != NULL) {
        bytes += (long)strlen(line);
        if (strstr(line, "dqadd") != NULL) { sawDqadd = 1; }
    }
    fclose(f);
    if (bytes == 0 || !sawDqadd) {
        failures++;
        fprintf(stderr, "FAIL dqAdd.decTest content\n");
    }
}

int main(void) {
    test_loadDqAdd();
    if (failures != 0) { return 1; }
    printf("test_resource_load: OK\n");
    return 0;
}
