// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_TEST_DEATH_TEST_H
#define DECIMAL128C_TEST_DEATH_TEST_H

#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

// Fork-based death testing: C traps via impossible() -> abort() (SIGABRT),
// which can't be caught in-process. EXPECT_TRAP runs `stmt` in a forked child
// and checks it did NOT exit cleanly. POSIX-only (macOS/Linux); MSVC is out of
// scope. Each test .c defines `static int failures = 0;`.

#ifndef CHECK
#define CHECK(cond, ...)                                          \
    do {                                                          \
        if (!(cond)) {                                            \
            failures++;                                           \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);  \
            fprintf(stderr, __VA_ARGS__);                         \
            fprintf(stderr, "\n");                                \
        }                                                         \
    } while (0)
#endif

#define EXPECT_TRAP(label, stmt)                                       \
    do {                                                               \
        pid_t pid = fork();                                            \
        if (pid == 0) {                                                \
            freopen("/dev/null", "w", stderr); /* hush abort message */ \
            stmt;                                                      \
            _exit(0); /* reached only if no trap -> a bug */           \
        }                                                              \
        int status = 0;                                                \
        waitpid(pid, &status, 0);                                      \
        int trapped = !(WIFEXITED(status) && WEXITSTATUS(status) == 0); \
        CHECK(trapped, "expected trap: %s", label);                   \
    } while (0)

#endif
