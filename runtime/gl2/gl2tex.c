/* Managed base-level textures for the measured ARGB8888 twiddled MBX path.
 * No register/clock access, allocation, or implicit GPU waits. Caller supplies
 * mapped GPU storage and a cache/upload hook; see gl2api.h for lifetime rules. */
#include "gl2api.h"
static void terr_at(gl2_ctx *c, uint32_t e, uint32_t line) { if (!c->err) { c->err = e; c->err_site = 0x10000u | line; } }
#define terr(c, e) terr_at((c), (e), __LINE__)
static gl2_texture_obj *named(gl2_ctx *c, uint32_t name) {
    if (!name) return 0;
    for (uint32_t i = 0; i < GL2_MAX_TEXTURES; ++i)
        if (c->textures[i].reserved && c->textures[i].name == name) return &c->textures[i];
    return 0;
}
static void reserve(gl2_texture_obj *t, uint32_t name) {
    t->name = name; t->reserved = 1; t->used = t->defined = t->size = t->log2size = 0;
    t->format = t->storage = 0;
    t->min_filter = GL_NEAREST_MIPMAP_LINEAR; t->mag_filter = GL_LINEAR;
    t->wrap_s = t->wrap_t = GL_REPEAT;
}
static gl2_texture_obj *bound(gl2_ctx *c, uint32_t target) {
    if (target != GL_TEXTURE_2D) { terr(c, GL_INVALID_ENUM); return 0; }
    gl2_texture_obj *t = named(c, c->texture_binding[c->active_texture]);
    if (!t || !t->used) { terr(c, GL_INVALID_OPERATION); return 0; }
    return t;
}
void gl2_texture_arena(gl2_ctx *c, void *cpu, uint32_t gpuva, uint32_t bytes, gl2_texture_sync_fn sync, void *user) {
    if (!cpu || ((uintptr_t)cpu & 3u) || bytes < GL2_TEXTURE_ARENA_BYTES || (gpuva & 127u) ||
        gpuva > 0x02000000u - GL2_TEXTURE_ARENA_BYTES ||
        (uintptr_t)cpu > UINTPTR_MAX - GL2_TEXTURE_ARENA_BYTES) { terr(c, GL_INVALID_VALUE); return; }
    for (uint32_t i = 0; i < GL2_MAX_TEXTURES; ++i) if (c->textures[i].defined) { terr(c, GL_INVALID_OPERATION); return; }
    c->texture_cpu = cpu; c->texture_va = gpuva; c->texture_arena_used = 0;
    for (uint32_t i = 0; i < GL2_MAX_TEXTURES; ++i) c->textures[i].arena_bytes = 0;
    c->texture_sync = sync; c->texture_sync_user = user;
    gl2_invalidate_state_cache(c);
}
void glGenTextures(gl2_ctx *c, int n, uint32_t *names) {
    if (n < 0 || (n && !names)) { terr(c, GL_INVALID_VALUE); return; }
    uint32_t free_slots = 0;
    for (uint32_t i = 0; i < GL2_MAX_TEXTURES; ++i) free_slots += !c->textures[i].reserved;
    if ((uint32_t)n > free_slots) { terr(c, GL_OUT_OF_MEMORY); return; }
    for (int k = 0; k < n; ++k) {
        while (!c->next_texture || named(c, c->next_texture)) ++c->next_texture;
        for (uint32_t i = 0; i < GL2_MAX_TEXTURES; ++i) if (!c->textures[i].reserved) {
            reserve(&c->textures[i], c->next_texture++); names[k] = c->textures[i].name; break;
        }
    }
}
void glActiveTexture(gl2_ctx *c, uint32_t texture) {
    if (texture != GL_TEXTURE0 && texture != GL_TEXTURE1) { terr(c, GL_INVALID_ENUM); return; }
    c->active_texture = texture - GL_TEXTURE0;
    gl2_invalidate_state_cache(c);
}
void glBindTexture(gl2_ctx *c, uint32_t target, uint32_t name) {
    if (target != GL_TEXTURE_2D) { terr(c, GL_INVALID_ENUM); return; }
    if (name) {
        gl2_texture_obj *t = named(c, name);
        if (!t) for (uint32_t i = 0; i < GL2_MAX_TEXTURES; ++i) if (!c->textures[i].reserved) {
            t = &c->textures[i]; reserve(t, name); break;
        }
        if (!t) { terr(c, GL_OUT_OF_MEMORY); return; }
        t->used = 1;
    }
    c->texture_binding[c->active_texture] = name; c->texture_managed[c->active_texture] = 1;
    gl2_invalidate_state_cache(c);
}
void glDeleteTextures(gl2_ctx *c, int n, const uint32_t *names) {
    if (n < 0 || (n && !names)) { terr(c, GL_INVALID_VALUE); return; }
    for (int k = 0; k < n; ++k) {
        gl2_texture_obj *t = named(c, names[k]); if (!t) continue;
        for (uint32_t u = 0; u < 2; ++u) if (c->texture_binding[u] == t->name) {
            c->texture_binding[u] = 0; c->texture_managed[u] = 1;
        }
        t->reserved = t->used = t->defined = 0;
        /* its derived channel copies go with it (a reused name must not find them) */
        for (uint32_t i = 0; i < GL2_DERIVED_SLOTS; ++i) if (c->derived[i].src == names[k] || c->derived[i].name == names[k]) {
            gl2_texture_obj *d = c->derived[i].name != names[k] ? named(c, c->derived[i].name) : 0;
            if (d) d->reserved = d->used = d->defined = 0;
            c->derived[i].src = c->derived[i].name = c->derived[i].ch = c->derived[i].version = 0;
        }
    }
    gl2_invalidate_state_cache(c);
}
int glIsTexture(gl2_ctx *c, uint32_t name) { gl2_texture_obj *t = named(c, name); return t && t->used; }
static uint32_t *parameter(gl2_texture_obj *t, uint32_t pname) {
    if (pname == GL_TEXTURE_MIN_FILTER) return &t->min_filter;
    if (pname == GL_TEXTURE_MAG_FILTER) return &t->mag_filter;
    if (pname == GL_TEXTURE_WRAP_S) return &t->wrap_s;
    if (pname == GL_TEXTURE_WRAP_T) return &t->wrap_t;
    return 0;
}
void glTexParameteri(gl2_ctx *c, uint32_t target, uint32_t pname, int value) {
    gl2_texture_obj *t = bound(c, target); if (!t) return;
    uint32_t *p = parameter(t, pname); if (!p) { terr(c, GL_INVALID_ENUM); return; }
    int valid;
    if (pname == GL_TEXTURE_MIN_FILTER) valid = value == GL_NEAREST || value == GL_LINEAR ||
        (value >= GL_NEAREST_MIPMAP_NEAREST && value <= GL_LINEAR_MIPMAP_LINEAR);
    else if (pname == GL_TEXTURE_MAG_FILTER) valid = value == GL_NEAREST || value == GL_LINEAR;
    else valid = value == GL_REPEAT || value == GL_CLAMP_TO_EDGE || value == GL_MIRRORED_REPEAT;
    if (!valid) { terr(c, GL_INVALID_ENUM); return; }
    uint32_t supported;
    if (pname == GL_TEXTURE_MIN_FILTER) supported = (uint32_t)value;
    else if (pname == GL_TEXTURE_MAG_FILTER) supported = (value == GL_LINEAR) ? GL_LINEAR : GL_NEAREST;
    else supported = (value == GL_CLAMP_TO_EDGE) ? GL_CLAMP_TO_EDGE : GL_REPEAT;
    if ((uint32_t)value != supported) { terr(c, GL_INVALID_OPERATION); return; }
    *p = (uint32_t)value;
    gl2_invalidate_state_cache(c);
}
int glGetTexParameteriv(gl2_ctx *c, uint32_t target, uint32_t pname) {
    gl2_texture_obj *t = bound(c, target); if (!t) return 0;
    uint32_t *p = parameter(t, pname); if (!p) { terr(c, GL_INVALID_ENUM); return 0; }
    return (int)*p;
}
void glPixelStorei(gl2_ctx *c, uint32_t pname, int value) {
    if (pname != GL_UNPACK_ALIGNMENT && pname != GL_PACK_ALIGNMENT) { terr(c, GL_INVALID_ENUM); return; }
    if (value != 1 && value != 2 && value != 4 && value != 8) { terr(c, GL_INVALID_VALUE); return; }
    if (pname == GL_UNPACK_ALIGNMENT) c->unpack_alignment = (uint32_t)value;
    else c->pack_alignment = (uint32_t)value;
}
/* Six coordinate bits suffice for this arena. Spread once per row; increment
 * the interleaved x lane by carry propagation instead of a bit loop per texel. */
static uint32_t spread(uint32_t v) {
    v &= 0xffffu;
    v = (v | (v << 8)) & 0x00ff00ffu;
    v = (v | (v << 4)) & 0x0f0f0f0fu;
    v = (v | (v << 2)) & 0x33333333u;
    return (v | (v << 1)) & 0x55555555u;
}
static uint32_t rect_morton(uint32_t lw, uint32_t lh, uint32_t x, uint32_t y) {
    uint32_t lm = lw < lh ? lw : lh;
    uint32_t mask = (1u << lm) - 1u;
    uint32_t tiles_x = (1u << lw) >> lm;
    uint32_t tile = (x >> lm) + (y >> lm) * tiles_x;
    return (tile << (2u * lm)) | (spread(x & mask) << 1) | spread(y & mask);
}
/* Texture storage is allocated from the arena by size (level 0 + the full mip chain,
 * 128-byte aligned for the sampler address field). Fixed GL2_TEXTURE_SLOT_BYTES slots
 * let a 1024x1024 RGBA16 atlas's mips (2.67 MB) spill into the next texture: OpenLara's
 * distant room surfaces sampled another atlas. */
static uint32_t slot_offset(gl2_ctx *c, const gl2_texture_obj *t) { (void)c; return t->arena_off; }
/* Texture memory the GPU may still read must not change: a frame's draws are rendered
 * (and their textures sampled) when the frame ends, and the previous frame may still be
 * rendering. The backend's guard says whether such work exists (>0) or writes are unsafe
 * altogether (<0). While work exists, a texture no queued draw has sampled can still be
 * written: arena storage is handed out by a bump allocator, never shared with another
 * texture unless the arena is recycled, which tex_reserve skips while refs are live.
 * So a game can load a level's textures in the middle of a frame (SHMUP does). */
static int tex_write_blocked(gl2_ctx *c, const gl2_texture_obj *t) {
    if (!c->texture_write_guard || c->texture_write_force) return 0;
    int g = c->texture_write_guard(c->texture_write_guard_user);
    if (!g) {
        if (c->texture_gpu_refs) { for (uint32_t i = 0; i < GL2_MAX_TEXTURES; ++i) c->textures[i].gpu_ref = 0; c->texture_gpu_refs = 0; }
        return 0;
    }
    return g < 0 || t->gpu_ref;
}
/* A deleted texture's object can be reused (new name, same object) while the GPU may
 * still sample its old storage. Defining level 0 of such a not-yet-defined object then
 * takes fresh arena storage instead of writing over the old region. */
static int arena_retire(gl2_ctx *c, uint32_t off, uint32_t bytes);
static void tex_fresh_storage(gl2_ctx *c, gl2_texture_obj *t) {
    if (t->defined || !t->gpu_ref || !c->texture_write_guard) return;
    if (c->texture_write_guard(c->texture_write_guard_user) > 0 && !arena_retire(c, t->arena_off, t->arena_bytes)) { t->arena_bytes = 0; t->gpu_ref = 0; }
}
static uint32_t storage_bytes(uint32_t storage);
static uint32_t chain_bytes(uint32_t w, uint32_t h, uint32_t storage) {
    uint32_t total = 0;
    for (;;) {
        uint32_t sw = w, sh = h;
        if (storage == GL2_TEX_PVRTC4_RGB || storage == GL2_TEX_PVRTC4_RGBA) { if (sw < 8u) sw = 8u; if (sh < 8u) sh = 8u; total += (sw * sh) >> 1; }
        else total += sw * sh * storage_bytes(storage);
        if (w == 1u && h == 1u) break;
        if (w > 1u) w >>= 1;
        if (h > 1u) h >>= 1;
    }
    return total;
}
/* Arena allocation: first fit among the blocks in use, so a game that frees and loads
 * atlases (Clash of Clans' shop and battle screens) reuses the space. A block is in use while
 * its texture exists, or while the GPU may still sample it (gpu_ref: a deleted texture, or
 * storage a texture left on a move) - those "retired" blocks are released once the GPU is
 * seen idle. Textures hold level 0 only until a mip level is written (tex_grow). */
#ifndef GL2_ARENA_RETIRED
#define GL2_ARENA_RETIRED 32u
#endif
static struct { uint32_t off, bytes; } arena_retired[GL2_ARENA_RETIRED];
static uint32_t arena_nretired;
static int gpu_idle(gl2_ctx *c) { return !c->texture_write_guard || c->texture_write_guard(c->texture_write_guard_user) == 0; }
static int arena_retire(gl2_ctx *c, uint32_t off, uint32_t bytes) {
    if (!bytes || gpu_idle(c)) return 0;
    if (arena_nretired == GL2_ARENA_RETIRED) return -1;
    arena_retired[arena_nretired].off = off; arena_retired[arena_nretired].bytes = bytes; ++arena_nretired;
    return 0;
}
static int arena_held(const gl2_texture_obj *o) { return o->arena_bytes && (o->reserved || o->gpu_ref); }
static int overlaps_block(uint32_t a, uint32_t an, uint32_t b, uint32_t bn) { return a < b + bn && b < a + an; }
/* is [off, off+bytes) free of every block in use, other than skip's own? */
static int arena_free(gl2_ctx *c, const gl2_texture_obj *skip, uint32_t off, uint32_t bytes) {
    if (off > GL2_TEXTURE_ARENA_BYTES || bytes > GL2_TEXTURE_ARENA_BYTES - off) return 0;
    for (uint32_t i = 0; i < GL2_MAX_TEXTURES; ++i) {
        const gl2_texture_obj *o = &c->textures[i];
        if (o != skip && arena_held(o) && overlaps_block(off, bytes, o->arena_off, o->arena_bytes)) return 0;
    }
    for (uint32_t i = 0; i < arena_nretired; ++i) if (overlaps_block(off, bytes, arena_retired[i].off, arena_retired[i].bytes)) return 0;
    return 1;
}
static int arena_find(gl2_ctx *c, const gl2_texture_obj *skip, uint32_t bytes, uint32_t *out) {
    if (gpu_idle(c)) {   /* nothing queued samples anything: retired blocks and GPU refs go */
        arena_nretired = 0;
        if (c->texture_gpu_refs) { for (uint32_t i = 0; i < GL2_MAX_TEXTURES; ++i) c->textures[i].gpu_ref = 0; c->texture_gpu_refs = 0; }
    }
    uint32_t best = UINT32_MAX;
    if (arena_free(c, skip, 0, bytes)) best = 0;
    for (uint32_t i = 0; i < GL2_MAX_TEXTURES + arena_nretired; ++i) {   /* candidates: the end of each block */
        uint32_t end;
        if (i < GL2_MAX_TEXTURES) { const gl2_texture_obj *o = &c->textures[i]; if (o == skip || !arena_held(o)) continue; end = o->arena_off + o->arena_bytes; }
        else end = arena_retired[i - GL2_MAX_TEXTURES].off + arena_retired[i - GL2_MAX_TEXTURES].bytes;
        end = (end + 127u) & ~127u;
        if (end < best && arena_free(c, skip, end, bytes)) best = end;
    }
    if (best == UINT32_MAX) return -1;
    *out = best;
    return 0;
}
static void arena_high_water(gl2_ctx *c, const gl2_texture_obj *t) { if (t->arena_off + t->arena_bytes > c->texture_arena_used) c->texture_arena_used = t->arena_off + t->arena_bytes; }
static int derived_drop(gl2_ctx *c, int keep);
/* A full arena may be full of retired blocks (storage freed while the GPU could still sample
 * it): in a running game the GPU is seldom idle when a texture is allocated, so they linger
 * (2.6 MB in Clash of Clans' battles) and an allocation failed with them in the way. Wait for
 * the GPU (when the backend can: nothing recorded in an open frame) and let them go. */
static int arena_reclaim(gl2_ctx *c) {
    if (!c->texture_gpu_wait || (!arena_nretired && !c->texture_gpu_refs)) return -1;
    if (c->texture_gpu_wait(c->texture_gpu_wait_user)) return -1;
    arena_nretired = 0;
    if (c->texture_gpu_refs) { for (uint32_t i = 0; i < GL2_MAX_TEXTURES; ++i) c->textures[i].gpu_ref = 0; c->texture_gpu_refs = 0; }
    ++c->arena_reclaims;
    return 0;
}
static int tex_reserve(gl2_ctx *c, gl2_texture_obj *t, uint32_t bytes) {
    bytes = (bytes + 127u) & ~127u;
    /* its own block, if big enough and no other texture took it meanwhile (a deleted object's
     * block is free for others; the object can come back under a new name) */
    if (t->arena_bytes >= bytes && arena_free(c, t, t->arena_off, t->arena_bytes)) { t->arena_bytes = bytes; return 0; }   /* the tail is free again */
    uint32_t off;
    t->arena_bytes = 0;   /* its old contents are being replaced (tex_write_blocked / tex_fresh_storage ran) */
    if (arena_find(c, t, bytes, &off) && (arena_reclaim(c) || arena_find(c, t, bytes, &off))) {
        /* full (after reclaiming what the GPU no longer reads): the channel copies are a cache,
         * drop them (not t itself if it is one) and retry */
        int keep = -1;
        for (uint32_t i = 0; i < GL2_DERIVED_SLOTS; ++i) if (c->derived[i].src && c->derived[i].name == t->name) keep = (int)i;
        while (derived_drop(c, keep)) {}
        if (arena_find(c, t, bytes, &off)) return -1;
    }
    t->arena_off = off; t->arena_bytes = bytes; arena_high_water(c, t);
    return 0;
}
static uint32_t chain_bytes(uint32_t w, uint32_t h, uint32_t storage);
void glDeleteTextures(gl2_ctx *c, int n, const uint32_t *names);
/* channel copies (gl2_texture_derived): their total size, and dropping the least recently used
 * one other than slot `keep` (1 if one went) */
static uint32_t derived_total(gl2_ctx *c) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < GL2_DERIVED_SLOTS; ++i) { const gl2_texture_obj *d = c->derived[i].src ? named(c, c->derived[i].name) : 0; if (d) n += d->arena_bytes; }
    return n;
}
static int derived_drop(gl2_ctx *c, int keep) {
    int lru = -1;
    for (uint32_t i = 0; i < GL2_DERIVED_SLOTS; ++i)
        if ((int)i != keep && c->derived[i].src && (lru < 0 || c->derived[i].last < c->derived[lru].last)) lru = (int)i;
    if (lru < 0) return 0;
    uint32_t name = c->derived[lru].name;
    c->derived[lru].src = c->derived[lru].name = c->derived[lru].ch = c->derived[lru].version = 0;
    if (name) glDeleteTextures(c, 1, &name);   /* storage the GPU may still read stays held until it is idle */
    return 1;
}
/* Room for the whole mip chain before a level above 0 is written: move the texture (level 0 is
 * copied) when its block holds level 0 only. */
static int tex_grow(gl2_ctx *c, gl2_texture_obj *t) {
    uint32_t need = (chain_bytes(t->width ? t->width : t->size, t->height ? t->height : t->size, t->storage) + 127u) & ~127u, off;
    if (t->arena_bytes >= need) return 0;
    if (arena_find(c, 0, need, &off)) return -1;   /* its current block counts as in use: level 0 is copied from it */
    uint32_t old = t->arena_off, oldn = t->arena_bytes;
    if (t->gpu_ref && arena_retire(c, old, oldn)) return -1;
    for (uint32_t i = 0; i < oldn; ++i) c->texture_cpu[off + i] = c->texture_cpu[old + i];
    t->arena_off = off; t->arena_bytes = need; arena_high_water(c, t);
    return 0;
}
static uint32_t storage_bytes(uint32_t storage);
static uint32_t level_w(const gl2_texture_obj *t,uint32_t level){uint32_t w=(t->width?t->width:t->size)>>level;return w?w:1u;}
static uint32_t level_h(const gl2_texture_obj *t,uint32_t level){uint32_t h=(t->height?t->height:t->size)>>level;return h?h:1u;}
static uint32_t level_bytes(const gl2_texture_obj *t,uint32_t level){
    uint32_t sw=level_w(t,level),sh=level_h(t,level);
    if(t->storage==GL2_TEX_PVRTC4_RGB||t->storage==GL2_TEX_PVRTC4_RGBA){if(sw<8u)sw=8u;if(sh<8u)sh=8u;return (sw*sh)>>1;}
    return sw*sh*storage_bytes(t->storage);
}
static uint32_t level_offset(const gl2_texture_obj *t,uint32_t level){uint32_t off=0;for(uint32_t l=0;l<level;++l)off+=level_bytes(t,l);return off;}
static uint32_t defined_bytes(const gl2_texture_obj *t){uint32_t bytes=0;for(uint32_t l=0;l<=t->log2size;++l)if(t->level_mask&(1u<<l))bytes=level_offset(t,l)+level_bytes(t,l);if(!bytes)bytes=level_bytes(t,0);return bytes;}
/* Source buffers may alias texture storage. Stage only overlapping uploads;
 * normal uploads have no temporary copy. API/compiler scratch is serialized. */
#ifndef GL2_ALIAS_BYTES
#define GL2_ALIAS_BYTES GL2_TEXTURE_SLOT_BYTES
#endif
static uint8_t alias_source[GL2_ALIAS_BYTES];
static const void *stage_alias(gl2_ctx *c, gl2_texture_obj *t, uint32_t base, const void *pixels, uint32_t bytes, uint32_t output_bytes) {
    (void)t;
    uintptr_t src = (uintptr_t)pixels, dst = (uintptr_t)(c->texture_cpu + base);
    if (pixels && src < dst + output_bytes && dst < src + bytes && bytes <= GL2_ALIAS_BYTES) {
        const uint8_t *p = pixels;
        for (uint32_t i=0;i<bytes;++i) alias_source[i]=p[i];
        return alias_source;
    }
    return pixels;
}
typedef uint32_t texture_word __attribute__((__may_alias__));
static uint32_t packed16(const uint8_t *p) { return p ? (uint32_t)p[0] | (uint32_t)p[1]<<8 : 0; }
/* Correct nearest conversion for normalized 5/6-bit channels, no division call. */
static uint32_t unorm5(uint32_t v) { return (v * 527u + 23u) >> 6; }
static uint32_t unorm6(uint32_t v) { return (v * 259u + 33u) >> 6; }
static uint32_t storage_for(uint32_t format,uint32_t type) {
    if (type==GL_UNSIGNED_SHORT_5_6_5) return GL2_TEX_RGB565;
    if (type==GL_UNSIGNED_SHORT_4_4_4_4) return GL2_TEX_ARGB4444;
    if (type==GL_UNSIGNED_SHORT_5_5_5_1) return GL2_TEX_ARGB1555;
    return format==GL_LUMINANCE_ALPHA ? GL2_TEX_AL88 : GL2_TEX_ARGB8888;
}
static uint32_t storage_bytes(uint32_t storage) { return storage==GL2_TEX_ARGB8888 ? 4u : 2u; }
static uint32_t rgba_pixel(const uint8_t *p,uint32_t format,uint32_t type) {
    uint32_t v=packed16(p);
    if (type==GL_UNSIGNED_SHORT_5_6_5) return 0xff000000u|unorm5(v>>11)<<16|unorm6((v>>5)&63)<<8|unorm5(v&31);
    if (type==GL_UNSIGNED_SHORT_4_4_4_4) return (v&15)*17<<24|(v>>12)*17<<16|((v>>8)&15)*17<<8|((v>>4)&15)*17;
    if (type==GL_UNSIGNED_SHORT_5_5_5_1) return (0u-(v&1))<<24|unorm5(v>>11)<<16|unorm5((v>>6)&31)<<8|unorm5((v>>1)&31);
    if (format==GL_RGB) return 0xff000000u|(p?(uint32_t)p[0]<<16|(uint32_t)p[1]<<8|p[2]:0);
    return p?(uint32_t)p[3]<<24|(uint32_t)p[0]<<16|(uint32_t)p[1]<<8|p[2]:0;
}
static uint32_t native_pixel(uint32_t rgba,uint32_t storage) {
    uint32_t r=rgba>>16&255,g=rgba>>8&255,b=rgba&255,a=rgba>>24;
    if (storage==GL2_TEX_RGB565) return ((r*31+127)/255)<<11|((g*63+127)/255)<<5|(b*31+127)/255;
    if (storage==GL2_TEX_ARGB4444) return ((a*15+127)/255)<<12|((r*15+127)/255)<<8|((g*15+127)/255)<<4|(b*15+127)/255;
    if (storage==GL2_TEX_AL88) return (a<<8)|((r*77+g*150+b*29+128)>>8);
    return (a>=128u)<<15|((r*31+127)/255)<<10|((g*31+127)/255)<<5|(b*31+127)/255;
}
static uint32_t native_to_rgba(uint32_t v,uint32_t storage) {
    if (storage==GL2_TEX_RGB565) { uint32_t r=(v>>11)*255/31,g=((v>>5)&63)*255/63,b=(v&31)*255/31; return 0xff000000u|(r<<16)|(g<<8)|b; }
    if (storage==GL2_TEX_ARGB4444) { uint32_t a=(v>>12)*17,r=(v>>8&15)*17,g=(v>>4&15)*17,b=(v&15)*17; return (a<<24)|(r<<16)|(g<<8)|b; }
    if (storage==GL2_TEX_AL88) { uint32_t l=v&255; return ((v>>8)<<24)|(l<<16)|(l<<8)|l; }
    return ((v>>15)?0xff000000u:0)|((v>>10&31)*255/31<<16)|(((v>>5)&31)*255/31<<8)|((v&31)*255/31);
}
typedef uint16_t texture_half __attribute__((__may_alias__));
/* Aligned full tiles: two source word loads and two destination word stores
 * move four native texels. Format reordering operates on both halfwords at once. */
static void upload16_tiles(gl2_ctx *c,gl2_texture_obj *t,uint32_t base,uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint32_t pitch,const void *pixels){
 texture_word *dst=(texture_word *)(c->texture_cpu+base);const uint8_t *src=pixels;uint32_t first_x=spread(x);
#define TILES(expression) do { \
 for(uint32_t j=0;j<h;j+=2){const texture_word *r0=(const texture_word *)(src+j*pitch),*r1=(const texture_word *)(src+(j+1)*pitch);uint32_t mx=first_x,my=spread(y+j)>>1; \
  for(uint32_t i=0;i<w/2;++i){uint32_t v=r0[i],a=(expression);v=r1[i];uint32_t b=(expression),index=mx|my; \
   dst[index]=(a&65535u)|(b<<16);dst[index+1]=(a>>16)|(b&0xffff0000u);mx=(mx-0x55555554u)&0x55555554u; \
  } \
 } \
}while(0)
 if(t->storage==GL2_TEX_ARGB4444){TILES((v>>4&0x0fff0fffu)|(v<<12&0xf000f000u));}
 else if(t->storage==GL2_TEX_ARGB1555){TILES((v>>1&0x7fff7fffu)|(v<<15&0x80008000u));}
 else{TILES(v);}
#undef TILES
}
static void upload16(gl2_ctx *c,gl2_texture_obj *t,uint32_t base,uint32_t x,uint32_t y,uint32_t w,uint32_t h,uint32_t format,uint32_t type,uint32_t bpp,const void *pixels) {
    uint8_t *basep=c->texture_cpu+base;
    texture_half *dst=(texture_half *)basep;texture_word *words=(texture_word *)basep;
    const uint8_t *src=pixels;
    uint32_t pitch=(w*bpp+c->unpack_alignment-1)&~(c->unpack_alignment-1),first_x=spread(x);
    int direct=(t->storage==GL2_TEX_RGB565 && type==GL_UNSIGNED_SHORT_5_6_5) ||
        (t->storage==GL2_TEX_ARGB4444 && type==GL_UNSIGNED_SHORT_4_4_4_4) ||
        (t->storage==GL2_TEX_ARGB1555 && type==GL_UNSIGNED_SHORT_5_5_5_1) || t->storage==GL2_TEX_AL88;
    if(direct && src && !((uintptr_t)src&3u) && !(pitch&3u) && !((x|y|w|h)&1u)) {
        upload16_tiles(c,t,base,x,y,w,h,pitch,src);return;
    }
    /* Adjacent Morton halfwords differ in y, not x. Pair source rows and emit
     * full bus words; isolated top/bottom rows retain halfword writes. */
#define HALF_ROW(expression) do { \
    const uint8_t *row=src?src+j*pitch:0;uint32_t mx=first_x<<1,my=spread(y+j); \
    for(uint32_t i=0;i<w;++i) { const uint8_t *p=row?row+i*bpp:0;uint32_t v=packed16(p);(void)v; \
        dst[mx|my]=(uint16_t)(expression);mx=(mx-0xaaaaaaaau)&0xaaaaaaaau; } \
} while(0)
#define WRITE16(expression) do { \
    uint32_t j=0; \
    if((y&1u) && h) { HALF_ROW(expression);++j; } \
    for(;j+1<h;j+=2) { \
        const uint8_t *r0=src?src+j*pitch:0,*r1=r0?r0+pitch:0; \
        uint32_t mx=first_x,my=spread(y+j)>>1; \
        for(uint32_t i=0;i<w;++i) { \
            const uint8_t *p=r0?r0+i*bpp:0;uint32_t v=packed16(p);(void)v; \
            uint32_t lo=(expression);p=r1?r1+i*bpp:0;v=packed16(p); \
            uint32_t hi=(expression);words[mx|my]=lo|(hi<<16);mx=(mx-0x55555555u)&0x55555555u; \
        } \
    } \
    if(j<h) { HALF_ROW(expression); } \
} while(0)
    if ((t->storage==GL2_TEX_RGB565 && type==GL_UNSIGNED_SHORT_5_6_5) || t->storage==GL2_TEX_AL88) { WRITE16(v); }
    else if(t->storage==GL2_TEX_ARGB4444 && type==GL_UNSIGNED_SHORT_4_4_4_4) { WRITE16((v>>4)|(v&15)<<12); }
    else if(t->storage==GL2_TEX_ARGB1555 && type==GL_UNSIGNED_SHORT_5_5_5_1) { WRITE16((v>>1)|(v&1)<<15); }
    else { WRITE16(native_pixel(rgba_pixel(p,format,type),t->storage)); }
#undef WRITE16
#undef HALF_ROW
}
/* Rectangular textures twiddle by the level's own size (run520 emulator probe: the
 * 1024x512 objects atlas wrote every mip with level-0 indices, so Lara and doors
 * sampled garbage). Square levels are size-independent Morton order. */
static uint32_t level_log2(uint32_t l2, uint32_t level) { return l2 > level ? l2 - level : 0u; }
static void upload(gl2_ctx *c, gl2_texture_obj *t, uint32_t level, uint32_t base, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t format, uint32_t type, uint32_t bpp, const void *pixels) {
    uint32_t lw = level_log2(t->log2w, level), lh = level_log2(t->log2h, level);
    if (lw != lh) {
        texture_half *dst16 = (texture_half *)(c->texture_cpu + base);
        const uint8_t *src = pixels;
        uint32_t pitch = (w * bpp + c->unpack_alignment - 1) & ~(c->unpack_alignment - 1);
        for (uint32_t j = 0; j < h; ++j) {
            const uint8_t *row = src ? src + j * pitch : 0;
            for (uint32_t i = 0; i < w; ++i) {
                const uint8_t *p = row ? row + i * bpp : 0;
                uint32_t idx = rect_morton(lw, lh, x + i, y + j);
                if (t->storage == GL2_TEX_ARGB8888) {
                    uint32_t val = 0;
                    if (format == GL_RGBA && type == GL_UNSIGNED_BYTE) val = p ? ((uint32_t)p[3]<<24 | (uint32_t)p[0]<<16 | (uint32_t)p[1]<<8 | p[2]) : 0;
                    else val = rgba_pixel(p, format, type);
                    ((texture_word *)(c->texture_cpu + base))[idx] = val;
                } else {
                    uint32_t v = type == GL_UNSIGNED_BYTE ? 0 : packed16(p);
                    if ((t->storage == GL2_TEX_RGB565 && type == GL_UNSIGNED_SHORT_5_6_5) || t->storage == GL2_TEX_AL88) dst16[idx] = (uint16_t)v;
                    else if (t->storage == GL2_TEX_ARGB4444 && type == GL_UNSIGNED_SHORT_4_4_4_4) dst16[idx] = (uint16_t)((v>>4)|(v&15)<<12);
                    else if (t->storage == GL2_TEX_ARGB1555 && type == GL_UNSIGNED_SHORT_5_5_5_1) dst16[idx] = (uint16_t)((v>>1)|(v&1)<<15);
                    else dst16[idx] = (uint16_t)native_pixel(rgba_pixel(p, format, type), t->storage);
                }
            }
        }
        return;
    }
    if (t->storage!=GL2_TEX_ARGB8888) { upload16(c,t,base,x,y,w,h,format,type,bpp,pixels);return; }
    texture_word *dst = (texture_word *)(c->texture_cpu + base);
    const uint8_t *src = pixels;
    uint32_t pitch = (w*bpp + c->unpack_alignment-1) & ~(c->unpack_alignment-1);
    uint32_t first_x = spread(x)<<1;
    if (format==GL_RGBA && type==GL_UNSIGNED_BYTE && src && !((uintptr_t)src&3u)) {
        for (uint32_t j=0;j<h;++j) {
            uint32_t mx=first_x, my=spread(y+j);
            const texture_word *row=(const texture_word *)(src+j*pitch);
            for (uint32_t i=0;i<w;++i) {
                uint32_t v=row[i];
                dst[mx|my]=(v&0xff00ff00u)|((v&255u)<<16)|((v>>16)&255u);
                mx=(mx-0xaaaaaaaau)&0xaaaaaaaau;
            }
        }
        return;
    }
    /* Each format selects a specialized loop once. No per-pixel format branch,
     * function pointer call or generic intermediate RGBA conversion buffer. */
#define WRITE_LOOP(expression) do { \
    for (uint32_t j=0;j<h;++j) { \
        uint32_t mx=first_x, my=spread(y+j); \
        const uint8_t *row=src ? src+j*pitch : 0; \
        for (uint32_t i=0;i<w;++i) { \
            const uint8_t *p=row ? row+i*bpp : 0; \
            uint32_t v=type==GL_UNSIGNED_BYTE ? 0 : packed16(p); (void)v; \
            dst[mx|my]=(expression); \
            mx=(mx-0xaaaaaaaau)&0xaaaaaaaau; \
        } \
    } \
} while (0)
    if (type==GL_UNSIGNED_SHORT_5_6_5) {
        WRITE_LOOP(0xff000000u | unorm5(v>>11)<<16 | unorm6((v>>5)&63u)<<8 | unorm5(v&31u));
    } else if (type==GL_UNSIGNED_SHORT_4_4_4_4) {
        WRITE_LOOP(((v&15u)*17u)<<24 | ((v>>12)*17u)<<16 | (((v>>8)&15u)*17u)<<8 | ((v>>4)&15u)*17u);
    } else if (type==GL_UNSIGNED_SHORT_5_5_5_1) {
        WRITE_LOOP((0u-(v&1u))<<24 | unorm5(v>>11)<<16 | unorm5((v>>6)&31u)<<8 | unorm5((v>>1)&31u));
    } else switch (format) {
    case GL_ALPHA: WRITE_LOOP(0x00ffffffu | (uint32_t)(p?p[0]:0)<<24); break;
    case GL_LUMINANCE: WRITE_LOOP(0xff000000u | (uint32_t)(p?p[0]:0)*0x010101u); break;
    case GL_LUMINANCE_ALPHA: WRITE_LOOP((uint32_t)(p?p[1]:0)<<24 | (uint32_t)(p?p[0]:0)*0x010101u); break;
    case GL_RGB: WRITE_LOOP(0xff000000u | (p?((uint32_t)p[0]<<16 | (uint32_t)p[1]<<8 | p[2]):0)); break;
    default: WRITE_LOOP(p?((uint32_t)p[3]<<24 | (uint32_t)p[0]<<16 | (uint32_t)p[1]<<8 | p[2]):0); break;
    }
#undef WRITE_LOOP
}
static int sync_image(gl2_ctx *c, gl2_texture_obj *t) {
    uint32_t off = slot_offset(c, t);
    ++t->version;   /* every write of the pixels ends here: derived copies go stale */
    if (c->texture_sync && c->texture_sync(c->texture_sync_user, c->texture_cpu + off, c->texture_va + off, defined_bytes(t))) {
        t->defined = 0; terr(c, GL_INVALID_OPERATION); return -1;
    }
    return 0;
}
static int valid_format(uint32_t format) {
    return format==GL_ALPHA || format==GL_RGB || format==GL_RGBA || format==GL_LUMINANCE || format==GL_LUMINANCE_ALPHA;
}
static uint32_t image_format(gl2_ctx *c, int level, uint32_t format, uint32_t type) {
    if (level<0 || (1u<<(unsigned)level)>GL2_MAX_TEXTURE_SIZE) { terr(c, GL_INVALID_VALUE); return 0; }
    if (!valid_format(format)) { terr(c, GL_INVALID_ENUM); return 0; }
    if (type==GL_UNSIGNED_BYTE) return format==GL_RGBA ? 4u : format==GL_RGB ? 3u : format==GL_LUMINANCE_ALPHA ? 2u : 1u;
    if (type!=GL_UNSIGNED_SHORT_5_6_5 && type!=GL_UNSIGNED_SHORT_4_4_4_4 && type!=GL_UNSIGNED_SHORT_5_5_5_1) { terr(c, GL_INVALID_ENUM); return 0; }
    if ((type==GL_UNSIGNED_SHORT_5_6_5 && format!=GL_RGB) || (type!=GL_UNSIGNED_SHORT_5_6_5 && format!=GL_RGBA)) { terr(c, GL_INVALID_OPERATION); return 0; }
    return 2;
}
static int source_range(gl2_ctx *c, uint32_t w, uint32_t h, uint32_t bpp, const void *pixels, uint32_t *bytes) {
    uint32_t pitch=(w*bpp+c->unpack_alignment-1)&~(c->unpack_alignment-1);
    *bytes=h ? (h-1)*pitch+w*bpp : 0;
    if (pixels && (uintptr_t)pixels>UINTPTR_MAX-*bytes) { terr(c, GL_INVALID_VALUE); return -1; }
    return 0;
}
void gl2_texture_npot_scratch(gl2_ctx *c, void *buf, uint32_t bytes) { c->npot_scratch = (uint8_t *)buf; c->npot_scratch_bytes = buf ? bytes : 0; }
static uint32_t pot_up(uint32_t v) { uint32_t p = 8; while (p < v && p < GL2_MAX_TEXTURE_SIZE) p <<= 1; return p; }
/* Resample a w x h source (rows padded to the unpack alignment) to pw x ph, tightly packed.
 * Byte formats are filtered bilinearly (texel centres line up, edges clamp); packed 16-bit
 * formats take the nearest texel. */
static void npot_resample(const uint8_t *src, uint32_t w, uint32_t h, uint32_t pitch, uint32_t bpp, uint32_t type,
                          uint8_t *dst, uint32_t pw, uint32_t ph) {
    for (uint32_t y = 0; y < ph; ++y) {
        uint32_t fy = (uint32_t)(((uint64_t)(2u * y + 1u) * h * 256u) / (2u * ph));   /* source y * 256, + 0.5 texel */
        fy = fy >= 128u ? fy - 128u : 0u;
        uint32_t y0 = fy >> 8, wy = fy & 255u, y1 = y0 + 1u < h ? y0 + 1u : y0;
        if (y0 >= h) { y0 = y1 = h - 1u; wy = 0; }
        for (uint32_t x = 0; x < pw; ++x) {
            uint32_t fx = (uint32_t)(((uint64_t)(2u * x + 1u) * w * 256u) / (2u * pw));
            fx = fx >= 128u ? fx - 128u : 0u;
            uint32_t x0 = fx >> 8, wx = fx & 255u, x1 = x0 + 1u < w ? x0 + 1u : x0;
            if (x0 >= w) { x0 = x1 = w - 1u; wx = 0; }
            uint8_t *d = dst + ((uint32_t)y * pw + x) * bpp;
            if (type != GL_UNSIGNED_BYTE) {
                const uint8_t *s0 = src + (uint32_t)(wy < 128u ? y0 : y1) * pitch + (uint32_t)(wx < 128u ? x0 : x1) * bpp;
                for (uint32_t k = 0; k < bpp; ++k) d[k] = s0[k];
                continue;
            }
            const uint8_t *a = src + (uint32_t)y0 * pitch + (uint32_t)x0 * bpp, *b = src + (uint32_t)y0 * pitch + (uint32_t)x1 * bpp;
            const uint8_t *cc = src + (uint32_t)y1 * pitch + (uint32_t)x0 * bpp, *dd = src + (uint32_t)y1 * pitch + (uint32_t)x1 * bpp;
            for (uint32_t k = 0; k < bpp; ++k) {
                uint32_t top = a[k] * (256u - wx) + b[k] * wx, bot = cc[k] * (256u - wx) + dd[k] * wx;
                d[k] = (uint8_t)((top * (256u - wy) + bot * wy + 32768u) >> 16);
            }
        }
    }
}
void glTexImage2D(gl2_ctx *c, uint32_t target, int level, int internalformat, int w, int h, int border, uint32_t format, uint32_t type, const void *pixels) {
    gl2_texture_obj *t=bound(c,target); if (!t) return;
    if (!valid_format((uint32_t)internalformat)) { terr(c, GL_INVALID_VALUE); return; }
    uint32_t bpp=image_format(c,level,format,type); if (!bpp) return;
    if ((uint32_t)internalformat!=format) { terr(c, GL_INVALID_OPERATION); return; }
    if (border || !c->texture_cpu) { terr(c, border ? GL_INVALID_VALUE : GL_INVALID_OPERATION); return; }
    uint32_t bytes;
    if (source_range(c,(uint32_t)w,(uint32_t)h,bpp,pixels,&bytes)) return;
    if (level == 0) tex_fresh_storage(c,t);
    if (tex_write_blocked(c,t)) { terr(c, GL_INVALID_OPERATION); return; }
    if (level == 0 && w > 0 && h > 0 && (((uint32_t)w & ((uint32_t)w - 1u)) || ((uint32_t)h & ((uint32_t)h - 1u)) ||
                                       w > GL2_MAX_TEXTURE_SIZE || h > GL2_MAX_TEXTURE_SIZE) && !(w <= 4 && w == h)) {
        /* NPOT (or oversized): resample to a power of two the MBX can sample */
        uint32_t pw = pot_up((uint32_t)w), ph = pot_up((uint32_t)h), need = pw * ph * bpp;
        if (!c->npot_scratch || need > c->npot_scratch_bytes) { terr(c, GL_INVALID_VALUE); return; }
        if (pixels) {
            uint32_t pitch = ((uint32_t)w * bpp + c->unpack_alignment - 1u) & ~(c->unpack_alignment - 1u);
            npot_resample((const uint8_t *)pixels, (uint32_t)w, (uint32_t)h, pitch, bpp, type, c->npot_scratch, pw, ph);
            pixels = c->npot_scratch;
        }
        w = (int)pw; h = (int)ph; bytes = need;
        if (c->unpack_alignment > 1u && (pw * bpp) % c->unpack_alignment) { terr(c, GL_INVALID_VALUE); return; }
    }
    if (level == 0) {
        uint8_t up[8 * 8 * 4];
        if ((w == 1 || w == 2 || w == 4) && w == h) {
            uint32_t pitch = (uint32_t)w * bpp;
            const uint8_t *src = (const uint8_t *)pixels;
            for (uint32_t y = 0; y < 8u; ++y) {
                for (uint32_t x = 0; x < 8u; ++x) {
                    const uint8_t *sp = src + (y & ((uint32_t)h - 1u)) * pitch + (x & ((uint32_t)w - 1u)) * bpp;
                    uint8_t *dp = up + (y * 8u + x) * bpp;
                    for (uint32_t k = 0; k < bpp; ++k) dp[k] = src ? sp[k] : 0;
                }
            }
            w = 8; h = 8; pixels = up;
            bytes = 8u * 8u * bpp;
        }
        if (w<8 || w>GL2_MAX_TEXTURE_SIZE || h<8 || h>GL2_MAX_TEXTURE_SIZE || (w&(w-1)) || (h&(h-1))) { terr(c, GL_INVALID_VALUE); return; }
        gl2_invalidate_state_cache(c);
        uint32_t storage=storage_for(format,type);
        uint32_t out_bytes=(uint32_t)w*(uint32_t)h*storage_bytes(storage);
        if (tex_reserve(c,t,(uint32_t)w*(uint32_t)h*storage_bytes(storage))) { terr(c, GL_OUT_OF_MEMORY); return; }   /* level 0; tex_grow adds mips */
        uint32_t base=slot_offset(c,t);
        pixels=stage_alias(c,t,base,pixels,bytes,out_bytes);
        t->width=(uint32_t)w; t->height=(uint32_t)h; t->size=(uint32_t)(w>h?w:h);
        t->log2w=0; while ((1u<<t->log2w)<t->width) ++t->log2w;
        t->log2h=0; while ((1u<<t->log2h)<t->height) ++t->log2h;
        t->log2size=t->log2w>t->log2h?t->log2w:t->log2h;
        t->format=format; t->storage=storage; t->level_mask=1; t->mip_complete=0;
        t->defined=0;
        upload(c,t,0,base,0,0,(uint32_t)w,(uint32_t)h,format,type,bpp,pixels);
        if (!sync_image(c,t)) t->defined=1;
        return;
    }
    if (!t->defined || level > (int)t->log2size) { terr(c, GL_INVALID_VALUE); return; }
    uint32_t ew=level_w(t,(uint32_t)level), eh=level_h(t,(uint32_t)level);
    if (!ew || !eh || w != (int)ew || h != (int)eh) { terr(c, GL_INVALID_VALUE); return; }
    if (storage_for(format,type) != t->storage) { terr(c, GL_INVALID_OPERATION); return; }
    if (tex_write_blocked(c,t)) { terr(c, GL_INVALID_OPERATION); return; }
    if (tex_grow(c,t)) { terr(c, GL_OUT_OF_MEMORY); return; }
    gl2_invalidate_state_cache(c);
    uint32_t base=slot_offset(c,t)+level_offset(t,(uint32_t)level);
    pixels=stage_alias(c,t,base,pixels,bytes,level_bytes(t,(uint32_t)level));
    upload(c,t,(uint32_t)level,base,0,0,(uint32_t)w,(uint32_t)h,format,type,bpp,pixels);
    t->level_mask |= 1u<<level;
    uint32_t all=(1u<<(t->log2size+1))-1u;
    t->mip_complete=(t->level_mask&all)==all;
    (void)sync_image(c,t);
}
void glCompressedTexImage2D(gl2_ctx *c, uint32_t target, int level, uint32_t internalformat, int w, int h, int border, int imageSize, const void *data) {
    gl2_texture_obj *t=bound(c,target); if (!t) return;
    if (internalformat!=GL_COMPRESSED_RGB_PVRTC_4BPPV1_IMG && internalformat!=GL_COMPRESSED_RGBA_PVRTC_4BPPV1_IMG) { terr(c, GL_INVALID_ENUM); return; }
    if (level<0 || w<1 || h<1 || border || imageSize<0 || !data) { terr(c, (!data||imageSize<0)?GL_INVALID_OPERATION:GL_INVALID_VALUE); return; }
    if (level == 0) tex_fresh_storage(c,t);
    if (!c->texture_cpu || (tex_write_blocked(c,t))) { terr(c, GL_INVALID_OPERATION); return; }
    uint32_t storage = (internalformat==GL_COMPRESSED_RGB_PVRTC_4BPPV1_IMG) ? GL2_TEX_PVRTC4_RGB : GL2_TEX_PVRTC4_RGBA;
    uint32_t bw=(uint32_t)w<8u?8u:(uint32_t)w, bh=(uint32_t)h<8u?8u:(uint32_t)h;
    uint32_t expected_bytes=(bw*bh)>>1;
    if ((uint32_t)imageSize != expected_bytes) { terr(c, GL_INVALID_VALUE); return; }
    if (level == 0) {
        if (w<8 || w>GL2_MAX_TEXTURE_SIZE || w!=h || (w&(w-1))) { terr(c, GL_INVALID_VALUE); return; }
        gl2_invalidate_state_cache(c);
        if (tex_reserve(c,t,expected_bytes)) { terr(c, GL_OUT_OF_MEMORY); return; }   /* level 0; tex_grow adds mips */
        uint32_t base=slot_offset(c,t);
        data=stage_alias(c,t,base,data,expected_bytes,expected_bytes);
        t->width=t->height=t->size=(uint32_t)w; t->log2size=0; t->format=internalformat; t->storage=storage; t->level_mask=1; t->mip_complete=0;
        while ((1u<<t->log2size)<t->size) ++t->log2size;
        t->log2w=t->log2h=t->log2size;
        t->defined=0;
        uint8_t *dst=c->texture_cpu+base; const uint8_t *src=(const uint8_t *)data;
        for (uint32_t i=0;i<expected_bytes;++i) dst[i]=src[i];
        if (!sync_image(c,t)) t->defined=1;
        return;
    }
    if (!t->defined || level > (int)t->log2size) { terr(c, GL_INVALID_VALUE); return; }
    uint32_t expected=t->size>>level;
    if (!expected || w!=(int)expected || h!=(int)expected) { terr(c, GL_INVALID_VALUE); return; }
    if (storage != t->storage) { terr(c, GL_INVALID_OPERATION); return; }
    if (tex_grow(c,t)) { terr(c, GL_OUT_OF_MEMORY); return; }
    gl2_invalidate_state_cache(c);
    uint32_t base=slot_offset(c,t)+level_offset(t,(uint32_t)level);
    data=stage_alias(c,t,base,data,expected_bytes,expected_bytes);
    uint8_t *dst=c->texture_cpu+base; const uint8_t *src=(const uint8_t *)data;
    for (uint32_t i=0;i<expected_bytes;++i) dst[i]=src[i];
    t->level_mask |= 1u<<level;
    uint32_t all=(1u<<(t->log2size+1))-1u;
    t->mip_complete=(t->level_mask&all)==all;
    (void)sync_image(c,t);
}
void glTexSubImage2D(gl2_ctx *c, uint32_t target, int level, int x, int y, int w, int h, uint32_t format, uint32_t type, const void *pixels) {
    gl2_texture_obj *t=bound(c,target); if (!t) return;
    uint32_t bpp=image_format(c,level,format,type); if (!bpp) return;
    if (!t->defined || !c->texture_cpu || format!=t->format || level<0 || level>(int)t->log2size || !(t->level_mask&(1u<<level))) { terr(c, GL_INVALID_OPERATION); return; }
    uint32_t lw=level_w(t,(uint32_t)level), lh=level_h(t,(uint32_t)level);
    if (x<0 || y<0 || w<0 || h<0 || (uint32_t)x>lw || (uint32_t)y>lh ||
        (uint32_t)w>lw-(uint32_t)x || (uint32_t)h>lh-(uint32_t)y || (w && h && !pixels)) { terr(c, GL_INVALID_VALUE); return; }
    if (!w || !h) return;
    uint32_t bytes;
    if (source_range(c,(uint32_t)w,(uint32_t)h,bpp,pixels,&bytes)) return;
    if (tex_write_blocked(c,t)) { terr(c, GL_INVALID_OPERATION); return; }
    gl2_invalidate_state_cache(c);
    uint32_t base=slot_offset(c,t)+level_offset(t,(uint32_t)level);
    pixels=stage_alias(c,t,base,pixels,bytes,level_bytes(t,(uint32_t)level));
    upload(c,t,(uint32_t)level,base,(uint32_t)x,(uint32_t)y,(uint32_t)w,(uint32_t)h,format,type,bpp,pixels);
    (void)sync_image(c,t);
}
void glGenerateMipmap(gl2_ctx *c, uint32_t target) {
    gl2_texture_obj *t=bound(c,target); if (!t) return;
    if (!t->defined || (t->storage&(GL2_TEX_PVRTC4_RGB|GL2_TEX_PVRTC4_RGBA))) { terr(c, GL_INVALID_OPERATION); return; }
    if (tex_write_blocked(c,t)) { terr(c, GL_INVALID_OPERATION); return; }
    if (tex_grow(c,t)) { terr(c, GL_OUT_OF_MEMORY); return; }
    gl2_invalidate_state_cache(c); gl2_soft_cache_flush();
    uint32_t slot=slot_offset(c,t);
    for (uint32_t level=1; level<=t->log2size; ++level) {
        /* each level has its own (possibly rectangular) size and twiddle */
        uint32_t slw=level_log2(t->log2w,level-1),slh=level_log2(t->log2h,level-1),dlw=level_log2(t->log2w,level),dlh=level_log2(t->log2h,level);
        uint32_t dw=1u<<dlw,dh=1u<<dlh,sw=1u<<slw,shh=1u<<slh;
        uint32_t src=slot+level_offset(t,level-1), dst=slot+level_offset(t,level);
        for (uint32_t y=0;y<dh;++y) for (uint32_t x=0;x<dw;++x) {
            uint32_t rgba[4]; uint32_t sum[4]={0,0,0,0};
            for (uint32_t sy=0;sy<2;++sy) for (uint32_t sx=0;sx<2;++sx) {
                uint32_t qx=x*2+sx,qy=y*2+sy;if(qx>=sw)qx=sw-1u;if(qy>=shh)qy=shh-1u;
                uint32_t ix=rect_morton(slw,slh,qx,qy);
                uint32_t v;
                if (t->storage==GL2_TEX_ARGB8888) v=((const uint32_t *)(c->texture_cpu+src))[ix];
                else v=((const texture_half *)(c->texture_cpu+src))[ix];
                rgba[0]=t->storage==GL2_TEX_ARGB8888?v:native_to_rgba(v,t->storage);
                rgba[1]=rgba[2]=rgba[3]=0;
                sum[0]+=rgba[0]>>16&255; sum[1]+=rgba[0]>>8&255; sum[2]+=rgba[0]&255; sum[3]+=rgba[0]>>24;
            }
            uint32_t r=(sum[0]+2)>>2,g=(sum[1]+2)>>2,b=(sum[2]+2)>>2,a=(sum[3]+2)>>2;
            uint32_t oix=rect_morton(dlw,dlh,x,y);
            if (t->storage==GL2_TEX_ARGB8888) ((uint32_t *)(c->texture_cpu+dst))[oix]=(a<<24)|(r<<16)|(g<<8)|b;
            else ((texture_half *)(c->texture_cpu+dst))[oix]=(uint16_t)native_pixel((a<<24)|(r<<16)|(g<<8)|b,t->storage);
        }
        t->level_mask |= 1u<<level;
    }
    t->mip_complete=1;
    (void)sync_image(c,t);
}
int gl2_resolve_texture_units(gl2_ctx *c, uint32_t layers, uint32_t samplers, const uint8_t units[2]) {
    if (!samplers) return 0;
    if (layers > 2 || samplers > 2 || !units) { terr(c, GL_INVALID_OPERATION); return -1; }
    gl2_tex resolved[2] = {c->tex[0], c->tex[1]};
    for (uint32_t layer = 0; layer < layers; ++layer) {
        uint32_t unit = units[samplers == 1 ? 0 : layer];
        if (unit >= 2) { terr(c, GL_INVALID_OPERATION); return -1; }
        if (!c->texture_managed[unit]) { resolved[layer] = c->raw_unit_tex[unit]; continue; }
        gl2_texture_obj *t = named(c, c->texture_binding[unit]);
        if (!t || !t->used || !t->defined) { terr(c, GL_INVALID_OPERATION); return -1; }
        if (!c->soft_target) { t->gpu_ref = 1; c->texture_gpu_refs = 1; }
        uint32_t mf=t->min_filter,gf=t->mag_filter;
        int mip = mf>=GL_NEAREST_MIPMAP_NEAREST && mf<=GL_LINEAR_MIPMAP_LINEAR;
        uint32_t linear=0,mipflag=0;
        if (mip) {
            if (!t->mip_complete) { terr(c, GL_INVALID_OPERATION); return -1; }
            int base_linear = mf==GL_LINEAR_MIPMAP_NEAREST || mf==GL_LINEAR_MIPMAP_LINEAR;
            if (gf != (base_linear ? GL_LINEAR : GL_NEAREST)) { terr(c, GL_INVALID_OPERATION); return -1; }
            linear = base_linear ? GL2_TEX_LINEAR : 0;
            mipflag = (mf==GL_NEAREST_MIPMAP_NEAREST || mf==GL_LINEAR_MIPMAP_NEAREST) ? GL2_TEX_MIP_NEAREST : GL2_TEX_MIP_LINEAR;
        } else {
            if ((mf != GL_NEAREST && mf != GL_LINEAR) || gf != mf) { terr(c, GL_INVALID_OPERATION); return -1; }
            linear = mf==GL_LINEAR ? GL2_TEX_LINEAR : 0;
        }
        if ((t->wrap_s != GL_REPEAT && t->wrap_s != GL_CLAMP_TO_EDGE) ||
            (t->wrap_t != GL_REPEAT && t->wrap_t != GL_CLAMP_TO_EDGE)) { terr(c, GL_INVALID_OPERATION); return -1; }
        resolved[layer].va = c->texture_va + slot_offset(c, t);
        resolved[layer].log2size = (t->log2w == t->log2h) ? t->log2w : (t->log2w | (t->log2h << 8));
        resolved[layer].storage=t->storage|linear|mipflag|
            (t->wrap_s==GL_CLAMP_TO_EDGE?GL2_TEX_CLAMP_S:0u)|(t->wrap_t==GL_CLAMP_TO_EDGE?GL2_TEX_CLAMP_T:0u);
    }
    c->tex[0] = resolved[0]; c->tex[1] = resolved[1]; return 0;
}
int gl2_resolve_textures(gl2_ctx *c, uint32_t layers, uint32_t samplers) {
    static const uint8_t implicit[2] = {0,1};
    return gl2_resolve_texture_units(c, layers, samplers, implicit);
}
/* Backend copy from a completed ARGB8888 surface, bottom-left source rectangle.
 * One pass into tiled storage, without a full-image RGBA staging buffer. */
int gl2_texture_copy_argb(gl2_ctx *c,int dx,int dy,int sx,int sy,int w,int h,const uint32_t *surface,uint32_t sw,uint32_t sh,uint32_t stride){
 gl2_texture_obj *t=bound(c,GL_TEXTURE_2D);if(!t)return -1;
 if(!t->defined||!c->texture_cpu||(t->format!=GL_RGBA&&t->format!=GL_RGB)||t->storage!=GL2_TEX_ARGB8888){terr(c,GL_INVALID_OPERATION);return -1;}
 if(dx<0||dy<0||sx<0||sy<0||w<0||h<0||(uint32_t)dx>t->size||(uint32_t)dy>t->size||(uint32_t)w>t->size-(uint32_t)dx||(uint32_t)h>t->size-(uint32_t)dy||(uint32_t)sx>sw||(uint32_t)sy>sh||(uint32_t)w>sw-(uint32_t)sx||(uint32_t)h>sh-(uint32_t)sy||stride<sw){terr(c,GL_INVALID_VALUE);return -1;}
 if(!w||!h)return 0;
 if(!surface||((uintptr_t)surface&3u)||!sh||stride>UINT32_MAX/4/sh){terr(c,GL_INVALID_VALUE);return -1;}
 uintptr_t src=(uintptr_t)surface,dst=(uintptr_t)(c->texture_cpu+slot_offset(c,t));uint32_t bytes=stride*sh*4,output=t->size*t->size*4;
 if(src>UINTPTR_MAX-bytes||(src<dst+output&&dst<src+bytes)){terr(c,GL_INVALID_OPERATION);return -1;}
 if(tex_write_blocked(c,t)){terr(c,GL_INVALID_OPERATION);return -1;}
 gl2_invalidate_state_cache(c);
 texture_word *out=(texture_word *)dst;uint32_t alpha=t->format==GL_RGB?0xff000000u:0;
 if(!((dx|dy|w|h)&1)){
  /* Four contiguous destination words per2x2 tile; reverse source rows while
   * loading. Padded source pitch does not require a staging image. */
  uint32_t first=spread((uint32_t)dx)<<1;
  for(uint32_t y=0;y<(uint32_t)h;y+=2){const uint32_t *r0=surface+(sh-1-(uint32_t)sy-y)*stride+(uint32_t)sx,*r1=r0-stride;uint32_t mx=first,my=spread((uint32_t)dy+y);
   for(uint32_t x=0;x<(uint32_t)w;x+=2){uint32_t index=mx|my;out[index]=r0[x]|alpha;out[index+1]=r1[x]|alpha;out[index+2]=r0[x+1]|alpha;out[index+3]=r1[x+1]|alpha;mx=(mx-0xaaa8u)&0xaaa8u;}
  }
 }else for(uint32_t y=0;y<(uint32_t)h;++y){const uint32_t *row=surface+(sh-1-(uint32_t)sy-y)*stride+(uint32_t)sx;uint32_t mx=spread((uint32_t)dx)<<1,my=spread((uint32_t)dy+y);
  for(uint32_t x=0;x<(uint32_t)w;++x){out[mx|my]=row[x]|alpha;mx=(mx-0xaaaau)&0xaaaau;}
 }
 return sync_image(c,t);
}
/* Store a linear ARGB8888 surface (top-left origin) into a texture object,
 * reversing rows to the texture's bottom-left convention. Used by FBO
 * completion; the destination texture need not be bound. */
int gl2_texture_store_argb(gl2_ctx *c, gl2_texture_obj *t, int dx, int dy, int w, int h, const uint32_t *surface, uint32_t sw, uint32_t sh, uint32_t stride) {
    if (!t || !t->defined || !c->texture_cpu || (t->format != GL_RGBA && t->format != GL_RGB) || t->storage != GL2_TEX_ARGB8888) { terr(c, GL_INVALID_OPERATION); return -1; }
    if (dx < 0 || dy < 0 || w < 0 || h < 0 || (uint32_t)dx > t->size || (uint32_t)dy > t->size ||
        (uint32_t)w > t->size - (uint32_t)dx || (uint32_t)h > t->size - (uint32_t)dy ||
        !sw || !sh || (uint32_t)w > sw || (uint32_t)h > sh || stride < sw || stride > UINT32_MAX / 4 / sh) { terr(c, GL_INVALID_VALUE); return -1; }
    if (!w || !h) return 0;
    if (!surface || ((uintptr_t)surface & 3u)) { terr(c, GL_INVALID_VALUE); return -1; }
    uintptr_t src = (uintptr_t)surface, dst = (uintptr_t)(c->texture_cpu + slot_offset(c, t));
    uint32_t bytes = stride * sh * 4, output = t->size * t->size * 4;
    if (src > UINTPTR_MAX - bytes || (src < dst + output && dst < src + bytes)) { terr(c, GL_INVALID_OPERATION); return -1; }
    if (tex_write_blocked(c,t)) { terr(c, GL_INVALID_OPERATION); return -1; }
    gl2_invalidate_state_cache(c);
    const uintptr_t alias = c->texture_store_flush ? c->texture_store_alias : 0;
    texture_word *out = (texture_word *)(dst + alias); uint32_t alpha = t->format == GL_RGB ? 0xff000000u : 0;
    if (!((dx | dy | w | h) & 1)) {
        uint32_t first = spread((uint32_t)dx) << 1;
        for (uint32_t y = 0; y < (uint32_t)h; y += 2) {
            const uint32_t *r0 = surface + (sh - 1 - y) * stride, *r1 = r0 - stride;
            uint32_t mx = first, my = spread((uint32_t)dy + y);
            for (uint32_t x = 0; x < (uint32_t)w; x += 2) {
                uint32_t index = mx | my;
                out[index] = r0[x] | alpha; out[index + 1] = r1[x] | alpha;
                out[index + 2] = r0[x + 1] | alpha; out[index + 3] = r1[x + 1] | alpha;
                mx = (mx - 0xaaa8u) & 0xaaa8u;
            }
        }
    } else for (uint32_t y = 0; y < (uint32_t)h; ++y) {
        const uint32_t *row = surface + (sh - 1 - y) * stride;
        uint32_t mx = spread((uint32_t)dx) << 1, my = spread((uint32_t)dy + y);
        for (uint32_t x = 0; x < (uint32_t)w; ++x) { out[mx | my] = row[x] | alpha; mx = (mx - 0xaaaau) & 0xaaaau; }
    }
    if (alias) c->texture_store_flush(out, output);
#ifdef GL2_NANO_FBO_DEBUG
    { extern uint32_t gl2_nano_fdbg[8]; uint32_t s = 0; const volatile uint32_t *q = (const volatile uint32_t *)dst; for (uint32_t i = 0; i < output / 4; ++i) s += q[i] & 0xffffffu; gl2_nano_fdbg[7] = s; }
#endif
    return sync_image(c, t);
}

/* ---- derived channel textures (multi-pass channel factors, gl2fmp.inc) --------------------------
 * A copy of texture `name` with channel ch (0 r, 1 g, 2 b) in all four channels, same size, storage
 * and mip chain. Every texel transforms on its own, so the twiddled layout needs no decoding. */
static uint32_t derive_texel(uint32_t v, uint32_t storage, uint32_t ch) {
    uint32_t rgba = storage == GL2_TEX_ARGB8888 ? v : native_to_rgba(v, storage);
    uint32_t x;
    if ((ch & 255u) == 3u)   /* weighted r + g + b, weights in 1/255 (bytes 1..3 of ch) */
        x = ((ch >> 8 & 255u) * (rgba >> 16 & 255u) + (ch >> 16 & 255u) * (rgba >> 8 & 255u) + (ch >> 24) * (rgba & 255u) + 127u) / 255u;
    else x = rgba >> (16u - 8u * ch) & 255u;
    if (x > 255u) x = 255u;
    uint32_t out = x << 24 | x << 16 | x << 8 | x;
    return storage == GL2_TEX_ARGB8888 ? out : native_pixel(out, storage == GL2_TEX_RGB565 ? GL2_TEX_ARGB4444 : storage);
}
/* Texture memory in use (blocks held, retired ones included), of that the channel copies, and the
 * largest free run: for an app's periodic report. */
void gl2_texture_stats(gl2_ctx *c, uint32_t *used, uint32_t *derived, uint32_t *largest_free) {
    uint32_t u = 0, best = 0, off;
    for (uint32_t i = 0; i < GL2_MAX_TEXTURES; ++i) if (arena_held(&c->textures[i])) u += c->textures[i].arena_bytes;
    for (uint32_t i = 0; i < arena_nretired; ++i) u += arena_retired[i].bytes;
    for (uint32_t step = GL2_TEXTURE_ARENA_BYTES; step >= 4096u; step /= 2u)   /* largest power-of-two run that fits */
        if (!arena_find(c, 0, step, &off)) { best = step; break; }
    if (used) *used = u;
    if (derived) *derived = derived_total(c);
    if (largest_free) *largest_free = best;
}
/* Texture arena map for diagnostics: one line per block in use (and retired blocks). */
void gl2_texture_report(gl2_ctx *c, void (*line)(const char *)) {
    static const char hex[] = "0123456789abcdef";
    char b[96];
    for (uint32_t i = 0; i < GL2_MAX_TEXTURES + arena_nretired; ++i) {
        uint32_t v[7];
        if (i < GL2_MAX_TEXTURES) {
            const gl2_texture_obj *o = &c->textures[i]; if (!o->arena_bytes) continue;
            v[0] = o->name; v[1] = o->arena_off; v[2] = o->arena_bytes; v[3] = o->width; v[4] = o->height; v[5] = o->storage; v[6] = o->reserved | o->defined << 1 | (o->gpu_ref ? 4u : 0u);
        } else { v[0] = 0xffffffffu; v[1] = arena_retired[i - GL2_MAX_TEXTURES].off; v[2] = arena_retired[i - GL2_MAX_TEXTURES].bytes; v[3] = v[4] = v[5] = 0; v[6] = 8; }
        uint32_t k = 0;
        for (uint32_t f = 0; f < 7; ++f) { for (int s = 28; s >= 0; s -= 4) b[k++] = hex[v[f] >> s & 15u]; b[k++] = ' '; }
        b[k] = 0; line(b);
    }
}
extern uint32_t (*gl2_prof_clock)(void);
uint32_t gl2_derived_builds, gl2_derived_us;   /* copies made; microseconds converting them (with gl2_prof_clock) */   /* channel copies made (each converts a whole texture on the CPU) */
uint32_t gl2_texture_derived(gl2_ctx *c, uint32_t name, uint32_t ch) {
    gl2_texture_obj *t = named(c, name);
    if (!t || !t->defined || ((ch & 255u) != 3u && ch > 2u) || (t->storage & (GL2_TEX_PVRTC4_RGB | GL2_TEX_PVRTC4_RGBA))) return 0;
    uint32_t slot = 0, empty = 0;
    for (uint32_t i = 0; i < GL2_DERIVED_SLOTS; ++i) {
        if (c->derived[i].src == name && c->derived[i].ch == ch) {
            gl2_texture_obj *d = named(c, c->derived[i].name);
            c->derived[i].last = ++c->derived_clock;
            if (d && d->defined && c->derived[i].version == t->version) return c->derived[i].name;
            slot = i; goto build;
        }
        if (!c->derived[i].src) { slot = i; empty = 1; }
    }
    if (!empty)   /* table full: the least recently used copy goes */
        for (uint32_t i = 1; i < GL2_DERIVED_SLOTS; ++i) if (c->derived[i].last < c->derived[slot].last) slot = i;
build:;
    uint32_t dn = c->derived[slot].name;
    gl2_texture_obj *d = dn ? named(c, dn) : 0;
    if (!d) { glGenTextures(c, 1, &dn); d = named(c, dn); if (!d) { c->err_aux = 0xd1; return 0; } }
    /* 565 has no alpha: its copy is 4444 */
    uint32_t storage = t->storage == GL2_TEX_RGB565 ? GL2_TEX_ARGB4444 : t->storage;
    /* the old copy may still be read by queued GPU work: new storage for the new one (the old
     * block stays in use until the GPU is idle) */
    d->defined = 0;
    {   /* within the budget: this slot's old copy (if counted) is being replaced */
        uint32_t own = c->derived[slot].src ? d->arena_bytes : 0;
        while (derived_total(c) - own + t->arena_bytes > GL2_DERIVED_BUDGET && derived_drop(c, (int)slot)) {}
    }
    tex_fresh_storage(c, d);
    if (tex_write_blocked(c, d)) { c->err_aux = 0xd2; return 0; }   /* err_aux: why a channel copy failed */
    if (tex_reserve(c, d, t->arena_bytes)) { c->err_aux = 0xd3u | (t->arena_bytes >> 10) << 8 | (c->texture_arena_used >> 16) << 20; return 0; }   /* KB wanted, 64 KB used */
    d->width = t->width; d->height = t->height; d->size = t->size;
    d->log2w = t->log2w; d->log2h = t->log2h; d->log2size = t->log2size;
    d->format = GL_RGBA; d->storage = storage; d->level_mask = t->level_mask; d->mip_complete = t->mip_complete;
    d->min_filter = t->min_filter; d->mag_filter = t->mag_filter; d->wrap_s = t->wrap_s; d->wrap_t = t->wrap_t;
    const uint32_t bytes = storage_bytes(storage), n = t->arena_bytes / bytes;
    const uint8_t *src = c->texture_cpu + slot_offset(c, t);
    uint8_t *dst = c->texture_cpu + slot_offset(c, d);
    if (t->storage == GL2_TEX_ARGB4444) {
        /* 16-bit fast path, same values as derive_texel without its per-texel divisions (the
         * Cortex-A5 divides in software: a 1024x1024 copy took a second): a channel is its
         * nibble in all four, the weighted sum comes from a table over r, g, b nibbles */
        static uint16_t lut[4096]; static uint32_t lut_ch = 0xffffffffu;
        if ((ch & 255u) == 3u && lut_ch != ch) {
            for (uint32_t k = 0; k < 4096u; ++k) lut[k] = (uint16_t)(derive_texel(0xf000u | k, GL2_TEX_ARGB4444, ch));
            lut_ch = ch;
        }
        /* texture memory is uncached (Strongly-ordered): two texels per 32-bit access, half the bus
         * transactions of halfword loads and stores (arena blocks are 128-byte aligned, n is even) */
        const texture_word *sp = (const texture_word *)src; texture_word *dp = (texture_word *)dst;
        const uint32_t nw = n / 2u;
        uint32_t t0 = gl2_prof_clock ? gl2_prof_clock() : 0;
        if ((ch & 255u) == 3u) for (uint32_t i = 0; i < nw; ++i) { uint32_t v = sp[i]; dp[i] = lut[v & 0xfffu] | (uint32_t)lut[v >> 16 & 0xfffu] << 16; }
        else { uint32_t sh = 8u - 4u * ch; for (uint32_t i = 0; i < nw; ++i) { uint32_t v = sp[i]; dp[i] = (v >> sh & 15u) * 0x1111u | ((v >> (16u + sh) & 15u) * 0x1111u) << 16; } }
        if (gl2_prof_clock) gl2_derived_us += gl2_prof_clock() - t0;
    } else
    for (uint32_t i = 0; i < n; ++i) {
        if (bytes == 4u) ((texture_word *)dst)[i] = derive_texel(((const texture_word *)src)[i], t->storage, ch);
        else ((texture_half *)dst)[i] = (uint16_t)derive_texel(((const texture_half *)src)[i], t->storage, ch);
    }
    d->defined = 0; d->used = 1;
    if (sync_image(c, d)) { c->err_aux = 0xd4; return 0; }
    d->defined = 1;
    c->derived[slot].src = name; c->derived[slot].ch = ch; c->derived[slot].version = t->version; c->derived[slot].name = dn; c->derived[slot].last = ++c->derived_clock;
    ++gl2_derived_builds;
    return dn;
}
