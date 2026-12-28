// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaCase.h"

#include <stdio.h>
#include <string.h>

ResultValue rv_dec(D128 d) {
    ResultValue v;
    memset(&v, 0, sizeof v);
    v.kind = RV_DEC;
    v.dec = d;
    return v;
}

ResultValue rv_int(int64_t n) {
    ResultValue v;
    memset(&v, 0, sizeof v);
    v.kind = RV_INT;
    v.i = n;
    return v;
}

ResultValue rv_bool(bool b) {
    ResultValue v;
    memset(&v, 0, sizeof v);
    v.kind = RV_BOOL;
    v.b = b;
    return v;
}

ResultValue rv_cmp(Comparison754 c) {
    ResultValue v;
    memset(&v, 0, sizeof v);
    v.kind = RV_CMP;
    v.cmp = c;
    return v;
}

ResultValue rv_str(const char *s) {
    ResultValue v;
    memset(&v, 0, sizeof v);
    v.kind = RV_STR;
    size_t n = strlen(s);
    if (n >= RC_OPSTR) { n = RC_OPSTR - 1; }
    memcpy(v.str, s, n);
    v.str[n] = '\0';
    return v;
}

bool rv_equalsByKind(const ResultValue *a, const ResultValue *b) {
    if (a->kind != b->kind) { return false; }
    switch (a->kind) {
    case RV_DEC: return d128_bitwiseEQ(a->dec, b->dec);
    case RV_INT: return a->i == b->i;
    case RV_BOOL: return a->b == b->b;
    case RV_CMP: return a->cmp == b->cmp;
    case RV_STR: return strcmp(a->str, b->str) == 0;
    }
    return false;
}

void rv_describe(const ResultValue *v, char *out, size_t outSize) {
    switch (v->kind) {
    case RV_DEC:
        snprintf(out, outSize, "D128(%llx:%llx)",
                 (unsigned long long)d128_rawHi64(v->dec), (unsigned long long)d128_rawLo64(v->dec));
        break;
    case RV_INT:
        snprintf(out, outSize, "int(%lld)", (long long)v->i);
        break;
    case RV_BOOL:
        snprintf(out, outSize, "bool(%s)", (v->b) ? "true" : "false");
        break;
    case RV_CMP:
        snprintf(out, outSize, "cmp(%d)", v->cmp);
        break;
    case RV_STR:
        snprintf(out, outSize, "str(%s)", v->str);
        break;
    }
}
