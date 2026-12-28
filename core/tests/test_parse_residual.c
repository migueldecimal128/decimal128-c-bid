// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// d128_parse — IEEE 754-2019 §5.4.2 convertFromDecimalCharacter, strict form.
//
// The (input, result) coverage lives as native Rosetta cases (parse.txt), run
// through both the core and the public-API harness. What remains here is the
// handful of reject cases the space-delimited native grammar cannot carry: an
// operand that IS empty or contains whitespace can't be written as a single
// native token. These pin that the strict parser rejects them (returns false,
// never a NaN-on-error).

#include "core_test.h"

static void test_rejectsWhitespaceOrEmpty(void) {
    const char *inputs[] = {
        "",      // empty string
        "1 ",    // trailing space after a valid number
        "nan 1", // space between the NaN word and its payload
    };
    for (size_t i = 0; i < sizeof inputs / sizeof inputs[0]; i++) {
        D128 x;
        CHECK(!d128_parse(inputs[i], &x), "d128_parse(\"%s\") expected to fail (empty/whitespace)", inputs[i]);
    }
}

int main(void) {
    test_rejectsWhitespaceOrEmpty();
    return finish("test_parse_residual");
}
