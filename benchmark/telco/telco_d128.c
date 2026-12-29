// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/stat.h>
#include "decimal128.h"

// Monotonic wall-clock in microseconds. POSIX has clock_gettime(CLOCK_MONOTONIC);
// MSVC/Windows has neither, so use the QueryPerformanceCounter high-res timer.
#if defined(_WIN32)
#include <windows.h>
static double monotonic_us(void) {
    LARGE_INTEGER freq, ctr;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&ctr);
    return (double)ctr.QuadPart * 1e6 / (double)freq.QuadPart;
}
#else
static double monotonic_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e6 + (double)ts.tv_nsec / 1e3;
}
#endif

#define INNUMLEN 8
#define MAXFILE 255

// Absolute path to the decimal128-resources submodule, injected by CMake
// (target_compile_definitions). Fallback keeps a bare build compilable.
#ifndef TELCO_RESOURCES_DIR
#define TELCO_RESOURCES_DIR "resources"
#endif

// Portable big-endian 64-bit integer reader
static inline uint64_t read_be_uint64(const uint8_t *bytes) {
    return ((uint64_t)bytes[0] << 56) |
           ((uint64_t)bytes[1] << 48) |
           ((uint64_t)bytes[2] << 40) |
           ((uint64_t)bytes[3] << 32) |
           ((uint64_t)bytes[4] << 24) |
           ((uint64_t)bytes[5] << 16) |
           ((uint64_t)bytes[6] << 8)  |
           ((uint64_t)bytes[7]);
}

// Create every parent directory of `filepath` (mkdir -p on its dirname).
static void ensure_parent_dirs(const char *filepath) {
    char tmp[MAXFILE + 1];
    snprintf(tmp, sizeof tmp, "%s", filepath);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);   // ignore EEXIST
            *p = '/';
        }
    }
}

int main(int argc, char *argv[]) {
    D128 sumT = d128_zero(false, 0);
    D128 sumB = d128_zero(false, 0);
    D128 sumD = d128_zero(false, 0);

    D128 baserate, distrate, basetax, disttax;
    D128 quantum_hundredth;

    Flags flags = flags_make();
    Context ctx_half_even = context_ieee754(&flags);
    Context ctx_toward_zero = context_make(ROUND_TOWARD_ZERO, &flags);

    // Initialize constants
    d128_parse(&baserate, "0.0013");
    d128_parse(&distrate, "0.00894");
    d128_parse(&basetax, "0.0675");
    d128_parse(&disttax, "0.0341");
    d128_parse(&quantum_hundredth, "0.01");

    char filein[MAXFILE + 1] = TELCO_RESOURCES_DIR "/telco/expon180.1e6b";
    const char *tmpdir = getenv("TMPDIR");
    if ((tmpdir == NULL) || (tmpdir[0] == '\0')) { tmpdir = "/tmp"; }
    char fileou[MAXFILE + 1];
    snprintf(fileou, sizeof fileou, "%s/benchmark/telco/out/c/telco.out", tmpdir);
    bool calc = true;
    bool tax = true;

    int j = 0;
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-') {
            if (strcmp(argv[i], "-nocalc") == 0) {
                calc = false;
            } else if (strcmp(argv[i], "-notax") == 0) {
                tax = false;
            } else {
                printf("Flag '%s' ignored\n", argv[i]);
            }
        } else {
            j++;
            if (j == 1) {
                strncpy(filein, argv[i], MAXFILE);
            } else if (j == 2) {
                strncpy(fileou, argv[i], MAXFILE);
            } else {
                printf("Extra parameter '%s' ignored\n", argv[i]);
            }
        }
    }

    printf("telco decimal128-c benchmark; processing '%s'\n", filein);

    ensure_parent_dirs(fileou);
    remove(fileou);

    double usStart = monotonic_us();

    FILE *inp = fopen(filein, "rb");
    if (inp == NULL) {
        printf("Error: file '%s' not found\n", filein);
        return 1;
    }

    FILE *oup = fopen(fileou, "wb");
    if (oup == NULL) {
        fclose(inp);
        printf("Error: file '%s' could not be opened\n", fileou);
        return 1;
    }

    uint8_t buffer[INNUMLEN];
    int numbers = 0;

    while (fread(buffer, 1, INNUMLEN, inp) == INNUMLEN) {
        numbers++;
        char out_str[64];

        if (calc) {
            uint64_t duration = read_be_uint64(buffer);
            int calltype = (int)(duration & 0x01);

            D128 n = d128_fromUInt64(duration);
            D128 rate = (calltype == 0) ? baserate : distrate;
            D128 p = d128_multiply_tte(rate, n);

            // Round price to 2 decimal places using round-half-even
            p = d128_quantize_ctx(p, quantum_hundredth, &ctx_half_even);

            D128 t = p;
            if (tax) {
                // Truncate basic tax to 2 decimal places (round toward zero)
                D128 b = d128_multiply_tte(p, basetax);
                b = d128_quantize_ctx(b, quantum_hundredth, &ctx_toward_zero);
                sumB = d128_add_tte(sumB, b);
                t = d128_add_tte(t, b);

                if (calltype != 0) {
                    // Truncate distance tax to 2 decimal places (round toward zero)
                    D128 d = d128_multiply_tte(p, disttax);
                    d = d128_quantize_ctx(d, quantum_hundredth, &ctx_toward_zero);
                    sumD = d128_add_tte(sumD, d);
                    t = d128_add_tte(t, d);
                }
            }
            sumT = d128_add_tte(sumT, t);
            d128_format(out_str, t, FORMAT_AUTO);
        } else {
            strcpy(out_str, "0.77");
        }

        fprintf(oup, "%s\r\n", out_str);
    }

    fclose(inp);
    fclose(oup);

    double total_us = monotonic_us() - usStart;

    printf("-- telco C benchmark result --\n");
    printf("   %d numbers read from '%s'\n", numbers, filein);
    printf("   Time per number: %7.3fus [%d]\n", total_us / numbers, numbers);
    printf("--\n");

    char strT[64], strB[64], strD[64];
    d128_format(strT, sumT, FORMAT_AUTO);
    d128_format(strB, sumB, FORMAT_AUTO);
    d128_format(strD, sumD, FORMAT_AUTO);

    printf("   sumT = %s\n", strT);
    printf("   sumB = %s\n", strB);
    printf("   sumD = %s\n", strD);

    return 0;
}
