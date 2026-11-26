#ifndef SHMUP_NANO_MATH_H
#define SHMUP_NANO_MATH_H
#ifdef __cplusplus
extern "C" {
#endif
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
double sin(double x);
double cos(double x);
double tan(double x);
double sqrt(double x);
double fabs(double x);
double floor(double x);
double ceil(double x);
double pow(double x, double y);
double acos(double x);
double asin(double x);
double atan2(double y, double x);
double exp(double x);
float sinf(float x);
float cosf(float x);
float tanf(float x);
float sqrtf(float x);
float fabsf(float x);
float floorf(float x);
float ceilf(float x);
float fmodf(float x, float y);
float powf(float x, float y);
float acosf(float x);
float asinf(float x);
float atan2f(float y, float x);
float expf(float x);
float logf(float x);
double trunc(double x);
double round(double x);
double fmod(double x, double y);
double ldexp(double x, int e);
double frexp(double x, int *e);
double modf(double x, double *ip);
double log(double x);
double log10(double x);
double log2(double x);
double exp2(double x);
double atan(double x);
long lround(double x);
long lroundf(float x);
float truncf(float x);
float roundf(float x);
float ldexpf(float x, int e);
float log10f(float x);
float log2f(float x);
float exp2f(float x);
float atanf(float x);
#ifdef __cplusplus
}
#endif
#endif
