/* Host test: NPOT texture upload (resampled to a power of two), the extra glEnable caps and
 * glBlendEquation. Draws an NPOT texture over the whole target and checks the pixels. */
#include "gl2prefix.h"
#include "../gl2api.h"
#include "gl2prefix_undef.h"
#include "GLES2/gl2.h"
#include "gl2std.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static gl2_ctx ctx; static gl2_prog_obj progs[GL2_MAX_PROGRAMS]; static uint32_t seg[2048];
static uint32_t target[64 * 64]; static float depth[64 * 64]; static uint8_t arena[GL2_TEXTURE_ARENA_BYTES];
static uint8_t scratch[128 * 128 * 4];
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL " __VA_ARGS__); printf("\n"); fails++; } } while (0)
static const char *vs = "attribute vec4 a_pos; attribute vec2 a_uv; varying vec2 v_uv; void main(){ v_uv = a_uv; gl_Position = a_pos; }";
static const char *fs = "precision mediump float; varying vec2 v_uv; uniform sampler2D s_tex; void main(){ gl_FragColor = texture2D(s_tex, v_uv); }";
int main(void) {
    gl2_init(&ctx, progs, seg, 2048, 0, 0);
    gl2_texture_arena(&ctx, arena, 0x01000000, sizeof arena, 0, 0);
    ctx.soft_target = target; ctx.soft_depth = depth; ctx.soft_width = ctx.soft_height = ctx.soft_stride = 64;
    gl2std_set_context(&ctx);
    glViewport(0, 0, 64, 64);
    /* caps */
    CHECK(glIsEnabled(GL_DITHER), "dither on by default");
    glDisable(GL_DITHER); glDisable(GL_STENCIL_TEST); glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE); glDisable(GL_SAMPLE_COVERAGE);
    CHECK(glGetError() == GL_NO_ERROR, "disable caps");
    CHECK(!glIsEnabled(GL_DITHER), "dither off");
    glEnable(GL_STENCIL_TEST); CHECK(glIsEnabled(GL_STENCIL_TEST) && glGetError() == GL_NO_ERROR, "stencil state");
    glDisable(GL_STENCIL_TEST);
    /* blend equation */
    glBlendEquation(GL_FUNC_ADD); CHECK(glGetError() == GL_NO_ERROR, "FUNC_ADD");
    glBlendEquation(0x1234); CHECK(glGetError() == GL_INVALID_ENUM, "bad equation");
    GLint eq = 0; glGetIntegerv(GL_BLEND_EQUATION_RGB, &eq); CHECK(eq == GL_FUNC_ADD, "equation query %x", eq);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    GLint bs = 0, bd = 0, bsa = 0, bda = 0;
    glGetIntegerv(GL_BLEND_SRC_RGB, &bs); glGetIntegerv(GL_BLEND_DST_RGB, &bd); glGetIntegerv(GL_BLEND_SRC_ALPHA, &bsa); glGetIntegerv(GL_BLEND_DST_ALPHA, &bda);
    CHECK(bs == GL_ONE && bsa == GL_ONE && bd == GL_ONE_MINUS_SRC_ALPHA && bda == GL_ONE_MINUS_SRC_ALPHA, "blend factor queries %x %x %x %x", bs, bd, bsa, bda);
    /* NPOT texture: 12x10 RGBA, left half red, right half blue */
    uint8_t img[12 * 10 * 4];
    for (int y = 0; y < 10; y++) for (int x = 0; x < 12; x++) {
        uint8_t *p = img + 4 * (y * 12 + x);
        p[0] = x < 6 ? 255 : 0; p[1] = 0; p[2] = x < 6 ? 0 : 255; p[3] = 255;
    }
    GLuint tex; glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 12, 10, 0, GL_RGBA, GL_UNSIGNED_BYTE, img);
    CHECK(glGetError() == GL_INVALID_VALUE, "NPOT without scratch is refused");
    gl2std_texture_npot_scratch(scratch, sizeof scratch);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 12, 10, 0, GL_RGBA, GL_UNSIGNED_BYTE, img);
    CHECK(glGetError() == GL_NO_ERROR, "NPOT upload");
    /* 16-bit packed NPOT */
    uint16_t img16[20 * 9]; for (int i = 0; i < 20 * 9; i++) img16[i] = 0xF00F;
    GLuint tex2; glGenTextures(1, &tex2); glBindTexture(GL_TEXTURE_2D, tex2);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 20, 9, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, img16);
    CHECK(glGetError() == GL_NO_ERROR, "NPOT 4444 upload");
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, tex);
    /* draw */
    GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(v, 1, &vs, 0); glCompileShader(v);
    glShaderSource(f, 1, &fs, 0); glCompileShader(f);
    GLuint pr = glCreateProgram(); glAttachShader(pr, v); glAttachShader(pr, f);
    glBindAttribLocation(pr, 0, "a_pos"); glBindAttribLocation(pr, 1, "a_uv"); glLinkProgram(pr);
    GLint ok = 0; glGetProgramiv(pr, GL_LINK_STATUS, &ok); CHECK(ok, "link");
    glUseProgram(pr); glUniform1i(glGetUniformLocation(pr, "s_tex"), 0);
    static const float pos[] = {-1, -1, 0, 1, 1, -1, 0, 1, -1, 1, 0, 1, 1, 1, 0, 1};
    static const float uv[] = {0, 0, 1, 0, 0, 1, 1, 1};
    glVertexAttribPointer(0, 4, GL_FLOAT, 0, 0, pos); glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, 0, 0, uv); glEnableVertexAttribArray(1);
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    CHECK(glGetError() == GL_NO_ERROR, "draw");
    uint8_t px[64 * 64 * 4];
    glReadPixels(0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE, px);
    const uint8_t *l = px + 4 * (32 * 64 + 8), *r = px + 4 * (32 * 64 + 56);
    CHECK(l[0] > 200 && l[2] < 50, "left red (%u,%u,%u)", l[0], l[1], l[2]);
    CHECK(r[2] > 200 && r[0] < 50, "right blue (%u,%u,%u)", r[0], r[1], r[2]);
    printf(fails ? "FAILURES %d\n" : "PASS\n", fails);
    return fails != 0;
}
