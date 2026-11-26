/* nano_pvrtc.h: decode PVRTC 4bpp (as sdk/tools/pvrtc_enc.c writes it) to RGBA8888.
 * Header-only, for host builds and previews: the iPod's GPU samples PVRTC itself. Square, power
 * of two, at least 8x8; 8 bytes per 4x4 block in Morton order (block X in the odd bits). Each
 * block: word0 = 2-bit modulation per pixel, word1 = colour B (bits 16..31) | colour A (bits
 * 1..15) | mode bit 0 (0 = the 0, 3/8, 5/8, 1 blend). A and B are bilinearly upscaled from the
 * block centres, wrapping at the edges, as the GPU does. */
#ifndef NANO_PVRTC_H
#define NANO_PVRTC_H
#include <stdint.h>
#include <stdlib.h>
static uint32_t nano_pvrtc_spread_(uint32_t v) {
    v = (v | (v << 8)) & 0x00ff00ffu; v = (v | (v << 4)) & 0x0f0f0f0fu;
    v = (v | (v << 2)) & 0x33333333u; return (v | (v << 1)) & 0x55555555u;
}
static void nano_pvrtc_colour_(uint32_t v, int is_b, uint8_t out[4]) {
    if (v & (is_b ? 0x8000u : 0x4000u)) {          /* opaque: 555 (A: 554) */
        uint32_t r = is_b ? v >> 10 & 31u : v >> 9 & 31u, g = is_b ? v >> 5 & 31u : v >> 4 & 31u;
        out[0] = (uint8_t)(r << 3 | r >> 2); out[1] = (uint8_t)(g << 3 | g >> 2);
        if (is_b) { uint32_t b = v & 31u; out[2] = (uint8_t)(b << 3 | b >> 2); }
        else { uint32_t b = v & 15u; out[2] = (uint8_t)(b << 4 | b); }
        out[3] = 255;
    } else {                                         /* 3-bit alpha, 4443 (A: 4443 with 3-bit blue) */
        uint32_t a = is_b ? v >> 12 & 7u : v >> 11 & 7u, r = is_b ? v >> 8 & 15u : v >> 7 & 15u, g = is_b ? v >> 4 & 15u : v >> 3 & 15u;
        out[0] = (uint8_t)(r << 4 | r); out[1] = (uint8_t)(g << 4 | g);
        if (is_b) { uint32_t b = v & 15u; out[2] = (uint8_t)(b << 4 | b); }
        else { uint32_t b = v & 7u; out[2] = (uint8_t)(b << 5 | b << 2 | b >> 1); }
        out[3] = (uint8_t)(a << 5 | a << 2 | a >> 1);
    }
}
/* src: (size / 4)^2 * 8 bytes; rgba: size * size * 4 bytes. Returns 0, or -1 for a bad size. */
static int nano_pvrtc_decode(const uint8_t *src, unsigned size, uint8_t *rgba) {
    if (size < 8 || (size & (size - 1))) return -1;
    unsigned bw = size / 4, n = bw * bw;
    uint8_t *ca = (uint8_t *)malloc(n * 4), *cb = (uint8_t *)malloc(n * 4);
    if (!ca || !cb) { free(ca); free(cb); return -1; }
    for (unsigned by = 0; by < bw; ++by) for (unsigned bx = 0; bx < bw; ++bx) {
        const uint8_t *p = src + ((nano_pvrtc_spread_(bx) << 1) | nano_pvrtc_spread_(by)) * 8u;
        uint32_t w1 = p[4] | p[5] << 8 | p[6] << 16 | (uint32_t)p[7] << 24;
        nano_pvrtc_colour_(w1 >> 1 & 0x7fffu, 0, ca + (by * bw + bx) * 4);
        nano_pvrtc_colour_(w1 >> 16, 1, cb + (by * bw + bx) * 4);
    }
    static const int wt[4] = {0, 3, 5, 8};
    for (unsigned y = 0; y < size; ++y) for (unsigned x = 0; x < size; ++x) {
        int gx = (int)x - 2, gy = (int)y - 2;
        int bx0 = gx >= 0 ? gx / 4 : -((-gx + 3) / 4), by0 = gy >= 0 ? gy / 4 : -((-gy + 3) / 4);   /* floor(g / 4) */
        int fx = (int)x - (bx0 * 4 + 2), fy = (int)y - (by0 * 4 + 2);
        unsigned x0 = (unsigned)((bx0 % (int)bw) + (int)bw) % bw, x1 = (x0 + 1) % bw;
        unsigned y0 = (unsigned)((by0 % (int)bw) + (int)bw) % bw, y1 = (y0 + 1) % bw;
        int w00 = (4 - fx) * (4 - fy), w10 = fx * (4 - fy), w01 = (4 - fx) * fy, w11 = fx * fy;
        unsigned bxx = x >> 2, byy = y >> 2;
        const uint8_t *p = src + ((nano_pvrtc_spread_(bxx) << 1) | nano_pvrtc_spread_(byy)) * 8u;
        uint32_t w0 = p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
        int m = wt[w0 >> (((y & 3) * 4 + (x & 3)) * 2) & 3];
        for (int k = 0; k < 4; ++k) {
            int a = (ca[(y0 * bw + x0) * 4 + k] * w00 + ca[(y0 * bw + x1) * 4 + k] * w10 + ca[(y1 * bw + x0) * 4 + k] * w01 + ca[(y1 * bw + x1) * 4 + k] * w11 + 8) >> 4;
            int b = (cb[(y0 * bw + x0) * 4 + k] * w00 + cb[(y0 * bw + x1) * 4 + k] * w10 + cb[(y1 * bw + x0) * 4 + k] * w01 + cb[(y1 * bw + x1) * 4 + k] * w11 + 8) >> 4;
            rgba[(y * size + x) * 4 + k] = (uint8_t)((a * (8 - m) + b * m + 4) >> 3);
        }
    }
    free(ca); free(cb);
    return 0;
}
#endif
