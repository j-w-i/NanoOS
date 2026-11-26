/* nano_math.inc: the SDK's libm (included by nano_heap.c; test_math.py includes it on the host).
 *
 * C99 semantics where games depend on them: pow for any exponent (fractional, negative, odd
 * powers of negative bases), floor/ceil/round/trunc at any magnitude (no long overflow), NaN
 * and infinity pass through. Double precision to about 1e-15 relative (exp, log, pow on
 * typical ranges), sin/cos/atan to about 1e-12. Every function is weak: an app that brings its
 * own (OpenLara's nano_libc.c) keeps it.
 * NM(name) names the function (the host test renames them to compare with the system libm). */
#ifndef NM
#define NM(name) name
#endif
#define NM_WEAK __attribute__((weak))
#define NM_LN2_HI 6.93147180369123816490e-01
#define NM_LN2_LO 1.90821492927058770002e-10
#define NM_LN2 0.69314718055994530942
#define NM_PI 3.14159265358979323846
#define NM_HUGE (1.0 / 0.0)
#define NM_NAN (0.0 / 0.0)

static int nm_isnan(double x) { return x != x; }
static int nm_isinf(double x) { return x == NM_HUGE || x == -NM_HUGE; }
static double nm_abs(double x) { return x < 0 ? -x : x; }

NM_WEAK double NM(fabs)(double x) { return x < 0 ? -x : x; }
NM_WEAK float NM(fabsf)(float x) { return x < 0 ? -x : x; }
/* beyond 2^52 every double is a whole number; NaN and infinities fail the test and pass through */
NM_WEAK double NM(trunc)(double x) { return nm_abs(x) < 4503599627370496.0 ? (double)(long long)x : x; }
NM_WEAK double NM(floor)(double x) { double t = NM(trunc)(x); return t > x ? t - 1.0 : t; }
NM_WEAK double NM(ceil)(double x) { double t = NM(trunc)(x); return t < x ? t + 1.0 : t; }
NM_WEAK double NM(round)(double x) { return x < 0 ? -NM(floor)(-x + 0.5) : NM(floor)(x + 0.5); }
NM_WEAK float NM(truncf)(float x) { return (float)NM(trunc)(x); }
NM_WEAK float NM(floorf)(float x) { return (float)NM(floor)(x); }
NM_WEAK float NM(ceilf)(float x) { return (float)NM(ceil)(x); }
NM_WEAK float NM(roundf)(float x) { return (float)NM(round)(x); }
NM_WEAK long NM(lround)(double x) { return (long)NM(round)(x); }
NM_WEAK long NM(lroundf)(float x) { return (long)NM(round)(x); }
NM_WEAK double NM(fmod)(double x, double y) {
    if (y == 0 || nm_isnan(x) || nm_isnan(y) || nm_isinf(x)) return NM_NAN;
    if (nm_isinf(y)) return x;
    double r = x - NM(trunc)(x / y) * y;
    if (nm_abs(r) >= nm_abs(y)) r -= NM(trunc)(r / y) * y;   /* the quotient rounded across a whole */
    if ((r < 0 && x > 0) || (r > 0 && x < 0)) r += r < 0 ? nm_abs(y) : -nm_abs(y);
    return r;
}
NM_WEAK float NM(fmodf)(float x, float y) { return (float)NM(fmod)(x, y); }

/* exponent fields: union, no type punning through pointers */
typedef union { double d; unsigned long long u; } nm_bits;
NM_WEAK double NM(ldexp)(double x, int e) {
    if (x == 0 || nm_isnan(x) || nm_isinf(x)) return x;
    while (e > 1000) { x *= 8.98846567431158e307; e -= 1023; if (nm_isinf(x)) return x; }   /* 2^1023 */
    while (e < -1000) { x *= 2.2250738585072014e-308; e += 1022; if (x == 0) return x; }   /* 2^-1022 */
    nm_bits b; b.u = (unsigned long long)(e + 1023) << 52;   /* 2^e with e in -1000..1000: a normal double */
    return x * b.d;
}
NM_WEAK float NM(ldexpf)(float x, int e) { return (float)NM(ldexp)(x, e); }
NM_WEAK double NM(frexp)(double x, int *e) {
    *e = 0;
    if (x == 0 || nm_isnan(x) || nm_isinf(x)) return x;
    nm_bits b; b.d = x;
    int ex = (int)(b.u >> 52 & 0x7ff);
    if (!ex) { b.d = x * 18014398509481984.0; ex = (int)(b.u >> 52 & 0x7ff) - 54; }   /* subnormal: scale by 2^54 */
    *e = ex - 1022;
    b.u = (b.u & ~((unsigned long long)0x7ff << 52)) | ((unsigned long long)1022 << 52);
    return b.d;
}
NM_WEAK double NM(modf)(double x, double *ip) { double t = NM(trunc)(x); *ip = t; return nm_isinf(x) ? 0.0 * x : x - t; }

NM_WEAK double NM(exp)(double x) {
    if (nm_isnan(x)) return x;
    if (x > 709.782712893384) return NM_HUGE;
    if (x < -745.1332191019412) return 0;
    double kf = NM(round)(x / NM_LN2);
    int k = (int)kf;
    double r = (x - kf * NM_LN2_HI) - kf * NM_LN2_LO;   /* |r| <= ln2/2 */
    /* Taylor to r^13 / 13!: below 1e-16 relative on |r| <= 0.347 */
    double s = 1.0 + r * (1.0 + r * (1.0 / 2 + r * (1.0 / 6 + r * (1.0 / 24 + r * (1.0 / 120 + r * (1.0 / 720 + r * (1.0 / 5040 +
               r * (1.0 / 40320 + r * (1.0 / 362880 + r * (1.0 / 3628800 + r * (1.0 / 39916800 + r * (1.0 / 479001600 + r / 6227020800.0))))))))))));
    return NM(ldexp)(s, k);
}
NM_WEAK double NM(log)(double x) {
    if (nm_isnan(x) || x < 0) return NM_NAN;
    if (x == 0) return -NM_HUGE;
    if (nm_isinf(x)) return x;
    int e; double m = NM(frexp)(x, &e);   /* m in [0.5, 1) */
    if (m < 0.70710678118654752440) { m *= 2; e--; }   /* m in [sqrt(1/2), sqrt(2)) */
    double s = (m - 1) / (m + 1), s2 = s * s;          /* |s| < 0.1716 */
    /* log m = 2 atanh s = 2 (s + s^3/3 + ...), to s^23 */
    double t = s2 * (1.0 / 3 + s2 * (1.0 / 5 + s2 * (1.0 / 7 + s2 * (1.0 / 9 + s2 * (1.0 / 11 + s2 * (1.0 / 13 + s2 * (1.0 / 15 +
               s2 * (1.0 / 17 + s2 * (1.0 / 19 + s2 * (1.0 / 21 + s2 / 23.0))))))))));
    return 2 * s + 2 * s * t + e * NM_LN2_HI + e * NM_LN2_LO;
}
NM_WEAK double NM(log10)(double x) { return NM(log)(x) * 0.43429448190325182765; }
NM_WEAK double NM(log2)(double x) { return NM(log)(x) * 1.44269504088896340736; }
NM_WEAK double NM(exp2)(double x) { return NM(exp)(x * NM_LN2); }
NM_WEAK float NM(expf)(float x) { return (float)NM(exp)(x); }
NM_WEAK float NM(logf)(float x) { return (float)NM(log)(x); }
NM_WEAK float NM(log10f)(float x) { return (float)NM(log10)(x); }
NM_WEAK float NM(log2f)(float x) { return (float)NM(log2)(x); }
NM_WEAK float NM(exp2f)(float x) { return (float)NM(exp2)(x); }

/* pow, C99: exact for whole exponents up to 64 in magnitude; otherwise exp(y log |x|) with the
 * sign of an odd whole power of a negative base; a negative base to a fractional power is NaN */
NM_WEAK double NM(pow)(double x, double y) {
    if (y == 0 || x == 1) return 1.0;
    if (nm_isnan(x) || nm_isnan(y)) return NM_NAN;
    double yi = NM(trunc)(y);
    int whole = yi == y, odd = whole && nm_abs(y) < 9007199254740992.0 && NM(fmod)(yi, 2.0) != 0;
    if (nm_isinf(y)) {
        double ax = nm_abs(x);
        if (ax == 1) return 1.0;
        return (ax > 1) == (y > 0) ? NM_HUGE : 0.0;
    }
    if (x == 0) return y > 0 ? (odd ? x : 0.0) : (odd && 1.0 / x < 0 ? -NM_HUGE : NM_HUGE);
    if (nm_isinf(x)) {
        if (x > 0) return y > 0 ? NM_HUGE : 0.0;
        return y > 0 ? (odd ? -NM_HUGE : NM_HUGE) : (odd ? -0.0 : 0.0);
    }
    if (x < 0 && !whole) return NM_NAN;
    if (whole && nm_abs(y) <= 64) {
        unsigned n = (unsigned)nm_abs(y); double b = x, r = 1.0;
        while (n) { if (n & 1u) r *= b; b *= b; n >>= 1; }
        return y < 0 ? 1.0 / r : r;
    }
    double r = NM(exp)(y * NM(log)(nm_abs(x)));
    return x < 0 && odd ? -r : r;
}
NM_WEAK float NM(powf)(float x, float y) { return (float)NM(pow)(x, y); }

/* sin, cos: x = k pi/2 + r with pi/2 in two parts (exact k pi/2 for |k| < 2^20), |r| <= pi/4,
 * then the polynomial for r's quadrant (Taylor to r^15 / r^16: below 1e-16 there) */
static double nm_sinp(double r) { double r2 = r * r; return r * (1 - r2 / 6 * (1 - r2 / 20 * (1 - r2 / 42 * (1 - r2 / 72 * (1 - r2 / 110 * (1 - r2 / 156 * (1 - r2 / 210))))))); }
static double nm_cosp(double r) { double r2 = r * r; return 1 - r2 / 2 * (1 - r2 / 12 * (1 - r2 / 30 * (1 - r2 / 56 * (1 - r2 / 90 * (1 - r2 / 132 * (1 - r2 / 182 * (1 - r2 / 240))))))); }
static double nm_trig(double x, unsigned shift) {
    if (nm_isnan(x) || nm_isinf(x)) return NM_NAN;
    double kf = NM(round)(x * 0.63661977236758134308);
    double r = (x - kf * 1.57079632673412561417e+00) - kf * 6.07710050650619224932e-11;
    unsigned q = ((unsigned)(long long)kf + shift) & 3u;
    return q == 0 ? nm_sinp(r) : q == 1 ? nm_cosp(r) : q == 2 ? -nm_sinp(r) : -nm_cosp(r);
}
NM_WEAK double NM(sin)(double x) { return nm_trig(x, 0); }
NM_WEAK double NM(cos)(double x) { return nm_trig(x, 1); }
NM_WEAK double NM(tan)(double x) { double c = NM(cos)(x); return nm_abs(c) < 1e-300 ? NM_HUGE : NM(sin)(x) / c; }
NM_WEAK float NM(sinf)(float x) { return (float)NM(sin)(x); }
NM_WEAK float NM(cosf)(float x) { return (float)NM(cos)(x); }
NM_WEAK float NM(tanf)(float x) { return (float)NM(tan)(x); }
/* atan: 1/x beyond 1, then the pi/6 shift below tan(pi/12), then the series to x^19 */
NM_WEAK double NM(atan)(double x) {
    if (nm_isnan(x)) return x;
    int neg = x < 0; if (neg) x = -x;
    int inv = x > 1; if (inv) x = 1 / x;
    double off = 0;
    if (x > 0.26794919243112270647) { x = (x * 1.73205080756887729353 - 1) / (x + 1.73205080756887729353); off = NM_PI / 6; }
    double x2 = x * x;
    double r = x * (1 - x2 * (1.0 / 3 - x2 * (1.0 / 5 - x2 * (1.0 / 7 - x2 * (1.0 / 9 - x2 * (1.0 / 11 - x2 * (1.0 / 13 - x2 * (1.0 / 15 - x2 * (1.0 / 17 - x2 / 19.0))))))))) + off;
    if (inv) r = NM_PI / 2 - r;
    return neg ? -r : r;
}
NM_WEAK double NM(atan2)(double y, double x) {
    if (nm_isnan(x) || nm_isnan(y)) return NM_NAN;
    if (x == 0) return y > 0 ? NM_PI / 2 : y < 0 ? -NM_PI / 2 : 0.0;
    double a = NM(atan)(y / x);
    if (x > 0) return a;
    return y >= 0 ? a + NM_PI : a - NM_PI;
}
NM_WEAK double NM(asin)(double x) { if (x > 1 || x < -1) return NM_NAN; return NM(atan2)(x, __builtin_sqrt(1 - x * x)); }
NM_WEAK double NM(acos)(double x) { if (x > 1 || x < -1) return NM_NAN; return NM(atan2)(__builtin_sqrt(1 - x * x), x); }
NM_WEAK float NM(atanf)(float x) { return (float)NM(atan)(x); }
NM_WEAK float NM(atan2f)(float y, float x) { return (float)NM(atan2)(y, x); }
NM_WEAK float NM(asinf)(float x) { return (float)NM(asin)(x); }
NM_WEAK float NM(acosf)(float x) { return (float)NM(acos)(x); }
