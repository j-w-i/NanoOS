/* Host test: texture arena allocation. Textures hold level 0 only until a mip level is written;
 * freed blocks are reused (first fit), so loading and freeing atlases does not run the arena
 * out; a texture that gains mips is moved with its level 0 intact. */
#include "gl2prefix.h"
#include "../gl2api.h"
#include "gl2prefix_undef.h"
#include "GLES2/gl2.h"
#include "gl2std.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static gl2_ctx ctx; static gl2_prog_obj progs[GL2_MAX_PROGRAMS]; static uint32_t seg[4096];
static uint32_t target[64 * 64]; static float depth[64 * 64]; static uint8_t arena[GL2_TEXTURE_ARENA_BYTES];
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL " __VA_ARGS__); printf("\n"); fails++; } } while (0)
static uint8_t px[128 * 128 * 4];
static int gpu_busy(void *u) { (void)u; return 1; }
static int wait_answer, waits;
static int gpu_wait(void *u) { (void)u; ++waits; return wait_answer; }
static int make(GLuint *t, int size) {
    glGenTextures(1, t); glBindTexture(GL_TEXTURE_2D, *t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    return glGetError() == GL_NO_ERROR;
}
static const char *vs = "attribute vec4 a_pos; attribute vec2 a_uv; varying vec2 vTexCoord; void main(){ vTexCoord = a_uv; gl_Position = a_pos; }";
static const char *fs = "precision lowp float; varying vec2 vTexCoord; uniform sampler2D s; void main(){ gl_FragColor = texture2D(s, vTexCoord); }";
int main(void) {
    gl2_init(&ctx, progs, seg, 4096, 0, 0);
    gl2_texture_arena(&ctx, arena, 0x01000000, sizeof arena, 0, 0);
    ctx.soft_target = target; ctx.soft_depth = depth; ctx.soft_width = ctx.soft_height = ctx.soft_stride = 64;
    gl2std_set_context(&ctx);
    glViewport(0, 0, 64, 64);
    for (int i = 0; i < 128 * 128; i++) { px[4 * i] = (uint8_t)i; px[4 * i + 1] = (uint8_t)(i >> 7); px[4 * i + 2] = 0x55; px[4 * i + 3] = 255; }
    /* fill with 128x128 RGBA textures (64 KB each, level 0 only: with mip chains one fewer fits) */
    static GLuint t[GL2_MAX_TEXTURES]; int n = 0;
    while (n < (int)GL2_MAX_TEXTURES && make(&t[n], 128)) n++;
    unsigned expect = GL2_TEXTURE_ARENA_BYTES / (128 * 128 * 4);
    printf("arena %u bytes: %d textures of 128x128 (level 0 is %u bytes)\n", (unsigned)GL2_TEXTURE_ARENA_BYTES, n, 128 * 128 * 4);
    CHECK((unsigned)n == expect, "%d textures fit, %u expected (no mip chains reserved)", n, expect);
    while (glGetError()) {}
    /* free every other one: the same number fits again */
    int freed = 0;
    for (int i = 0; i < n; i += 2) { glDeleteTextures(1, &t[i]); t[i] = 0; freed++; }
    int again = 0;
    for (int i = 0; i < n; i += 2) if (make(&t[i], 128)) again++;
    printf("freed %d, reloaded %d\n", freed, again);
    CHECK(again == freed, "freed blocks were not reused (%d of %d)", again, freed);
    while (glGetError()) {}
    /* free everything: one big texture fits in the joined space */
    glDeleteTextures(n, t);
    /* 64x128 + mips leave room only when all of it is free */
    int big = 0; GLuint tb; int sz = 128;
    big = make(&tb, sz);
    if (big) { glGenerateMipmap(GL_TEXTURE_2D); big = glGetError() == GL_NO_ERROR; }
    printf("after freeing all: %dx%d texture %s\n", sz, sz, big ? "fits" : "does not fit");
    CHECK(big, "freed space was not joined");
    glDeleteTextures(1, &tb);
    /* a texture that gains mips keeps its level 0 */
    GLuint a, b2; make(&a, 32); make(&b2, 32);           /* b2 right after a: a must move to grow */
    glBindTexture(GL_TEXTURE_2D, a);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    unsigned before = ctx.textures[0].arena_off;
    gl2_texture_obj *ta = 0; for (unsigned i = 0; i < GL2_MAX_TEXTURES; i++) if (ctx.textures[i].reserved && ctx.textures[i].name == a) ta = &ctx.textures[i];
    before = ta ? ta->arena_off : 0;
    glGenerateMipmap(GL_TEXTURE_2D);
    CHECK(glGetError() == GL_NO_ERROR, "glGenerateMipmap failed");
    printf("mipmapped texture moved from %u to %u (%u bytes)\n", before, ta ? ta->arena_off : 0, ta ? ta->arena_bytes : 0);
    GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(v, 1, &vs, 0); glCompileShader(v); glShaderSource(f, 1, &fs, 0); glCompileShader(f);
    GLuint p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f);
    glBindAttribLocation(p, 0, "a_pos"); glBindAttribLocation(p, 1, "a_uv"); glLinkProgram(p); glUseProgram(p);
    static const float pos[] = {-1, -1, 0, 1, 1, -1, 0, 1, -1, 1, 0, 1, 1, 1, 0, 1}, uv[] = {0, 0, 1, 0, 0, 1, 1, 1};
    glVertexAttribPointer(0, 4, GL_FLOAT, 0, 0, pos); glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, 0, 0, uv); glEnableVertexAttribArray(1);
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    static uint8_t out[64 * 64 * 4]; glReadPixels(0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE, out);
    int bad = 0;
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        const uint8_t *o = out + 4 * ((y * 2) * 64 + x * 2), *s = px + 4 * (y * 32 + x);
        if (o[0] != s[0] || o[1] != s[1] || o[2] != s[2]) bad++;
    }
    CHECK(!bad, "%d texels of the moved level 0 differ", bad);
    /* retired storage: with the GPU busy, a deleted texture's block stays held (it may still be
     * sampled); a full arena waits for the GPU (texture_gpu_wait) and reuses those blocks */
    glDeleteTextures(1, &a); glDeleteTextures(1, &b2); while (glGetError()) {}
    static GLuint r[GL2_MAX_TEXTURES]; int nr = 0;
    while (nr < (int)GL2_MAX_TEXTURES && make(&r[nr], 128)) nr++;
    while (glGetError()) {}
    ctx.texture_write_guard = gpu_busy; ctx.texture_write_guard_user = 0;
    for (unsigned i = 0; i < GL2_MAX_TEXTURES; i++) if (ctx.textures[i].reserved) ctx.textures[i].gpu_ref = 1;
    ctx.texture_gpu_refs = 1;
    for (int i = 0; i < nr; i += 2) { glDeleteTextures(1, &r[i]); r[i] = 0; }
    GLuint late; int fit = make(&late, 128);
    CHECK(!fit, "a texture fitted into retired storage while the GPU was busy");
    while (glGetError()) {}
    ctx.texture_gpu_wait = gpu_wait; ctx.texture_gpu_wait_user = 0; wait_answer = 1;
    fit = make(&late, 128);
    CHECK(!fit && waits == 1, "with draws open the wait must refuse (%d, %d waits)", fit, waits);
    while (glGetError()) {}
    wait_answer = 0;
    fit = make(&late, 128);
    printf("full arena with retired blocks: %s after %d GPU waits, %u reclaims\n", fit ? "fits" : "does not fit", waits, (unsigned)ctx.arena_reclaims);
    CHECK(fit && ctx.arena_reclaims == 1, "retired storage was not reclaimed after the GPU wait");
    printf(fails ? "FAILURES %d\n" : "PASS texture arena reuse and mip growth\n", fails);
    return fails != 0;
}
