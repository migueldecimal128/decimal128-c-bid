// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "D128.h"
#include "D128Parse.h"
#include "D128Print.h"

// The parenthesised NaN payload -- NanParenPayloadWorkOrder.md §5.
//
// "NaN(123)" is an alternative spelling of "NaN123", positional and balanced:
// the '(' must follow the word immediately, at least one digit must appear,
// and the ')' must be the last character of the input. The two spellings are
// required to produce bit-identical values, so every acceptance case here
// asserts against its bare twin rather than against a second table of expected
// encodings -- the forms cannot drift apart.
//
// The reject set fails as PARSE_STATUS_FAILURE_PARSING_NAN, which the boundary
// API surfaces only as a false return; ParseStatus does not cross d128_parse.
static int failures = 0;
#define CHECK(cond, ...)                                         \
    do {                                                         \
        if (!(cond)) {                                           \
            failures++;                                          \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
            fprintf(stderr, __VA_ARGS__);                        \
            fprintf(stderr, "\n");                               \
        }                                                        \
    } while (0)

// Parenthesised spelling paired with the bare spelling it must equal.
static const char *const equivalentPairs[][2] = {
    {"NaN(123)", "NaN123"},
    {"sNaN(5)", "sNaN5"},
    {"-qNaN(7)", "-qNaN7"},
    {"nan(0)", "nan0"},
    {"NaN(0001)", "NaN0001"},
    {"-sNaN(45)", "-sNaN45"},
};

static const char *const rejects[] = {
    "NaN()",      // no digit inside the parentheses
    "NaN(",       // unbalanced, no digit
    "NaN(1",      // unbalanced
    "NaN(1]",     // mismatched closer
    "NaN(1)2(3)", // the legacy base read this as payload 123; not this form
    "NaN(1)x",    // ')' is not the last character
    "NaN)1(",     // reversed
    "NaN (1)",    // '(' does not follow the word immediately
    "NaN[1]",     // square brackets are not this form
    "NaN{1}",     // curly braces are not this form
    "NaN(abc)",   // the payload alphabet is decimal digits, not strtod's
    "NaN(0x1c8)", // likewise
    "NaN(1_2)",   // the underscore separator does not reach NaN payloads
};

// The spellings the restructured digit loop must not regress.
static const char *const bareStillAccepted[] = {
    "NaN", "nan", "-NaN", "qNaN", "sNaN", "-sNaN",
    "NaN123", "qNaN7", "sNaN5", "-sNaN45", "NaN0",
};

static void checkRendersBare(const char *input, const char *expected) {
    char buf[64];
    d128_format(d128_parseOrNaN(input), FORMAT_AUTO, buf);
    CHECK(strcmp(buf, expected) == 0, "format(\"%s\") = \"%s\", expected \"%s\"", input, buf,
          expected);
}

// The parenthesised form encodes identically to the bare form.
static void test_parenFormEqualsBareForm(void) {
    const size_t pairCount = sizeof(equivalentPairs) / sizeof(equivalentPairs[0]);
    for (size_t i = 0; i < pairCount; i++) {
        const char *paren = equivalentPairs[i][0];
        const char *bare = equivalentPairs[i][1];
        D128 p, b;
        bool okP = d128_parse(paren, &p);
        bool okB = d128_parse(bare, &b);
        CHECK(okP, "d128_parse(\"%s\") expected to succeed", paren);
        CHECK(okB, "d128_parse(\"%s\") expected to succeed", bare);
        if (okP && okB) {
            CHECK(d128_bitwiseEQ(p, b), "\"%s\" and \"%s\" must encode identically", paren, bare);
        }
    }
}

// The malformed spellings are rejected.
static void test_rejectsMalformedParenPayload(void) {
    const size_t rejectCount = sizeof(rejects) / sizeof(rejects[0]);
    for (size_t i = 0; i < rejectCount; i++) {
        D128 d;
        CHECK(!d128_parse(rejects[i], &d), "d128_parse(\"%s\") expected to fail, but succeeded",
              rejects[i]);
    }
}

// Restructuring the digit loop must not regress the bare spellings.
static void test_bareSpellingsStillParse(void) {
    const size_t bareCount = sizeof(bareStillAccepted) / sizeof(bareStillAccepted[0]);
    for (size_t i = 0; i < bareCount; i++) {
        D128 d;
        CHECK(d128_parse(bareStillAccepted[i], &d), "d128_parse(\"%s\") expected to succeed",
              bareStillAccepted[i]);
    }
}

// Rendering never emits parentheses.
static void test_rendersBare(void) {
    checkRendersBare("NaN(123)", "NaN123");
    checkRendersBare("-sNaN(45)", "-sNaN45");
    checkRendersBare("NaN(0001)", "NaN1");
    checkRendersBare("NaN(0)", "NaN");
}

// The 33-digit limit counts digits AS WRITTEN, inside the parentheses exactly
// as it counts bare ones: 34 digits is non-canonical and reads as payload zero
// (IEEE 754-2019 §3.5.2).
static void test_digitLimitCountsAsWritten(void) {
    {
        char paren33[64], bare33[64], paren34[64];
        int n = 0;
        memcpy(paren33, "NaN(", 4);
        memcpy(bare33, "NaN", 3);
        memcpy(paren34, "NaN(", 4);
        for (n = 0; n < 33; n++) {
            paren33[4 + n] = '9';
            bare33[3 + n] = '9';
            paren34[4 + n] = '9';
        }
        paren33[4 + 33] = ')';
        paren33[4 + 34] = '\0';
        bare33[3 + 33] = '\0';
        paren34[4 + 33] = '9'; // the 34th digit
        paren34[4 + 34] = ')';
        paren34[4 + 35] = '\0';

        D128 p33, b33, p34;
        bool okP33 = d128_parse(paren33, &p33);
        bool okB33 = d128_parse(bare33, &b33);
        bool okP34 = d128_parse(paren34, &p34);
        CHECK(okP33 && okB33 && okP34, "33/34-digit paren payloads parse");
        if (okP33 && okB33) {
            CHECK(d128_bitwiseEQ(p33, b33), "33-digit paren payload equals its bare twin");
            U128 payload33 = d128_nanPayload(p33);
            CHECK(payload33.dw0 != 0 || payload33.dw1 != 0, "33-digit payload is kept");
        }
        if (okP34) {
            U128 payload34 = d128_nanPayload(p34);
            CHECK(payload34.dw0 == 0 && payload34.dw1 == 0,
                  "34-digit payload is non-canonical and reads as zero");
        }
    }
}

int main(void) {
    test_parenFormEqualsBareForm();
    test_rejectsMalformedParenPayload();
    test_bareSpellingsStillParse();
    test_rendersBare();
    test_digitLimitCountsAsWritten();
    if (failures == 0) {
        printf("nan_paren_payload: all checks passed\n");
        return 0;
    }
    fprintf(stderr, "nan_paren_payload: %d failure(s)\n", failures);
    return 1;
}
