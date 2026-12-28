// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// The NaN-payload getter. d128_nanPayload returns a 128-bit payload, not an
// (op, operands, result) tuple, so it stays bespoke — the predicate assertions
// are native cases (nonfinite.txt), and payload round-tripping through
// formatting is covered by nanpayload.txt / printnan.txt.

#include "core_test.h"

static void test_payloadGetter(void) {
    U128 a = d128_nanPayload(d128_infinity(false));
    U128 b = d128_nanPayload(d128_nan_64x64(false, true, 1234, 0));
    U128 c = d128_nanPayload(d128_nan_64x64(true, false, 999, 0));
    CHECK(a.dw0 == 0 && a.dw1 == 0, "infinity payload");
    CHECK(b.dw0 == 1234 && b.dw1 == 0, "sNaN payload");
    CHECK(c.dw0 == 999 && c.dw1 == 0, "qNaN payload");
}

int main(void) {
    test_payloadGetter();
    return finish("test_non_finite_payload");
}
