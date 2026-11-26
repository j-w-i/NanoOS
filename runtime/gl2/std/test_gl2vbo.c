/* Host test: Clash of Clans' sprite and plain-modulate programs over its interleaved vertex
 * buffer (stride 20: float2 position, ubyte4 colour, ubyte4 second colour, normalised ushort2
 * texture coordinates). The modulate program declares a_color_2 and never reads it. Both
 * programs draw black, half-transparent and coloured text over a background; the result is
 * compared with a float model. */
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
static const char *vs_sprite =
    "precision highp float; attribute vec4 a_position; attribute highp vec2 a_texCoord; attribute lowp vec4 a_color;"
    " attribute lowp vec4 a_color_2; uniform mat4 myPMVMatrix; varying highp vec2 v_texCoord; varying lowp vec4 v_color;"
    " varying lowp vec4 v_color_2; void main(void) { gl_Position = myPMVMatrix * a_position; v_texCoord = a_texCoord;"
    " v_color = vec4(a_color.rgb, 1.0) * a_color.a; v_color_2 = a_color_2; }";
static const char *fs_sprite =
    "precision lowp float; varying highp vec2 v_texCoord; varying lowp vec4 v_color; varying lowp vec4 v_color_2;"
    " uniform lowp sampler2D s_texture; void main (void) { vec4 tx = texture2D(s_texture, v_texCoord);"
    " gl_FragColor = tx * v_color + v_color_2 * tx.a; }";
static const char *vs_mod =
    "precision highp float; attribute vec4 a_position; attribute highp vec2 a_texCoord; attribute lowp vec4 a_color;"
    " attribute lowp vec4 a_color_2; uniform mat4 myPMVMatrix; varying highp vec2 v_texCoord; varying lowp vec4 v_color;"
    " void main(void) { gl_Position = myPMVMatrix * a_position; v_texCoord = a_texCoord;"
    " v_color = vec4(a_color.rgb, 1.0) * a_color.a; }";
static const char *fs_mod =
    "precision lowp float; varying highp vec2 v_texCoord; varying lowp vec4 v_color; uniform lowp sampler2D s_texture;"
    " void main (void) { gl_FragColor = texture2D(s_texture, v_texCoord) * v_color; }";
static GLuint prog(const char *vs, const char *fs) {
    GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(v, 1, &vs, 0); glCompileShader(v); glShaderSource(f, 1, &fs, 0); glCompileShader(f);
    GLuint p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f);
    glBindAttribLocation(p, 0, "a_position"); glBindAttribLocation(p, 1, "a_color");
    glBindAttribLocation(p, 2, "a_color_2"); glBindAttribLocation(p, 3, "a_texCoord");
    glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { printf("FAIL link\n"); fails++; }
    printf("program %u: %d GPU passes\n", p, gl2std_program_passes(p));
    if (getenv("VBO_DUMP")) {
        const gl2_prog_obj *P = &progs[p];
        printf("  nstage %u nplan %u constp %u omit_colour %u normal %u uv1 %u uv0 %u custom_alpha %u bias %u repeat_uv0 %u dot3 %x full(n %u uv1 %u omit %u)\n",
               P->prog.nstage, P->prog.nplan, P->prog.has_constp, P->prog.omit_colour, P->prog.normal_input, P->prog.uv1_input, P->prog.uv0_input,
               P->prog.custom_alpha, P->prog.rounding_bias, P->prog.repeat_uv0, P->prog.dot3_mask, P->full_normal_input, P->full_uv1_input, P->full_omit_colour);
        printf("  attr_bind %u %u %u %u %u;", P->attr_bind[0], P->attr_bind[1], P->attr_bind[2], P->attr_bind[3], P->attr_bind[4]);
        for (unsigned i = 0; i < P->vs.nattr; i++) printf(" %s->slot %u", P->vs.attr_name[i], P->vs.attr_slot[i]);
        printf("\n  plan");
        for (unsigned u = 0; u < P->prog.nplan; u++) { printf(" ["); for (int k = 0; k < 12; k++) printf(" %u", P->prog.plan[u * 12 + k]); printf("]"); }
        printf(" alpha %x %x\n  gpu code %u:", P->prog.alpha[0], P->prog.alpha[1], P->prog.nstage);
        for (unsigned i = 0; i < P->prog.nstage; i++) printf(" %08x:%08x", P->prog.code[2 * i], P->prog.code[2 * i + 1]);
        printf("\n");
        printf("  colour_name %s\n", P->fs->colour_name ? P->fs->colour_name : "-");
        printf("  full code %u:", P->vs.ncode);
        for (unsigned i = 0; i < P->vs.ncode; i++) printf(" %08x:%08x", P->vs.code[i][0], P->vs.code[i][1]);
        printf("\n  varyings:"); for (unsigned i = 0; i < P->vs.nvary; i++) printf(" %s->out %u w%u", P->vs.vary_name[i], P->vs.vary_slot[i], P->vs.vary_w[i]);
        printf("\n");
    }
    return p;
}
static uint8_t tex[16 * 16 * 4];
#pragma pack(push, 1)
struct vtx { float x, y; uint8_t c[4], c2[4]; uint16_t u, v; };
#pragma pack(pop)
static void draw(GLuint p, const uint8_t c[4], const uint8_t c2[4]) {
    struct vtx q[4] = {{-1, -1, {0}, {0}, 0, 0}, {1, -1, {0}, {0}, 65535, 0}, {-1, 1, {0}, {0}, 0, 65535}, {1, 1, {0}, {0}, 65535, 65535}};
    for (int i = 0; i < 4; i++) { memcpy(q[i].c, c, 4); memcpy(q[i].c2, c2, 4); }
    static const uint16_t idx[6] = {0, 1, 2, 2, 1, 3};
    GLuint b[2]; glGenBuffers(2, b);
    glBindBuffer(GL_ARRAY_BUFFER, b[0]); glBufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b[1]); glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof idx, idx, GL_STATIC_DRAW);
    glUseProgram(p);
    static const float id[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    glUniformMatrix4fv(glGetUniformLocation(p, "myPMVMatrix"), 1, GL_FALSE, id);
    glUniform1i(glGetUniformLocation(p, "s_texture"), 0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 20, (const void *)0); glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, 20, (const void *)8); glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, 20, (const void *)12); glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 2, GL_UNSIGNED_SHORT, GL_TRUE, 20, (const void *)16); glEnableVertexAttribArray(3);
    glClearColor(0.9f, 0.9f, 0.85f, 1); glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, 0);
    unsigned line = ctx.err_site; GLenum e = glGetError(); if (e) { printf("FAIL draw error %x (site %x)\n", e, line); fails++; }
    glDeleteBuffers(2, b);
}
static float cl(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static void check(const char *what, int sprite, const uint8_t c[4], const uint8_t c2[4], int tol) {
    static uint8_t px[64 * 64 * 4]; glReadPixels(0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE, px);
    const float bg[4] = {0.9f, 0.9f, 0.85f, 1}; int worst = 0;
    for (int ty = 0; ty < 16; ty++) for (int tx = 0; tx < 16; tx++) {
        const uint8_t *p = px + 4 * ((ty * 4 + 2) * 64 + tx * 4 + 2), *t = tex + 4 * (ty * 16 + tx);
        float a = c[3] / 255.f, vc[4] = {c[0] / 255.f * a, c[1] / 255.f * a, c[2] / 255.f * a, a}, src[4], o[4];
        for (int k = 0; k < 4; k++) src[k] = t[k] / 255.f * vc[k] + (sprite ? c2[k] / 255.f * t[3] / 255.f : 0);
        for (int k = 0; k < 4; k++) o[k] = cl(cl(src[k]) + bg[k] * (1 - cl(src[3])));
        for (int k = 0; k < 3; k++) { int d = abs((int)p[k] - (int)lrintf(o[k] * 255)); if (d > worst) worst = d; }
        if (getenv("VBO_DUMP") && ty == 8 && (tx == 1 || tx == 8)) printf("  texel %d,%d: got %u %u %u want %.0f %.0f %.0f\n", tx, ty, p[0], p[1], p[2], o[0] * 255, o[1] * 255, o[2] * 255);
    }
    printf("%s %-36s worst error %d/255\n", worst <= tol ? "ok  " : "FAIL", what, worst);
    if (worst > tol) fails++;
}
int main(void) {
    gl2_init(&ctx, progs, seg, 4096, 0, 0);
    gl2_texture_arena(&ctx, arena, 0x01000000, sizeof arena, 0, 0);
    ctx.soft_target = target; ctx.soft_depth = depth; ctx.soft_width = ctx.soft_height = ctx.soft_stride = 64;
    gl2std_set_context(&ctx);
    gl2std_fragment_passes(2);
    glViewport(0, 0, 64, 64);
    /* premultiplied glyph atlas: white glyphs with soft edges */
    for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
        uint8_t *p = tex + 4 * (y * 16 + x);
        int a = (x >= 3 && x < 13 && y >= 3 && y < 13) ? (x == 3 || x == 12 ? 128 : 255) : 0;
        p[0] = p[1] = p[2] = p[3] = (uint8_t)a;
    }
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, tex);
    GLuint ps = prog(vs_sprite, fs_sprite), pm = prog(vs_mod, fs_mod);
    /* the GPU copy of the modulate program: its v_color is the vertex colour (one combiner stage
     * reading the colour output; the colour input is sent) */
    {
        const gl2_prog_obj *P = &progs[pm];
        int writes_colour = 0;
        for (unsigned i = 0; i < P->prog.nstage; i++) if (((P->prog.code[2 * i] >> 5) & 7u) == 3u && ((P->prog.code[2 * i + 1] >> 12) & 15u) == 1u) writes_colour = 1;
        printf("modulate program: colour varying %s, %u combiner stage(s), colour input %s\n", P->fs->colour_name ? P->fs->colour_name : "(none)",
               P->prog.nplan, P->prog.omit_colour ? "omitted" : "sent");
        if (!P->fs->colour_name || strcmp(P->fs->colour_name, "v_color") || P->prog.nplan != 1 || P->prog.omit_colour) { printf("FAIL modulate program GPU layout\n"); fails++; }
        (void)writes_colour;
    }
    static const uint8_t black[4] = {0, 0, 0, 255}, half[4] = {0, 0, 0, 128}, red[4] = {255, 40, 20, 255}, none[4] = {0, 0, 0, 0};
    draw(ps, black, none); check("sprite program, black", 1, black, none, 2);
    draw(pm, black, none); check("modulate program, black", 0, black, none, 2);
    draw(pm, half, none); check("modulate program, half-transparent", 0, half, none, 2);
    draw(pm, red, none); check("modulate program, red", 0, red, none, 2);
    printf(fails ? "FAILURES %d\n" : "PASS game vertex buffer layout\n", fails);
    return fails != 0;
}
