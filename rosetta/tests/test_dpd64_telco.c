// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
//
// Decimal64 (DPD) decode oracle. Validates d128_from_dpd64 against the Cowlishaw
// telco corpus: each duration is stored twice -- once as a dpd64 word (.testr /
// .1e6r) and once as a plain big-endian uint64 integer (.testb / .1e6b). Every
// duration is a small positive integer with exponent 0, so decoding the dpd64
// word must be bitwise-equal to the Core factory value FNZ(false, 0, integer).
//
// Records are fixed 8 bytes, big-endian; the 10-record files carry one trailing
// 0x0a byte, which never forms a full record and is ignored by the 8-byte read.
// The 1,000,000-record files (expon180.1e6r / .1e6b) are optional: the test
// skips them if absent.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "D128.h"
#include "D128CodecDpd.h"

#ifndef TELCO_DIR
#define TELCO_DIR "."
#endif

#define RECLEN 8

static int failures = 0;

// Portable big-endian 64-bit integer reader.
static uint64_t read_be_uint64(const uint8_t *bytes) {
    return ((uint64_t)bytes[0] << 56) | ((uint64_t)bytes[1] << 48)
        | ((uint64_t)bytes[2] << 40) | ((uint64_t)bytes[3] << 32)
        | ((uint64_t)bytes[4] << 24) | ((uint64_t)bytes[5] << 16)
        | ((uint64_t)bytes[6] << 8) | ((uint64_t)bytes[7]);
}

// Cross-check every whole 8-byte record of the dpd64 file against the integer
// file. Returns the number of records checked, or -1 if a file is missing.
static long crossCheck(const char *rname, const char *bname) {
    char rpath[1024];
    char bpath[1024];
    snprintf(rpath, sizeof rpath, "%s/%s", TELCO_DIR, rname);
    snprintf(bpath, sizeof bpath, "%s/%s", TELCO_DIR, bname);

    FILE *fr = fopen(rpath, "rb");
    if (fr == NULL) { return -1; }
    FILE *fb = fopen(bpath, "rb");
    if (fb == NULL) {
        fclose(fr);
        return -1;
    }

    long checked = 0;
    uint8_t rbuf[RECLEN];
    uint8_t bbuf[RECLEN];
    while (fread(rbuf, 1, RECLEN, fr) == RECLEN && fread(bbuf, 1, RECLEN, fb) == RECLEN) {
        uint64_t dpd = read_be_uint64(rbuf);
        uint64_t duration = read_be_uint64(bbuf);

        // Durations are small positive integers (exponent 0); guard the zero
        // case anyway so the oracle stays honest.
        D128 expected = (duration == 0)
            ? d128_zero(false, 0)
            : decimalFNZ_64x64(false, 0, (int64_t)duration, 0);
        D128 decoded = d128_from_dpd64((int64_t)dpd);

        if (!d128_bitwiseEQ(decoded, expected)) {
            failures++;
            if (failures <= 10) {
                fprintf(stderr,
                        "FAIL %s record %ld dpd %016llx (int %llu): got %llx:%llx want %llx:%llx\n",
                        rname, checked, (unsigned long long)dpd, (unsigned long long)duration,
                        (unsigned long long)d128_rawHi64(decoded), (unsigned long long)d128_rawLo64(decoded),
                        (unsigned long long)d128_rawHi64(expected), (unsigned long long)d128_rawLo64(expected));
            }
        }
        checked++;
    }
    fclose(fr);
    fclose(fb);
    return checked;
}

// Ten-number smoke set (durations 308, 76, 68, 323, 82, 329, 14, 101, 522, 50).
static void test_telcoSmoke(void) {
    long small = crossCheck("telco.testr", "telco.testb");
    if (small != 10) {
        failures++;
        fprintf(stderr, "FAIL telco smoke: checked %ld records under %s (expected 10)\n", small, TELCO_DIR);
    }
}

// One-million-number corpus (exponential distribution, mean 180, max 2641);
// skipped when the large files are absent.
static void test_telcoOneMillion(void) {
    long large = crossCheck("expon180.1e6r", "expon180.1e6b");
    if (large >= 0 && large != 1000000) {
        failures++;
        fprintf(stderr, "FAIL telco 1e6: checked %ld records (expected 1000000)\n", large);
    }
}

int main(void) {
    test_telcoSmoke();
    test_telcoOneMillion();
    if (failures == 0) {
        printf("test_dpd64_telco: OK\n");
        return 0;
    }
    fprintf(stderr, "test_dpd64_telco: %d failure(s)\n", failures);
    return 1;
}
