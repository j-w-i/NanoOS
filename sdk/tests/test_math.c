/* Host test: the SDK libm (src/nano_math.inc) against the system's. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define NM(name) t_##name
#include "../src/nano_math.inc"
static int fails;
static double rel(double a, double b) { if (isnan(a) && isnan(b)) return 0; if (a == b) return 0; double d = fabs(a - b), m = fabs(b) > 1e-300 ? fabs(b) : 1; return d / m; }
#define CHK1(f, x, tol) do { double a = t_##f(x), b = f(x); if (rel(a, b) > (tol)) { if (fails++ < 30) printf("FAIL %s(%.17g) = %.17g, want %.17g\n", #f, (double)(x), a, b); } } while (0)
#define CHK2(f, x, y, tol) do { double a = t_##f(x, y), b = f(x, y); if (rel(a, b) > (tol)) { if (fails++ < 30) printf("FAIL %s(%.17g, %.17g) = %.17g, want %.17g\n", #f, (double)(x), (double)(y), a, b); } } while (0)
int main(void) {
    srand(7);
    for (int i = 0; i < 200000; i++) {
        double u = (double)rand() / RAND_MAX, v = (double)rand() / RAND_MAX;
        double x = (u - 0.5) * 2e3, small = (u - 0.5) * 20, pos = u * 1e6 + 1e-9, big = (u - 0.5) * 1e18;
        CHK1(floor, x, 0); CHK1(ceil, x, 0); CHK1(trunc, x, 0); CHK1(round, x, 0); CHK1(floor, big, 0); CHK1(ceil, big, 0);
        CHK1(exp, small * 30, 1e-14); CHK1(log, pos, 1e-14); CHK1(log, u + 1e-300, 1e-14); CHK1(log10, pos, 1e-14); CHK1(exp2, small, 1e-14);
        CHK2(pow, pos, small, 1e-12); CHK2(pow, u * 3, (v - 0.5) * 8, 1e-12); CHK2(pow, small, floor(v * 9), 1e-14); CHK2(pow, -u * 3, floor((v - 0.5) * 20), 1e-14);
        CHK2(fmod, x, small + 0.25, 1e-9); CHK2(fmod, -x, 3.5, 1e-9);
        if (fabs(t_sin(x) - sin(x)) > 1e-13 || fabs(t_cos(x) - cos(x)) > 1e-13) { if (fails++ < 30) printf("FAIL sin/cos(%.17g)\n", x); } CHK1(sin, small * 0.01, 1e-13); CHK1(atan, small, 1e-12); CHK1(atan, x, 1e-12);
        CHK2(atan2, (u - 0.5), (v - 0.5), 1e-12); CHK1(asin, u * 2 - 1, 1e-11); CHK1(acos, u * 2 - 1, 1e-11);
        int e1, e2; double m1 = t_frexp(pos, &e1), m2 = frexp(pos, &e2); if (m1 != m2 || e1 != e2) { if (fails++ < 30) printf("FAIL frexp(%g)\n", pos); }
        CHK2(ldexp, small, (int)((v - 0.5) * 200), 0);
    }
    /* C99 special cases */
    double sp[][3] = {{0, 2, 0}, {-0.0, 3, -0.0}, {0, -1, INFINITY}, {-2, 0.5, NAN}, {-2, 3, -8}, {-2, -2, 0.25}, {2, 1100, INFINITY}, {2, 1000, 1.0715086071862673e301}, {2, -1100, 0}, {1, NAN, 1}, {NAN, 0, 1}, {0.5, INFINITY, 0}, {-1, INFINITY, 1}, {INFINITY, -1, 0}, {-INFINITY, 3, -INFINITY}};
    for (unsigned i = 0; i < sizeof sp / sizeof sp[0]; i++) { double a = t_pow(sp[i][0], sp[i][1]); if (!(a == sp[i][2] || (isnan(a) && isnan(sp[i][2])) || (isfinite(a) && rel(a, sp[i][2]) < 1e-13)) || signbit(a) != signbit(sp[i][2])) { fails++; printf("FAIL pow(%g, %g) = %g, want %g\n", sp[i][0], sp[i][1], a, sp[i][2]); } }
    if (!isnan(t_log(-1)) || t_log(0) != -INFINITY || t_exp(1000) != INFINITY || t_exp(-1000) != 0 || t_floor(NAN) == t_floor(NAN) || t_floor(INFINITY) != INFINITY) { fails++; printf("FAIL edge cases\n"); }
    printf(fails ? "FAILURES %d\n" : "PASS SDK libm against the system libm\n", fails);
    return fails != 0;
}
