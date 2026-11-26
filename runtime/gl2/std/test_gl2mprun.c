/* Host test: a multi-pass draw whose primitives overlap. Clash of Clans draws a greyed troop
 * button (card and portrait, two quads) in one glDrawElements with its greyscale shader, which runs
 * as two passes (darken by alpha, add the weighted luminance copy). Each pass over the whole draw
 * added the card's luminance on top of the portrait (greyed portraits nearly white on the iPod and
 * in NanoEmu); mp_draw now runs all passes per run of primitives that cannot overlap.
 * Game layout: interleaved VBO (float2 position, two ubyte4 colours, ushort2 UV; stride 20),
 * ushort element buffer, bound attribute locations, a position matrix, premultiplied blending. */
#include "gl2prefix.h"
#include "../gl2api.h"
#include "gl2prefix_undef.h"
#include "GLES2/gl2.h"
#include "gl2std.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static gl2_ctx ctx; static gl2_prog_obj progs[GL2_MAX_PROGRAMS]; static uint32_t seg[4096];
static uint32_t target[64 * 64]; static float depth[64 * 64]; static uint8_t arena[GL2_TEXTURE_ARENA_BYTES];
static int fails;
static const char *vs_game =
    "precision highp float; attribute vec4 a_position; attribute highp vec2 a_texCoord; attribute lowp vec4 a_color; attribute lowp vec4 a_color_2;"
    "uniform mat4 myPMVMatrix; varying highp vec2 v_texCoord; varying lowp vec4 v_color; varying lowp vec4 v_color_2;"
    "void main(void){ gl_Position = myPMVMatrix * a_position; v_texCoord = a_texCoord; v_color = vec4(a_color.rgb, 1.0) * a_color.a; v_color_2 = a_color_2; }";
/* the same, but the position is not an affine function of a_position (mp_draw cannot use boxes) */
static const char *vs_curved =
    "precision highp float; attribute vec4 a_position; attribute highp vec2 a_texCoord; attribute lowp vec4 a_color; attribute lowp vec4 a_color_2;"
    "uniform mat4 myPMVMatrix; varying highp vec2 v_texCoord; varying lowp vec4 v_color; varying lowp vec4 v_color_2;"
    "void main(void){ vec4 p = myPMVMatrix * a_position; gl_Position = vec4(p.xy, p.z * p.z, 1.0); v_texCoord = a_texCoord; v_color = vec4(a_color.rgb, 1.0) * a_color.a; v_color_2 = a_color_2; }";
static const char *fs_grey =
    "precision lowp float; varying highp vec2 v_texCoord; varying lowp vec4 v_color; varying lowp vec4 v_color_2; uniform lowp sampler2D s_texture;"
    "void main(void){ vec4 tx = texture2D(s_texture, v_texCoord); float c = (tx.x * 0.30 + tx.y * 0.59 + tx.z * 0.11); tx = vec4(c,c,c,tx.w); gl_FragColor = tx * v_color + v_color_2 * tx.a; }";
static GLuint prog(const char *vs) {
    GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(v, 1, &vs, 0); glCompileShader(v); glShaderSource(f, 1, &fs_grey, 0); glCompileShader(f);
    GLuint p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f);
    glBindAttribLocation(p, 0, "a_position"); glBindAttribLocation(p, 1, "a_color"); glBindAttribLocation(p, 2, "a_color_2"); glBindAttribLocation(p, 3, "a_texCoord");
    glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok || gl2std_program_passes(p) != 2) { printf("FAIL link: ok %d, %d passes (want 2)\n", ok, gl2std_program_passes(p)); fails++; }
    return p;
}
static uint8_t tex[16 * 16 * 4];
/* quads in target pixels: x0 y0 x1 y1 (bottom-left origin), each with the whole texture */
typedef struct { float x0, y0, x1, y1; } quad;
static GLuint vbo, ibo;
static unsigned draw(GLuint p, const quad *q, unsigned nq, int blend) {
    static uint8_t vb[16][4][20]; static GLushort ib[16 * 6];
    for (unsigned i = 0; i < nq; i++) for (unsigned v = 0; v < 4; v++) {
        float pos[2] = {(v & 1 ? q[i].x1 : q[i].x0) / 32.f - 1, (v & 2 ? q[i].y1 : q[i].y0) / 32.f - 1};
        uint16_t uv[2] = {(uint16_t)(v & 1 ? 65535 : 0), (uint16_t)(v & 2 ? 65535 : 0)};
        uint8_t *e = vb[i][v]; memcpy(e, pos, 8); memset(e + 8, 255, 4); memset(e + 12, 0, 4); memcpy(e + 16, uv, 4);
        static const GLushort q6[6] = {0, 1, 2, 2, 1, 3}; for (unsigned k = 0; k < 6; k++) ib[i * 6 + k] = (GLushort)(i * 4 + q6[k]);
    }
    glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(nq * 80), vb, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(nq * 12), ib, GL_DYNAMIC_DRAW);
    glUseProgram(p); glUniform1i(glGetUniformLocation(p, "s_texture"), 0);
    static const GLfloat I[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; glUniformMatrix4fv(glGetUniformLocation(p, "myPMVMatrix"), 1, GL_FALSE, I);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 20, (const void *)0); glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, 20, (const void *)8); glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, 20, (const void *)12); glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 2, GL_UNSIGNED_SHORT, GL_TRUE, 20, (const void *)16); glEnableVertexAttribArray(3);
    glClearColor(0.2f, 0.4f, 0.6f, 1); glClear(GL_COLOR_BUFFER_BIT);
    if (blend) { glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); } else glDisable(GL_BLEND);
    unsigned before = ctx.soft_draws;
    glDrawElements(GL_TRIANGLES, (GLsizei)(nq * 6), GL_UNSIGNED_SHORT, 0);
    unsigned line = ctx.err_site; GLenum e = glGetError(); if (e) { printf("FAIL draw error %x (gl2api.c line %u)\n", e, line); fails++; }
    glDisable(GL_BLEND);
    return ctx.soft_draws - before;   /* GPU-pass submissions on this software target */
}
static float cl(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
/* the GL result at pixel centre (x, y): every quad over it in order, nearest sampling */
static void model(const quad *q, unsigned nq, int blend, int x, int y, float o[3]) {
    float d[3] = {0.2f, 0.4f, 0.6f};
    for (unsigned i = 0; i < nq; i++) {
        float px = x + .5f, py = y + .5f;
        if (px < q[i].x0 || px >= q[i].x1 || py < q[i].y0 || py >= q[i].y1) continue;
        int tx = (int)((px - q[i].x0) / (q[i].x1 - q[i].x0) * 16), ty = (int)((py - q[i].y0) / (q[i].y1 - q[i].y0) * 16);
        const uint8_t *t = tex + 4 * (ty * 16 + tx);
        float c = (t[0] * 0.30f + t[1] * 0.59f + t[2] * 0.11f) / 255.f, a = t[3] / 255.f;
        for (int k = 0; k < 3; k++) d[k] = blend ? cl(c + d[k] * (1 - a)) : cl(c);
    }
    for (int k = 0; k < 3; k++) o[k] = d[k];
}
static void check(const char *what, const quad *q, unsigned nq, int blend, int tol) {
    static uint8_t px[64 * 64 * 4]; glReadPixels(0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE, px);
    int worst = 0, wx = 0, wy = 0;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        float o[3]; model(q, nq, blend, x, y, o);
        for (int k = 0; k < 3; k++) { int dd = abs((int)px[4 * (y * 64 + x) + k] - (int)lrintf(o[k] * 255)); if (dd > worst) { worst = dd; wx = x; wy = y; } }
    }
    printf("%s %-44s worst error %d/255", worst <= tol ? "ok  " : "FAIL", what, worst);
    if (worst > tol) { printf(" at %d,%d", wx, wy); fails++; }
    printf("\n");
}
static void expect(const char *what, unsigned got, unsigned want) {
    printf("%s %-44s %u pass draws (want %u)\n", got == want ? "ok  " : "FAIL", what, got, want);
    if (got != want) fails++;
}
int main(void) {
    gl2_init(&ctx, progs, seg, 4096, 0, 0);
    gl2_texture_arena(&ctx, arena, 0x01000000, sizeof arena, 0, 0);
    ctx.soft_target = target; ctx.soft_depth = depth; ctx.soft_width = ctx.soft_height = ctx.soft_stride = 64;
    gl2std_set_context(&ctx);
    gl2std_fragment_passes(2);   /* mode 2: the multi-pass plan on this software target too */
    glViewport(0, 0, 64, 64);
    /* premultiplied colours (<= alpha); an opaque middle, a translucent ring */
    for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
        uint8_t *p = tex + 4 * (y * 16 + x); int inside = x >= 3 && x < 13 && y >= 3 && y < 13;
        uint8_t a = inside ? 255 : (uint8_t)(60 + 10 * x);
        p[0] = (uint8_t)(a * (40 + 13 * x) / 255); p[1] = (uint8_t)(a * (230 - 12 * y) / 255); p[2] = (uint8_t)(a * (90 + 9 * (x ^ y)) / 255); p[3] = a;
    }
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, tex);
    GLuint bufs[2]; glGenBuffers(2, bufs); vbo = bufs[0]; ibo = bufs[1];
    GLuint pg = prog(vs_game), pc = prog(vs_curved);
    {
        const gl2_prog_obj *P = &ctx.pr[pg], *C = &ctx.pr[pc];
        int ok = P->mp_pos != 0xffu && C->mp_pos == 0xffu;
        printf("%s position analysis: game shader affine in slot %u, curved shader %s\n", ok ? "ok  " : "FAIL", P->mp_pos, C->mp_pos == 0xffu ? "not affine" : "affine (wrong)");
        if (!ok) fails++;
    }
    /* the greyed troop button: card, portrait over its middle, in one draw */
    static const quad button[2] = {{0, 0, 64, 64}, {16, 16, 48, 48}};
    expect("card + portrait: two runs", draw(pg, button, 2, 1), 4);
    check("card + portrait, premultiplied blend", button, 2, 1, 3);
    draw(pg, button, 2, 0); check("card + portrait, no blending", button, 2, 0, 3);
    draw(pc, button, 2, 1); check("card + portrait, non-affine position", button, 2, 1, 3);
    /* the same quads drawn twice in reverse order, then three overlapping in a chain */
    static const quad chain[4] = {{16, 16, 48, 48}, {0, 0, 64, 64}, {8, 4, 40, 36}, {24, 28, 56, 60}};
    draw(pg, chain, 4, 1); check("four quads, each over the one before", chain, 4, 1, 3);
    /* apart (a row of icons): one run, two pass draws for the whole draw */
    static const quad row[4] = {{0, 0, 15, 30}, {16, 0, 31, 30}, {32, 0, 47, 30}, {48, 0, 63, 30}};
    expect("four separate icons: one run", draw(pg, row, 4, 1), 2);
    check("four separate icons", row, 4, 1, 3);
    /* touching edges count as overlapping (pixel centres on a shared edge must not be drawn twice) */
    static const quad tiles[2] = {{0, 0, 32, 64}, {32, 0, 64, 64}};
    expect("two touching tiles: two runs", draw(pg, tiles, 2, 1), 4);
    check("two touching tiles", tiles, 2, 1, 3);
    printf(fails ? "FAIL multi-pass runs (%d)\n" : "PASS multi-pass runs\n", fails);
    return fails != 0;
}
