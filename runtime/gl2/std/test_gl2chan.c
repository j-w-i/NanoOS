/* Host test: multi-pass channel factors (derived channel textures) and "over" passes with
 * per-term alpha. Draws Clash of Clans' text shader (tx.r * c1 + tx.g * c2) and its greyscale
 * shader through the multi-pass path with premultiplied blending, compares with a float model. */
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
static const char *vs =
    "attribute vec4 a_pos; attribute vec2 a_uv; attribute vec4 a_c1; attribute vec4 a_c2;"
    "varying vec2 v_texCoord; varying vec4 v_color; varying vec4 v_color_2;"
    "void main(){ v_texCoord = a_uv; v_color = a_c1; v_color_2 = a_c2; gl_Position = a_pos; }";
static const char *fs_text =
    "precision lowp float; varying mediump vec2 v_texCoord; varying lowp vec4 v_color; varying lowp vec4 v_color_2;"
    "uniform lowp sampler2D s_texture;"
    "void main(void){ vec4 tx = texture2D(s_texture, v_texCoord); gl_FragColor = tx.r * v_color + tx.g * v_color_2; }";
static const char *fs_grey =
    "precision lowp float; varying highp vec2 v_texCoord; varying lowp vec4 v_color; varying lowp vec4 v_color_2;"
    "uniform lowp sampler2D s_texture;"
    "void main(void){ vec4 tx = texture2D(s_texture, v_texCoord); float c = (tx.x * 0.30 + tx.y * 0.59 + tx.z * 0.11);"
    " tx = vec4(c,c,c,tx.w); gl_FragColor = tx * v_color + v_color_2 * tx.a; }";
static GLuint loc_uv = 1, loc_c1 = 2, loc_c2 = 3;   /* attribute locations (high ones: 7, 5, 6) */
static GLuint prog(const char *fs) {
    GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(v, 1, &vs, 0); glCompileShader(v); glShaderSource(f, 1, &fs, 0); glCompileShader(f);
    GLuint p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f);
    glBindAttribLocation(p, 0, "a_pos"); glBindAttribLocation(p, loc_uv, "a_uv"); glBindAttribLocation(p, loc_c1, "a_c1"); glBindAttribLocation(p, loc_c2, "a_c2");
    if (glGetError()) { printf("FAIL glBindAttribLocation\n"); fails++; }
    glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { printf("FAIL link\n"); fails++; }
    printf("program: %d GPU passes\n", gl2std_program_passes(p));
    return p;
}
static uint8_t tex[16 * 16 * 4];
static void draw(GLuint p, const float c1[4], const float c2[4]) {
    static const float pos[] = {-1, -1, 0, 1, 1, -1, 0, 1, -1, 1, 0, 1, 1, 1, 0, 1};
    static const float uv[] = {0, 0, 1, 0, 0, 1, 1, 1};
    float col1[16], col2[16];
    for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) { col1[i * 4 + k] = c1[k]; col2[i * 4 + k] = c2[k]; }
    glUseProgram(p); glUniform1i(glGetUniformLocation(p, "s_texture"), 0);
    glVertexAttribPointer(0, 4, GL_FLOAT, 0, 0, pos); glEnableVertexAttribArray(0);
    for (GLuint l = 1; l < 8; l++) glDisableVertexAttribArray(l);
    glVertexAttribPointer(loc_uv, 2, GL_FLOAT, 0, 0, uv); glEnableVertexAttribArray(loc_uv);
    glVertexAttribPointer(loc_c1, 4, GL_FLOAT, 0, 0, col1); glEnableVertexAttribArray(loc_c1);
    glVertexAttribPointer(loc_c2, 4, GL_FLOAT, 0, 0, col2); glEnableVertexAttribArray(loc_c2);
    glClearColor(0.2f, 0.4f, 0.6f, 1); glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    unsigned line = ctx.err_site; GLenum e = glGetError(); if (e) { printf("FAIL draw error %x (gl2api.c line %u)\n", e, line); fails++; }
}
/* compare the centre of each 4x4 texel block (nearest sampling, 16x16 texture over 64x64) */
static void check(const char *what, void (*model)(const uint8_t *t, const float bg[4], float out[4]), int tol) {
    static uint8_t px[64 * 64 * 4]; glReadPixels(0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE, px);
    const float bg[4] = {0.2f, 0.4f, 0.6f, 1}; int worst = 0;
    for (int ty = 0; ty < 16; ty++) for (int tx = 0; tx < 16; tx++) {
        const uint8_t *p = px + 4 * ((ty * 4 + 2) * 64 + tx * 4 + 2);
        float out[4]; model(tex + 4 * (ty * 16 + tx), bg, out);
        for (int k = 0; k < 3; k++) { int d = abs((int)p[k] - (int)lrintf(out[k] * 255)); if (d > worst) worst = d; }
        if (getenv("CHAN_DUMP") && ty == 8 && (tx == 1 || tx == 8 || tx == 13)) printf("  texel %d,%d (%u %u %u %u): got %u %u %u want %.0f %.0f %.0f\n", tx, ty,
            tex[4*(ty*16+tx)], tex[4*(ty*16+tx)+1], tex[4*(ty*16+tx)+2], tex[4*(ty*16+tx)+3], p[0], p[1], p[2], out[0]*255, out[1]*255, out[2]*255);
    }
    printf("%s %-28s worst error %d/255\n", worst <= tol ? "ok  " : "FAIL", what, worst);
    if (worst > tol) fails++;
}
static const float C1[4] = {1.0f, 0.9f, 0.2f, 1.0f}, C2[4] = {0.0f, 0.0f, 0.1f, 1.0f};
/* greyscale: colour 2 is an additive colour-transform offset (alpha 0, as SWF colour transforms
 * usually are); vertex colours clamp to [0, 1] before they multiply, so alpha sums above 1 are out */
static const float G2[4] = {0.10f, 0.05f, 0.0f, 0.0f};
/* dark text: black fill without an outline (speech bubbles), black fill with a black outline */
static const float K1[4] = {0, 0, 0, 1}, K2[4] = {0, 0, 0, 0}, K3[4] = {0, 0, 0, 1};
static const float *t1 = C1, *t2 = C2;
static float cl(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static void text_model(const uint8_t *t, const float bg[4], float o[4]) {
    float r = t[0] / 255.f, g = t[1] / 255.f, src[4];
    for (int k = 0; k < 4; k++) src[k] = r * t1[k] + g * t2[k];
    for (int k = 0; k < 4; k++) o[k] = cl(src[k] + bg[k] * (1 - cl(src[3])));
}
static void grey_model(const uint8_t *t, const float bg[4], float o[4]) {
    float c = (t[0] * 0.30f + t[1] * 0.59f + t[2] * 0.11f) / 255.f, a = t[3] / 255.f, src[4];
    for (int k = 0; k < 3; k++) src[k] = c * C1[k] + G2[k] * a;
    src[3] = a * C1[3] + G2[3] * a;
    for (int k = 0; k < 4; k++) o[k] = cl(src[k] + bg[k] * (1 - cl(src[3])));
}
int main(void) {
    gl2_init(&ctx, progs, seg, 4096, 0, 0);
    gl2_texture_arena(&ctx, arena, 0x01000000, sizeof arena, 0, 0);
    ctx.soft_target = target; ctx.soft_depth = depth; ctx.soft_width = ctx.soft_height = ctx.soft_stride = 64;
    gl2std_set_context(&ctx);
    gl2std_fragment_passes(2);   /* mode 2: the multi-pass plan also on this software target */
    glViewport(0, 0, 64, 64);
    /* font-like texture: fill (r) and outline (g) masks that do not overlap; b, a vary */
    for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
        uint8_t *p = tex + 4 * (y * 16 + x);
        int fill = (x >= 4 && x < 12 && y >= 4 && y < 12), ring = !fill && (x >= 2 && x < 14 && y >= 2 && y < 14);
        p[0] = fill ? (uint8_t)(128 + 8 * y) : 0; p[1] = ring ? (uint8_t)(255 - 6 * x) : 0; p[2] = (uint8_t)(16 * x); p[3] = (uint8_t)(255 - 10 * y);
    }
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, tex);
    GLuint pt = prog(fs_text), pg = prog(fs_grey);
    draw(pt, C1, C2); check("text r*c1 + g*c2 (over)", text_model, 2);
    draw(pg, C1, G2); check("greyscale*c1 + c2*a", grey_model, 3);
    {   /* the greyscale weights live in one derived copy, not one copy per channel */
        unsigned copies = 0; for (unsigned i = 0; i < GL2_DERIVED_SLOTS; i++) if (ctx.derived[i].src == t && (ctx.derived[i].ch & 255u) != 0u && (ctx.derived[i].ch & 255u) != 1u) copies++;
        unsigned luma = 0; for (unsigned i = 0; i < GL2_DERIVED_SLOTS; i++) if (ctx.derived[i].src == t && (ctx.derived[i].ch & 255u) == 3u) luma++;
        printf("%s greyscale: %u weighted copy, %u copies besides the text shader's r and g\n", luma == 1 && copies == 1 ? "ok  " : "FAIL", luma, copies);
        if (luma != 1 || copies != 1) fails++;
    }
    /* re-upload: the derived copy must follow */
    for (int i = 0; i < 16 * 16; i++) { uint8_t r = tex[4 * i]; tex[4 * i] = tex[4 * i + 1]; tex[4 * i + 1] = r; }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, tex);
    draw(pt, C1, C2); check("text after re-upload", text_model, 2);
    t1 = K1; t2 = K2; draw(pt, K1, K2); check("black text, no outline", text_model, 2);
    t2 = K3; draw(pt, K1, K3); check("black text, black outline", text_model, 2);
    /* GLES 2.0 has at least 8 attribute locations; programs bound above slot count still map
     * onto the 5 vertex slots */
    GLint maxattr = 0; glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &maxattr);
    if (maxattr < 8) { printf("FAIL GL_MAX_VERTEX_ATTRIBS %d\n", maxattr); fails++; }
    loc_uv = 7; loc_c1 = 5; loc_c2 = 6;
    GLuint ph = prog(fs_text);
    t1 = C1; t2 = C2; draw(ph, C1, C2); check("text, locations 7/5/6", text_model, 2);
    t1 = K1; t2 = K2; draw(ph, K1, K2); check("black text, locations 7/5/6", text_model, 2);
    /* more font atlases than the channel-copy cache holds (GL2_DERIVED_SLOTS), each drawn twice:
     * least recently used copies are replaced and every draw stays right */
    {
        enum { NT = GL2_DERIVED_SLOTS / 2 + 3 };   /* two copies (r, g) per atlas */
        GLuint ts[NT]; static uint8_t keep[16 * 16 * 4]; memcpy(keep, tex, sizeof tex);
        glGenTextures(NT, ts);
        int worst_fail = 0;
        for (int round = 0; round < 2; round++) for (int i = 0; i < NT; i++) {
            /* a different atlas each time, fill and outline masks still apart */
            for (int k = 0; k < 16 * 16; k++) { tex[4 * k] = (uint8_t)(keep[4 * k] ? keep[4 * k] - 9 * i : 0); tex[4 * k + 1] = (uint8_t)(keep[4 * k + 1] ? keep[4 * k + 1] - 7 * i : 0); }
            glBindTexture(GL_TEXTURE_2D, ts[i]);
            if (!round) {
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, tex);
            }
            int before = fails;
            t1 = C1; t2 = C2; draw(ph, C1, C2); check(round ? "text, atlas again" : "text, another atlas", text_model, 2);   /* ph: locations 7/5/6 are current */
            if (fails != before) worst_fail = 1;
        }
        memcpy(tex, keep, sizeof tex);
        printf("%s %d atlases through %u channel-copy slots\n", worst_fail ? "FAIL" : "ok  ", (int)NT, (unsigned)GL2_DERIVED_SLOTS);
        uint32_t held = 0;
        for (unsigned i = 0; i < GL2_DERIVED_SLOTS; i++) if (ctx.derived[i].src) for (unsigned k = 0; k < GL2_MAX_TEXTURES; k++)
            if (ctx.textures[k].reserved && ctx.textures[k].name == ctx.derived[i].name) held += ctx.textures[k].arena_bytes;
        printf("%s channel copies hold %u bytes (budget %u)\n", held <= GL2_DERIVED_BUDGET ? "ok  " : "FAIL", held, (unsigned)GL2_DERIVED_BUDGET);
        if (held > GL2_DERIVED_BUDGET) fails++;
    }
    {   /* RGBA4444 textures take the 16-bit copy path: same results on the 4-bit values */
        static uint8_t keep[16 * 16 * 4]; static uint16_t t16[16 * 16]; memcpy(keep, tex, sizeof tex);
        for (int i = 0; i < 16 * 16; i++) {
            uint8_t *p = tex + 4 * i;
            for (int k = 0; k < 4; k++) p[k] = (uint8_t)(((p[k] * 15 + 127) / 255) * 17);   /* the model sees 4-bit values */
            t16[i] = (uint16_t)((p[0] / 17) << 12 | (p[1] / 17) << 8 | (p[2] / 17) << 4 | (p[3] / 17));
        }
        GLuint q; glGenTextures(1, &q); glBindTexture(GL_TEXTURE_2D, q);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 16, 16, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, t16);
        t1 = C1; t2 = C2; draw(ph, C1, C2); check("text, RGBA4444 atlas", text_model, 3);
        GLuint pg2 = prog(fs_grey);   /* linked at the current locations (7/5/6) */
        draw(pg2, C1, G2); check("greyscale, RGBA4444 atlas", grey_model, 10);   /* the weighted copy is 4-bit: half a step is 8.5/255 */
        memcpy(tex, keep, sizeof tex);
    }
    {   /* alpha from a channel, colour from a uniform (Clash of Clans' placement indicator), blended
         * SRC_ALPHA / ONE_MINUS_SRC_ALPHA over a cleared target: the alpha must survive */
        static const char *fs_ind = "precision mediump float; varying vec2 v_texCoord; uniform sampler2D s_texture; uniform vec4 constColor;"
            "void main (void) { vec4 c11 = texture2D(s_texture, v_texCoord); gl_FragColor = vec4(1.0, 1.0, 1.0, 0.625 * c11.r) * constColor; }";
        GLuint pi = prog(fs_ind);
        static uint8_t keep[16 * 16 * 4]; memcpy(keep, tex, sizeof tex);
        for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) { uint8_t *q = tex + 4 * (y * 16 + x); q[0] = (uint8_t)(x * 17); q[1] = q[2] = 0; q[3] = q[0]; }
        GLuint ti; glGenTextures(1, &ti); glBindTexture(GL_TEXTURE_2D, ti);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, tex);
        glUseProgram(pi); glUniform1i(glGetUniformLocation(pi, "s_texture"), 0); glUniform4f(glGetUniformLocation(pi, "constColor"), 1.0f, 0.3f, 0.2f, 0.9f);
        static const float pos[] = {-1, -1, 0, 1, 1, -1, 0, 1, -1, 1, 0, 1, 1, 1, 0, 1}, uv[] = {0, 0, 1, 0, 0, 1, 1, 1};
        for (GLuint l = 1; l < 8; l++) glDisableVertexAttribArray(l);
        glVertexAttribPointer(0, 4, GL_FLOAT, 0, 0, pos); glEnableVertexAttribArray(0);
        glVertexAttribPointer(loc_uv, 2, GL_FLOAT, 0, 0, uv); glEnableVertexAttribArray(loc_uv);
        glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        static uint8_t px[64 * 64 * 4]; glReadPixels(0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE, px);
        int worst = 0;
        for (int x = 0; x < 16; x++) {
            const uint8_t *q = px + 4 * (32 * 64 + x * 4 + 2); float a = 0.625f * x * 17 / 255.f * 0.9f;
            const float want[4] = {a * 255, 0.3f * a * 255, 0.2f * a * 255, a * a * 255};
            for (int k = 0; k < 4; k++) { int d = abs((int)q[k] - (int)lrintf(want[k])); if (d > worst) worst = d; }
        }
        printf("%s %-28s worst error %d/255\n", worst <= 2 ? "ok  " : "FAIL", "alpha from r, uniform colour", worst);
        if (worst > 2) fails++;
        memcpy(tex, keep, sizeof tex); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    }
    printf(fails ? "FAILURES %d\n" : "PASS multi-pass channel factors\n", fails);
    return fails != 0;
}
