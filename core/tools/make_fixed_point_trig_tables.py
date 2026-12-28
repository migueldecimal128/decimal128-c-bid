#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
"""Writes core/include/FixedPointTrigTables.h: the fixed-point constants of the
trigonometric functions (FixedPointTrig.c), from python-flint 0.9.0 (Arb ball
arithmetic, 640 bits), each rounded to nearest. Run from the repository root:

    python3 core/tools/make_fixed_point_trig_tables.py > core/include/FixedPointTrigTables.h
"""
import flint

flint.ctx.prec = 640
ONE = flint.arb(1)


def words(v, frac_bits, n):
    """v (an arb, 0 <= v < 2^(64n - frac_bits)) rounded to nearest, as n words, least significant first."""
    scaled = v * flint.arb(2) ** frac_bits
    lo = (scaled - flint.arb(1) / 2).ceil().unique_fmpz()   # floor(scaled + 1/2), checked unique
    hi = (scaled + flint.arb(1) / 2).floor().unique_fmpz()
    assert lo == hi, "rounding not decided at this precision"
    k = int(lo)
    assert 0 <= k < 1 << (64 * n)
    return [(k >> (64 * i)) & ((1 << 64) - 1) for i in range(n)]


def row(ws):
    return "{" + ", ".join("0x%016xu" % w for w in ws) + "}"


def table(name, comment, values):
    print("// " + comment)
    print("static const uint64_t %s[%d][3] = {" % (name, len(values)))
    for v in values:
        print("    " + row(words(v, 192, 3)) + ",")
    print("};")


def floor_words(v, frac_bits, n):
    """v rounded down, as n words, least significant first."""
    k = int((v * flint.arb(2) ** frac_bits).floor().unique_fmpz())
    return [(k >> (64 * i)) & ((1 << 64) - 1) for i in range(n)]


pi = flint.arb.pi()
print("// SPDX-FileCopyrightText: 2026 MiguelDecimal128\n// SPDX-License-Identifier: MIT")
print("// Fixed-point constants of the trigonometric functions (FixedPointTrig.c), least")
print("// significant word first, 192 fraction bits, rounded to nearest: written by")
print("// core/tools/make_fixed_point_trig_tables.py (python-flint 0.9.0, 640 bits).")
print("#ifndef FIXED_POINT_TRIG_TABLES_H")
print("#define FIXED_POINT_TRIG_TABLES_H")
print("#include <stdint.h>")
print("// pi / 4")
print("static const uint64_t TRIG_PI_OVER_4[3] = " + row(words(pi / 4, 192, 3)) + ";")
print("// 1/pi, 512 fraction bits, rounded down")
print("static const uint64_t TRIG_INV_PI[8] = " + row(floor_words(1 / pi, 512, 8)) + ";")
table("TRIG_SIN", "sin(pi j / 1024), j from 0 to 256", [(pi * j / 1024).sin() for j in range(257)])
table("TRIG_VERS", "1 - cos(pi j / 1024), j from 0 to 256", [ONE - (pi * j / 1024).cos() for j in range(257)])
table("TRIG_ATAN_MID", "atan((2j + 1) / 128), j from 0 to 63: the arctangents of the midpoints of the steps of 1/64",
      [(flint.arb(2 * j + 1) / 128).atan() for j in range(64)])
table("TRIG_ODD_INV", "1/(2k + 1), k from 0 to 14 (entry 0 unused)",
      [flint.arb(0)] + [ONE / (2 * k + 1) for k in range(1, 15)])


def decimal_const(name, v):
    """v in [0.1, 10) as 34 digits rounded down, c * 10^-33, and whether the rest is above a half."""
    s = v * flint.arb(10) ** 33
    c = int(s.floor().unique_fmpz())
    above = s - c - flint.arb(1) / 2
    assert above > 0 or above < 0, "half not decided"
    print("#define %s_C wordsToUnsigned128(0x%016xu, 0x%016xu)" % (name, c >> 64, c & ((1 << 64) - 1)))
    print("#define %s_ABOVE_HALF %s" % (name, "true" if above > 0 else "false"))


print("// pi/2, 3pi/4 and pi as c * 10^-33 and pi/4 as c * 10^-34, c their first 34 digits, and whether the rest")
print("// is above a half of the last digit: the special values of atan and atan2 (fixedNudge rounds them)")
decimal_const("TRIG_DEC_PI_OVER_4", pi / 4 * 10)
decimal_const("TRIG_DEC_PI_OVER_2", pi / 2)
decimal_const("TRIG_DEC_3PI_OVER_4", pi * 3 / 4)
decimal_const("TRIG_DEC_PI", pi)
print("#endif")
