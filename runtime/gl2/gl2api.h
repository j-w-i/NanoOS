/* gl2api: on-device GLES 2.0-style object layer (freestanding C, no malloc, fixed object pools).
 * Vertex shaders compile on-device (gl2vsc). Fragment shaders first consult an exact-source precompiled cache;
 * uncached straight-line expressions can compile on-device through an exact one-combiner/one-sampler lowering.
 * The same frontend emits a bounded float executable. The native backend selects a float triangle frame for
 * precision-sensitive uncached shaders; direct texture transfer retains the GPU. This is a subset, not full GLSL/GLES2.
 * Unsupported frontend syntax still fails with an info log. GPU-only cached shaders cannot join an active float frame.
 * Draws build a TA segment (gl2rt) and hand it to the submit callback. Typed client/buffer vertex arrays and byte/ushort indexed draws
 * are supported. Buffers are CPU-resident; bounded texture objects convert ES2 byte/packed formats into a caller-supplied GPU-mapped arena.
 * Managed textures support base-level square POT byte/packed ES2 formats, matched NEAREST/LINEAR min+mag and REPEAT; mixed filters, mipmaps and other wraps fail explicitly.
 * Cached sampler names have glUniform1i locations and default to unit0. Up to two units can be selected without changing shader code.
 * Varying names/widths/physical slots must match; unsupported coordinate expressions/layouts are rejected by the host cache tool.
 * NULL BufferData zero-initializes bounded storage. Disabled attributes use GLES (0,0,0,1).
 * Shader source is copied into bounded context-owned storage, including multi-string source updates.
 * A successful link snapshots the executable; attached shader edits and failed relinks do not replace a current executable.
 * Compiled shader cache entries are borrowed until link; linked plans/names/alpha are copied into program-owned storage.
 * Keep cache entries alive and unchanged while compiled shader objects reference them. Each context must have
 * its own program array and segment buffer. Calls must be serialized: compiler and draw scratch storage is not reentrant/thread-safe. */
#ifndef GL2API_H
#define GL2API_H
#include <stdint.h>
#include "gl2rt.h"
#include "gl2vsc.h"
#include "gl2soft.h"
#define GL_NO_ERROR 0
#define GL_INVALID_ENUM 0x500
#define GL_INVALID_VALUE 0x501
#define GL_INVALID_OPERATION 0x502
#define GL_OUT_OF_MEMORY 0x505
#define GL_BYTE 0x1400
#define GL_SHORT 0x1402
#define GL_FIXED 0x140C
#define GL_FLOAT 0x1406
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNSIGNED_SHORT 0x1403
#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_BUFFER_SIZE 0x8764
#define GL_BUFFER_USAGE 0x8765
#define GL_STREAM_DRAW 0x88E0
#define GL_STATIC_DRAW 0x88E4
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE0 0x84C0
#define GL_TEXTURE1 0x84C1
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_NEAREST 0x2600
#define GL_LINEAR 0x2601
#define GL_NEAREST_MIPMAP_NEAREST 0x2700
#define GL_LINEAR_MIPMAP_NEAREST 0x2701
#define GL_NEAREST_MIPMAP_LINEAR 0x2702
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#define GL_REPEAT 0x2901
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_MIRRORED_REPEAT 0x8370
#define GL_ALPHA 0x1906
#define GL_RGB 0x1907
#define GL_RGBA 0x1908
#define GL_LUMINANCE 0x1909
#define GL_LUMINANCE_ALPHA 0x190A
#define GL_UNSIGNED_SHORT_4_4_4_4 0x8033
#define GL_UNSIGNED_SHORT_5_5_5_1 0x8034
#define GL_COMPRESSED_RGB_PVRTC_4BPPV1_IMG 0x8C00
#define GL_COMPRESSED_RGBA_PVRTC_4BPPV1_IMG 0x8C02
#define GL_UNSIGNED_SHORT_5_6_5 0x8363
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_EXTENSIONS 0x1F03
#define GL_SHADING_LANGUAGE_VERSION 0x8B8C
#define GL_MAX_TEXTURE_SIZE 0x0D33
#define GL_MAX_VIEWPORT_DIMS 0x0D3A
#define GL_SUBPIXEL_BITS 0x0D50
#define GL_RED_BITS 0x0D52
#define GL_GREEN_BITS 0x0D53
#define GL_BLUE_BITS 0x0D54
#define GL_ALPHA_BITS 0x0D55
#define GL_DEPTH_BITS 0x0D56
#define GL_STENCIL_BITS 0x0D57
#define GL_MAX_VERTEX_ATTRIBS 0x8869
#define GL_MAX_VERTEX_UNIFORM_VECTORS 0x8DFB
#define GL_MAX_VARYING_VECTORS 0x8DFC
#define GL_MAX_FRAGMENT_UNIFORM_VECTORS 0x8DFD
#define GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS 0x8B4D
#define GL_MAX_TEXTURE_IMAGE_UNITS 0x8872
#define GL_MAX_CUBE_MAP_TEXTURE_SIZE 0x851C
#define GL_MAX_RENDERBUFFER_SIZE 0x84E8
#define GL_VIEWPORT 0x0BA2
#define GL_ACTIVE_TEXTURE 0x84E0
#define GL_CURRENT_PROGRAM 0x8B8D
#define GL_ARRAY_BUFFER_BINDING 0x8894
#define GL_ELEMENT_ARRAY_BUFFER_BINDING 0x8895
#define GL_TEXTURE_BINDING_2D 0x8069
#define GL_BLEND 0x0BE2
#define GL_DEPTH_TEST 0x0B71
#define GL_CULL_FACE_MODE 0x0B45
#define GL_FRONT_FACE 0x0B46
#define GL_DEPTH_FUNC 0x0B74
#define GL_DEPTH_WRITEMASK 0x0B72
#define GL_VALIDATE_STATUS 0x8B83
#define GL_TEXTURE 0x1702
#define GL_FRAMEBUFFER 0x8D40
#define GL_RENDERBUFFER 0x8D41
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_DEPTH_ATTACHMENT 0x8D00
#define GL_STENCIL_ATTACHMENT 0x8D20
#define GL_DEPTH_STENCIL_ATTACHMENT 0x821A
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT 0x8CD6
#define GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT 0x8CD7
#define GL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS 0x8CD9
#define GL_FRAMEBUFFER_UNSUPPORTED 0x8CDD
#define GL_INVALID_FRAMEBUFFER_OPERATION 0x0506
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#define GL_RENDERBUFFER_BINDING 0x8CA7
#define GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE 0x8CD0
#define GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME 0x8CD1
#define GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL 0x8CD2
#define GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE 0x8CD3
#define GL_RENDERBUFFER_WIDTH 0x8D42
#define GL_RENDERBUFFER_HEIGHT 0x8D43
#define GL_RENDERBUFFER_INTERNAL_FORMAT 0x8D44
#define GL_RGBA4 0x8056
#define GL_RGB5_A1 0x8057
#define GL_RGB565 0x8D62
#define GL_DEPTH_COMPONENT16 0x81A5
#define GL_STENCIL_INDEX8 0x8D48
#define GL_NONE 0
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_DEPTH_BUFFER_BIT 0x0100
#define GL_STENCIL_BUFFER_BIT 0x0400
#define GL_SCISSOR_TEST 0x0C11
#define GL_SCISSOR_BOX 0x0C10
#define GL_COLOR_WRITEMASK 0x0C23
#define GL_COLOR_CLEAR_VALUE 0x0C22
#define GL_DEPTH_CLEAR_VALUE 0x0B73
#define GL_STENCIL_CLEAR_VALUE 0x0B91
#define GL_PACK_ALIGNMENT 0x0D05
#define GL2_MAX_FRAMEBUFFERS 4
#define GL2_MAX_RENDERBUFFERS 4
#define GL_LOW_FLOAT 0x8DF0
#define GL_MEDIUM_FLOAT 0x8DF1
#define GL_HIGH_FLOAT 0x8DF2
#define GL_LOW_INT 0x8DF3
#define GL_MEDIUM_INT 0x8DF4
#define GL_HIGH_INT 0x8DF5
#ifndef GL2_MAX_TEXTURES
#define GL2_MAX_TEXTURES 8
#endif
#ifndef GL2_MAX_SHADERS
#define GL2_MAX_SHADERS 8
#endif
#ifndef GL2_MAX_PROGRAMS
#define GL2_MAX_PROGRAMS 4
#endif
#ifndef GL2_MAX_TEXTURE_SIZE
#define GL2_MAX_TEXTURE_SIZE 64
#endif
/* Channel copies of textures the multi-pass path keeps (gl2_texture_derived): two per font atlas
 * for a two-colour text shader. */
#ifndef GL2_DERIVED_SLOTS
#define GL2_DERIVED_SLOTS 8u
#endif
/* Texture memory the copies may hold together: the least recently used go first (they are
 * rebuilt when needed again). A texture that does not fit drops them all and retries. */
#ifndef GL2_DERIVED_BUDGET
#define GL2_DERIVED_BUDGET (GL2_TEXTURE_ARENA_BYTES / 4u)
#endif
/* Vertex attribute locations an application may use (GLES 2.0 requires at least 8). A program
 * still reads at most 5 attributes: the vertex compiler maps them onto the MBX's 5 vertex slots
 * (position, normal, colour, uv0, uv1) and attr_bind[slot] names the location feeding each. */
#ifndef GL2_MAX_VERTEX_ATTRIBS
#define GL2_MAX_VERTEX_ATTRIBS 8u
#endif
#ifndef GL2_MAX_FBO_SIZE
#define GL2_MAX_FBO_SIZE GL2_MAX_TEXTURE_SIZE
#endif
/* CPU scratch for FBO renders that fall back to the software rasteriser, and for glCopyTex*.
 * FBOs larger than this draw on the GPU only (egl_nano's native FBO path); 3 * size^2 * 4 bytes. */
#ifndef GL2_FBO_SOFT_SIZE
#define GL2_FBO_SOFT_SIZE GL2_MAX_FBO_SIZE
#endif
#ifndef GL2_TEXTURE_SLOT_BYTES
#define GL2_TEXTURE_SLOT_BYTES 24576u /* level0 16KiB + full twiddled mip chain */
#endif
#ifndef GL2_TEXTURE_ARENA_BYTES /* textures are allocated from the arena by size; the default keeps the old total */
#define GL2_TEXTURE_ARENA_BYTES (GL2_MAX_TEXTURES * GL2_TEXTURE_SLOT_BYTES)
#endif
#define GL2_FRAGMENT_UNIFORM_BASE (GL2_MAX_UNI+2)
#ifndef GL2_MAX_BUFFERS
#define GL2_MAX_BUFFERS 8
#endif
#ifndef GL2_BUFFER_BYTES
#define GL2_BUFFER_BYTES 16384
#endif
#define GL2_MAX_HEADER_WORDS 1184u
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_SHADER_TYPE 0x8B4F
#define GL_DELETE_STATUS 0x8B80
#define GL_INFO_LOG_LENGTH 0x8B84
#define GL_ATTACHED_SHADERS 0x8B85
#define GL_SHADER_SOURCE_LENGTH 0x8B88
#ifndef GL2_SHADER_SOURCE_BYTES
#define GL2_SHADER_SOURCE_BYTES 4096
#endif
#define GL_FRONT 0x0404
#define GL_BACK 0x0405
#define GL_FRONT_AND_BACK 0x0408
#define GL_CW 0x0900
#define GL_CCW 0x0901
#define GL_CULL_FACE 0x0B44
#define GL_TRIANGLES 4
#define GL_TRIANGLE_STRIP 5
#define GL_TRIANGLE_FAN 6
typedef struct {                     /* precompiled fragment shader */
    uint32_t hash; uint8_t nplan, has_constp, nsampler, needs_colour; float constp[4]; uint8_t plan[2][12];
    const char *source; const char *sampler_names[2];
    uint8_t nvary; const char *vary_names[3]; uint8_t vary_slots[3], vary_widths[3];
    uint8_t nuniform;const char *uniform_names[16];uint8_t uniform_widths[16];
    const gl2_soft_program *software; /* owned executable for float rendering */
    uint8_t has_alpha; /* bit0 custom alpha; bit1 diagnostic DOT3 stage0 */ uint16_t alpha[2]; /* zero flag preserves legacy cached alpha */
    uint8_t fold_mask, fold_comp[3]; const char *fold_name; /* colour lanes r,g,b (bits) multiplied per vertex by varying fold_name component fold_comp[lane] (fragment-side lighting the TSP cannot read) */
    uint8_t uv_divide; /* bit0/1: sampler UV of slot 3/4 is divided by the same varying's other half (v.xy / v.zw): done per vertex on the GPU path */
    uint8_t uv_approx; /* texture2D at a computed UV was approximated by the UV0 sample (see gl2fsc.inc) */
    float fold_const[3]; /* nonzero: colour lane r,g,b multiplied per vertex by this constant (TSP has no per-lane constant multiply) */
    /* Fog: mix(uniform fog colour, colour, t) with t a vertex varying. Colour lanes in fog_mask are
     * multiplied per vertex by fog_name.fog_comp (exact for black fog; coloured fog fades to black). */
    uint8_t fog_mask, fog_comp; const char *fog_name;
    uint8_t approx; /* the single-pass plan approximates the source (dropped builtins, folded or stripped terms, offset taps) */
    uint8_t mp;     /* nonzero: drawn as this many GPU passes (gl2fmp.inc) instead of the single-pass plan */
    /* The plan reads this varying as the vertex colour: the shader has no vColor/vDiffuse and uses
     * one other varying where a colour would be (Clash of Clans: texture2D(s, uv) * v_color). The
     * GPU copy of the vertex shader writes it to the colour output (gpu_variant renames it). */
    const char *colour_name;
} gl2_fs_entry;
#if !defined(GL2_WAIT_SCALE) && (defined(NANO_EMU) || defined(NANO_EMU_FILES_ADDR))
#define GL2_WAIT_SCALE 100u   /* NanoEmu build (see below) */
#endif
#ifndef GL2_WAIT_SCALE
/* Multiplies the runtime's GPU/display wait budgets (50 ms GPU frame, 200 ms display buffer).
 * 1 on the device. NanoEmu's GPU model is far slower: emulator builds pass a large value so a
 * slow frame is not mistaken for a hung GPU (that fault stopped OpenLara after ~3 frames). */
#define GL2_WAIT_SCALE 1u
#endif
#ifndef GL2_FOLD_FOG
#define GL2_FOLD_FOG 1     /* fold vertex-varying fog factors of mix(fog, colour, t) into the colour */
#endif
#ifndef GL2_SPEC_SLOTS
#define GL2_SPEC_SLOTS 8   /* zero-uniform program variants cached per program (>= 1) */
#endif
#ifndef GL2_SPEC_MAX_INSTR
#define GL2_SPEC_MAX_INSTR 160  /* longest cached variant; longer programs keep the base code */
#endif
#ifndef GL2_SPEC_ROWS
#define GL2_SPEC_ROWS 6    /* candidate uniform rows per program (key: 4 lanes each, <= 8) */
#endif
#ifndef GL2_SPEC
#define GL2_SPEC 1         /* zero-uniform specialisation on/off */
#endif
/* Lookup table of a multi-pass program (gl2fmp.inc): a per-pixel function of one normalised varying,
 * baked by the CPU into a sphere-map texture whenever the uniforms it reads change. */
#define GL2_MP_LUT_INS 96
#ifndef GL2_MP_LUT_SIZE
#define GL2_MP_LUT_SIZE 32   /* texels per side (power of two, 8..64): a repaint costs about 1.9 ms at 32 on the device */
#endif
#define GL2_MP_LUT_RING 8   /* tables alive at once: four that change every frame */
typedef struct { uint8_t op, fn; uint16_t a, b; float value; } gl2_mp_lut_insn; /* SSA; F_INPUT: a = 0..2 direction lane, 16 + 4*uniform + lane */
typedef struct { uint16_t n, out[3]; uint8_t on, usrc[16]; uint32_t serial; gl2_mp_lut_insn code[GL2_MP_LUT_INS]; } gl2_mp_lut; /* usrc as mp_usrc; serial: unique per link (table cache key) */
typedef struct {gl2_fs_entry e;char samplers[2][32],varyings[3][32],uniforms[16][32],fold_vary[32],fog_vary[32],colour_vary[32];gl2_soft_program software;} gl2_fs_owned;
typedef struct { uint32_t type, src_hash, ok, used, attachments, delete_pending, source_length; char log[64]; const char *src; vsc_result *vs; const gl2_fs_entry *fs; } gl2_shader;
typedef struct { uint32_t used, ok, vsh, fsh, delete_pending, executable, validate_status; gl2_program prog; vsc_result vs; const gl2_fs_entry *fs; gl2_fs_owned fs_owned; uint8_t sampler_unit[2],fragment_vertex_alias[16];float fragment_values[16][4]; uint8_t attr_bind[5], nbind; char bind_name[8][32]; uint8_t bind_loc[8]; uint32_t blob[1]; char log[64]; uint32_t gpu_code[VSC_MAX_INSTR][2]; /* vs.code pruned to what the native TSP reads */ uint32_t gpu_nlit; uint16_t gpu_lit_idx[VSC_MAX_LIT]; float gpu_lit_val[VSC_MAX_LIT][4]; uint8_t full_normal_input, full_uv1_input, full_omit_colour; /* input layout of the unpruned code (software path) */
    /* zero-uniform specialisation (gl2api.c spec_select): candidate constant rows, cached variants */
    uint32_t base_nstage; uint8_t nspec, spec_row[GL2_SPEC_ROWS], spec_lru; uint32_t spec_key[GL2_SPEC_SLOTS]; uint32_t spec_n[GL2_SPEC_SLOTS]; uint32_t spec_code[GL2_SPEC_SLOTS][GL2_SPEC_MAX_INSTR][2];
    /* multi-pass fragment programs (gl2fmp.inc): the passes are hidden programs in the same pool */
    uint8_t mp_n, mp_blend_ok, mp_hidden, mp_q[6], mp_op[6], mp_sampler[6]; /* per pass: program slot, combine op, parent sampler index (0xff none) */
    uint8_t mp_acc_n, mp_acc_q[16], mp_acc_op[16], mp_acc_sampler[16];          /* the same for additive (ONE/ONE) draws: product through destination alpha */
    uint32_t mp_derive[6], mp_acc_derive[16]; uint8_t mp_over;                   /* per pass: derived channel texture (0 none, 1+ch; 4 | weights << 8: weighted r+g+b, see gl2_texture_derived); over: passes blend with the draw's function */
    uint8_t mp_pos;               /* VGP input slot gl_Position is an affine function of (0xff: none or not provably affine): mp_draw groups primitives that cannot overlap */
    gl2_mp_lut mp_lut;            /* sampler index 0xfe in mp_sampler: this table */
    uint8_t mp_usrc[GL2_MAX_UNI]; /* in a pass program: where uniform u comes from (0 none, j+1 parent vertex uniform, 0x80|i parent fragment uniform, 0xff blend flag) */
} gl2_prog_obj;
typedef int (*gl2_submit_fn)(const uint32_t *seg, uint32_t words, void *user); /* nonzero return fails draw */
typedef struct {
    uint32_t name, reserved, used, size, usage, gen; /* gen: bumped by every upload (derived-data caches) */
#ifdef GL2_BUFFER_POOL_BYTES
    uint32_t offset, cap;
#else
    uint8_t data[GL2_BUFFER_BYTES];
#endif
} gl2_buffer;
typedef struct {
    uint32_t enabled; const void *ptr; uint32_t size, stride, buffer, type, normalized; float current[4]; /* byte stride; ptr is offset when buffer != 0 */
} gl2_attribute;
typedef int (*gl2_texture_sync_fn)(void *user, void *cpu, uint32_t gpuva, uint32_t bytes);
typedef struct {
    uint32_t name, reserved, used, defined, size, log2size, width, height, log2w, log2h, format, storage;
    uint32_t min_filter, mag_filter, wrap_s, wrap_t;
    uint32_t level_mask, mip_complete;
    uint32_t arena_off, arena_bytes; /* storage in the texture arena: level 0 plus its whole mip chain */
    uint32_t gpu_ref; /* sampled by a GPU draw since the GPU was last seen idle (gl2tex.c tex_write_blocked) */
    uint32_t version; /* bumped on every write of its pixels (derived textures follow it) */
} gl2_texture_obj;
typedef struct { uint32_t name,reserved,used,width,height,format,defined; } gl2_renderbuffer;
typedef struct { uint32_t name,reserved,used,color_texture,depth_renderbuffer,stencil_renderbuffer; } gl2_framebuffer;
typedef struct { uint32_t *target; float *depth; uint32_t width,height,stride,depth_initialized; } gl2_soft_saved;
struct gl2_ctx;
typedef int (*gl2_clear_fn)(struct gl2_ctx *c, uint32_t mask, uint32_t argb, float depth, uint32_t color_mask, uint32_t scissor_enabled, const int32_t scissor[4], void *user);
typedef int (*gl2_read_fn)(struct gl2_ctx *c, int x, int y, int w, int h, uint32_t format, uint32_t type, uint32_t pack, void *pixels, void *user);
typedef struct gl2_ctx {
    uint32_t err, err_site, err_aux, target_w, target_h; const gl2_fs_entry *cache; uint32_t ncache;
    char shader_source[GL2_MAX_SHADERS][GL2_SHADER_SOURCE_BYTES];
    gl2_shader sh[GL2_MAX_SHADERS]; vsc_result sh_vs[GL2_MAX_SHADERS]; gl2_fs_owned sh_fs[GL2_MAX_SHADERS]; gl2_prog_obj *pr; uint32_t cur; /* one result per shader ID; slot 0 unused */
    gl2_attribute attr[GL2_MAX_VERTEX_ATTRIBS];   /* GL locations; a program maps up to 5 onto the MBX vertex slots */
    gl2_buffer buffers[GL2_MAX_BUFFERS];
#ifdef GL2_BUFFER_POOL_BYTES
    uint8_t buffer_pool[GL2_BUFFER_POOL_BYTES];
    uint32_t buffer_pool_used;
#endif
    uint32_t array_buffer, element_buffer, next_buffer;
    uint32_t cull_enabled, cull_face, front_face;
    gl2_state st; gl2_tex tex[2], raw_unit_tex[2]; uint32_t vp_w, vp_h; int32_t vp_x, vp_y;
    gl2_texture_obj textures[GL2_MAX_TEXTURES];
    uint32_t texture_binding[2], texture_managed[2], active_texture, next_texture, unpack_alignment;
    uint8_t *texture_cpu; uint32_t texture_va, texture_arena_used;
    uint8_t *npot_scratch; uint32_t npot_scratch_bytes;   /* gl2_texture_npot_scratch: NPOT uploads are resampled here */
    uint32_t caps_extra;                                   /* GL2_CAP_* bits of glEnable state with no MBX effect */
    struct { uint32_t src, ch, version, name, last; } derived[GL2_DERIVED_SLOTS]; uint32_t derived_clock; /* gl2_texture_derived cache (least recently used goes) */
    uint32_t blend_eq_rgb, blend_eq_alpha;                 /* glBlendEquation(Separate); the MBX blends with FUNC_ADD */
    gl2_texture_sync_fn texture_sync; void *texture_sync_user;
    int (*texture_write_guard)(void *user); void *texture_write_guard_user; /* optional BEFORE-write veto: 0 idle, >0 GPU busy (only textures it may read are refused), <0 refuse all */
    uint32_t texture_gpu_refs; /* some texture has gpu_ref set: the arena must not be recycled */
    /* optional: wait until no queued GPU work can sample texture memory; 0 = done (retired arena
     * blocks may be reused), else not now (draws recorded in an open frame may still sample
     * them). gl2tex.c calls it only when a texture does not fit (tex_reserve). */
    int (*texture_gpu_wait)(void *user); void *texture_gpu_wait_user;
    uint32_t arena_reclaims;   /* times a full arena was relieved by waiting for the GPU */
    uint32_t soft_draws,diagnostic_gpu,soft_depth_initialized;
    uint32_t *soft_target;float *soft_depth;uint32_t soft_width,soft_height,soft_stride;
    gl2_submit_fn submit; void *submit_user;
    /* Optional immediate two-span submission; exactly one primitive packet.
     * The callback must consume both spans before returning. */
    int (*submit_parts)(const uint32_t *header,uint32_t header_words,const void *vertices,uint32_t vertex_words,void *user); uint32_t *seg; uint32_t seg_cap;
    /* optional: like submit_parts, but the vertex span may still be read (DMA) after return; used when parts_stable is set (converted-vertex cache) */
    int (*submit_parts_async)(const uint32_t *header,uint32_t header_words,const void *vertices,uint32_t vertex_words,void *user); void (*submit_sync)(void *user); void (*submit_pump)(void *user); uint8_t parts_stable;
    uint8_t state_cache_enabled, cached_hdr_valid;
    uint32_t mp_lut_tex[GL2_MP_LUT_RING], mp_lut_key[GL2_MP_LUT_RING], mp_lut_used[GL2_MP_LUT_RING], mp_lut_serial; uint8_t mp_lut_next, mp_lut_short; /* mp_lut_short: ring slots lost because the texture pool (GL2_MAX_TEXTURES) was full */
    uint32_t mp_lut_stat[4]; /* tables reused, repainted, no free slot, last upload error << 16 | line */
    uint32_t scene_serial; /* bumped by the backend at every scene begin: a texture last sampled in scene s is safe to rewrite from scene s + 2 (the queue is one deep) */ /* lookup-table textures in use (a ring: a texture a queued frame still samples cannot be rewritten) */
    uint8_t mp_mode, mp_later; /* multi-pass fragment shaders: see gl2_fragment_passes; mp_later: drawing pass 2+ */
    uint32_t buffer_gen;
    uint32_t cached_hdr_words, cached_hdr[GL2_MAX_HEADER_WORDS];
    gl2_framebuffer framebuffers[GL2_MAX_FRAMEBUFFERS]; gl2_renderbuffer renderbuffers[GL2_MAX_RENDERBUFFERS];
    uint32_t framebuffer_binding, renderbuffer_binding, next_framebuffer, next_renderbuffer;
    uint32_t fbo_color[GL2_FBO_SOFT_SIZE * GL2_FBO_SOFT_SIZE];
    float fbo_depth[GL2_FBO_SOFT_SIZE * GL2_FBO_SOFT_SIZE];
    uint8_t copy_pixels[GL2_FBO_SOFT_SIZE * GL2_FBO_SOFT_SIZE * 4];
    gl2_soft_saved fbo_saved; uint32_t fbo_active;
    uint32_t fbo_soft_mark, fbo_soft_cleared; /* software draws at bind / software clear since bind: fb_unbind stores only a scratch that was drawn */
    uint32_t texture_write_force;            /* backend-only: a deferred FBO store bypasses the write guard */
    uintptr_t texture_store_alias;           /* backend-only: add to texture storage addresses in gl2_texture_store_argb (cached alias), 0 = none */
    void (*texture_store_flush)(void *va, uint32_t bytes); /* required with texture_store_alias: write back and drop the lines */
    uint32_t landscape; /* window surface shown rotated: 0 portrait, 1 home right, 2 home left (gl2_set_landscape) */
    float clear_color[4]; float clear_depth; uint32_t clear_stencil;
    uint32_t color_mask, scissor_enabled; int32_t scissor_box[4];
    gl2_clear_fn clear; void *clear_user;
    gl2_read_fn read_pixels; void *read_pixels_user; uint32_t pack_alignment;
} gl2_ctx;
void gl2_set_state_cache(gl2_ctx *c, int enabled);
void gl2_invalidate_state_cache(gl2_ctx *c);
/* A scissor rectangle that covers the whole render target is a no-op. */
#ifdef GL2_SCISSOR_IGNORE_DRAWS
/* Opt-in: the application's scissor is an optimisation hint (it only trims
 * work); draws are not clipped to it. glClear still honours the rectangle.
 * Without it, draws are clipped to viewport and scissor by the VGP clip planes
 * (gl2api.c sync_prog_target, up to two edges); more edges take the CPU path. */
#define GL2_DRAW_SCISSOR_BLOCKS(c) 0
#else
#define GL2_DRAW_SCISSOR_BLOCKS(c) gl2_scissor_blocks(c)
#endif
static inline int gl2_scissor_blocks(const gl2_ctx *c){
    if(!c->scissor_enabled)return 0;
    if(!c->target_w||!c->target_h)return 1;
    return c->scissor_box[0]>0||c->scissor_box[1]>0||c->scissor_box[2]<(int)c->target_w-c->scissor_box[0]||c->scissor_box[3]<(int)c->target_h-c->scissor_box[1];
}
int gl2_program_needs_software(const gl2_ctx *,const gl2_prog_obj *); /* internal backend route */
uint32_t gl2_hash(const char *s);
void gl2_init(gl2_ctx *c, gl2_prog_obj *progs /* array of 4 */, uint32_t *segbuf, uint32_t seg_cap, gl2_submit_fn fn, void *user);
void gl2_set_fs_cache(gl2_ctx *c, const gl2_fs_entry *e, uint32_t n);
/* Multi-pass fragment shaders: a shader that does not fit one combiner pass is drawn as several
 * blended GPU passes (each pass redraws the geometry). mode 0 (default): off, so applications that
 * choose a simpler shader when one fails to compile behave as before. 1: shaders with no
 * single-pass plan at all, which otherwise fail to compile. 2: also shaders whose single-pass plan
 * is an approximation (exact result, more passes), and on software targets. Applies to shaders
 * compiled afterwards. */
void gl2_fragment_passes(gl2_ctx *c, int mode);
int gl2_program_passes(gl2_ctx *c, uint32_t program);
int gl2_program_passes_additive(gl2_ctx *c, uint32_t program); /* passes of a GL_ONE / GL_ONE blended draw through destination alpha, 0 when it has no such list */
const uint32_t *gl2_lut_stats(gl2_ctx *c); /* [4]: lookup tables reused, repainted, refused for lack of a free slot, last upload error << 16 | source line */ /* GPU passes one draw of this linked program takes (0: not linked) */
#ifndef GL2_MP_MODE
#define GL2_MP_MODE 0
#endif
uint32_t glGetError(gl2_ctx *c);
uint32_t gl2_error_aux(gl2_ctx *c); /* extra diagnostic word captured with the error site */
uint32_t gl2_error_site(gl2_ctx *c); /* source line (0x10000|line in gl2tex.c) that raised the most recent error */
uint32_t glCreateShader(gl2_ctx *c, uint32_t type);
void glShaderSource(gl2_ctx *c, uint32_t sh, const char *src);
/* Multiple strings are concatenated exactly, with no inserted whitespace.
 * Negative or absent lengths mean NUL-terminated strings. An oversized update
 * reports OUT_OF_MEMORY and preserves source and compiled status. */
void glShaderSourceStrings(gl2_ctx *,uint32_t sh,int count,const char *const *strings,const int *lengths);
const char *glGetShaderSource(gl2_ctx *,uint32_t sh);
int glIsShader(gl2_ctx *,uint32_t sh);
void glDeleteShader(gl2_ctx *,uint32_t sh);
int glIsProgram(gl2_ctx *,uint32_t p);
void glDeleteProgram(gl2_ctx *,uint32_t p);
void glDetachShader(gl2_ctx *,uint32_t p,uint32_t sh);
void glGetAttachedShaders(gl2_ctx *,uint32_t p,int capacity,int *count,uint32_t *shaders);
void glCompileShader(gl2_ctx *c, uint32_t sh);
int  glGetShaderiv(gl2_ctx *c, uint32_t sh, uint32_t pname);
const char *glGetShaderInfoLog(gl2_ctx *c, uint32_t sh);
uint32_t glCreateProgram(gl2_ctx *c);
void glAttachShader(gl2_ctx *c, uint32_t p, uint32_t sh);
void glLinkProgram(gl2_ctx *c, uint32_t p);
int  glGetProgramiv(gl2_ctx *c, uint32_t p, uint32_t pname);
const char *glGetProgramInfoLog(gl2_ctx *c, uint32_t p);
void glUseProgram(gl2_ctx *c, uint32_t p);
int  glGetUniformLocation(gl2_ctx *c, uint32_t p, const char *name);
int  glGetAttribLocation(gl2_ctx *c, uint32_t p, const char *name);
void glBindAttribLocation(gl2_ctx *c, uint32_t p, uint32_t index, const char *name);
/* Sampler locations live above the vertex-uniform namespace (GL2_MAX_UNI). */
void glUniform1i(gl2_ctx *c, int loc, int unit);
void glUniform1f(gl2_ctx *c, int loc, float x);
void glUniform2f(gl2_ctx *c,int loc,float x,float y);
void glUniform3f(gl2_ctx *c,int loc,float x,float y,float z);
void glUniform4f(gl2_ctx *c, int loc, float x, float y, float z, float w);
void glUniformMatrix4fv(gl2_ctx *c, int loc, int count, int transpose, const float *m);
void glUniformMatrix3fv(gl2_ctx *c, int loc, int count, int transpose, const float *m);
void glUniformMatrix2fv(gl2_ctx *c, int loc, int count, int transpose, const float *m);
void glEnableVertexAttribArray(gl2_ctx *c, uint32_t loc);
void glDisableVertexAttribArray(gl2_ctx *c, uint32_t loc);
void glVertexAttrib1f(gl2_ctx *,uint32_t loc,float x);
void glVertexAttrib2f(gl2_ctx *,uint32_t loc,float x,float y);
void glVertexAttrib3f(gl2_ctx *,uint32_t loc,float x,float y,float z);
void glVertexAttrib4f(gl2_ctx *,uint32_t loc,float x,float y,float z,float w);
void glVertexAttribPointer(gl2_ctx *c, uint32_t loc, int size, uint32_t type, int normalized, int stride_bytes, const void *ptr);
void glBlendFunc(gl2_ctx *c, uint32_t s, uint32_t d);
void glDepthFunc(gl2_ctx *c, uint32_t f);
void glDepthMask(gl2_ctx *c, int flag);
void glCullFace(gl2_ctx *c, uint32_t mode);
void glFrontFace(gl2_ctx *c, uint32_t mode);
int glIsEnabled(gl2_ctx *c, uint32_t cap);
void glEnable(gl2_ctx *c, uint32_t cap);
void glDisable(gl2_ctx *c, uint32_t cap);
void glViewport(gl2_ctx *c, int x, int y, int w, int h);
/* Legacy pre-twiddled binding bypasses managed objects/completeness for that unit. */
void gl2_bind_texture(gl2_ctx *c, uint32_t unit, uint32_t gpu_va, uint32_t log2size);
/* SDKs may bind preformatted GPU-resident data without CPU conversion. */
void gl2_bind_texture_native(gl2_ctx *c,uint32_t unit,uint32_t gpu_va,uint32_t log2size,uint32_t storage);
/* Caller owns arena mapping, lifetime, cache coherency and waits before overwrite/delete/reuse.
 * CPU arena must be 4-byte aligned (GPU VA remains 128-byte aligned).
 * Callback may flush/upload but never implies a GPU wait; NULL is valid for coherent memory. */
void gl2_texture_arena(gl2_ctx *c, void *cpu, uint32_t gpuva, uint32_t bytes, gl2_texture_sync_fn sync, void *user);
/* Non-power-of-two textures (GLES 2.0 allows them at level 0). The MBX samples power-of-two
 * textures only, so glTexImage2D resamples an NPOT level-0 image to the next power of two (at
 * most GL2_MAX_TEXTURE_SIZE) in this CPU buffer, then uploads it like any other texture:
 * normalised coordinates cover the same image and the GPU samples it as usual. Without a
 * buffer (or with one too small) NPOT images stay GL_INVALID_VALUE. */
void gl2_texture_npot_scratch(gl2_ctx *c, void *buf, uint32_t bytes);
/* Multi-pass channel factors: texture `name` with channel ch (0..2) copied into all four channels,
 * in the same storage. Built on first use, cached until the source is written again; 0 on failure
 * (compressed storage, no arena space). */
uint32_t gl2_texture_derived(gl2_ctx *c, uint32_t name, uint32_t ch);
void gl2_texture_report(gl2_ctx *c, void (*line)(const char *));
void gl2_texture_stats(gl2_ctx *c, uint32_t *used, uint32_t *derived, uint32_t *largest_free);   /* diagnostics: name off bytes w h storage flags(1 reserved 2 defined 4 gpu_ref 8 retired) */
#define GL2_CAP_DITHER                 1u
#define GL2_CAP_POLYGON_OFFSET_FILL    2u
#define GL2_CAP_STENCIL_TEST           4u
#define GL2_CAP_SAMPLE_ALPHA_TO_COVERAGE 8u
#define GL2_CAP_SAMPLE_COVERAGE        16u
void glBlendEquation(gl2_ctx *c, uint32_t mode);
void glBlendEquationSeparate(gl2_ctx *c, uint32_t rgb, uint32_t alpha);
void glGenTextures(gl2_ctx *c, int n, uint32_t *names);
void glBindTexture(gl2_ctx *c, uint32_t target, uint32_t name);
void glDeleteTextures(gl2_ctx *c, int n, const uint32_t *names);
int glIsTexture(gl2_ctx *c, uint32_t name);
void glActiveTexture(gl2_ctx *c, uint32_t texture);
void glTexParameteri(gl2_ctx *c, uint32_t target, uint32_t pname, int value);
int glGetTexParameteriv(gl2_ctx *c, uint32_t target, uint32_t pname);
void glPixelStorei(gl2_ctx *c, uint32_t pname, int value);
void glTexImage2D(gl2_ctx *c, uint32_t target, int level, int internalformat, int width, int height, int border, uint32_t format, uint32_t type, const void *pixels);
void glCompressedTexImage2D(gl2_ctx *c, uint32_t target, int level, uint32_t internalformat, int width, int height, int border, int imageSize, const void *data);
void glTexSubImage2D(gl2_ctx *c, uint32_t target, int level, int x, int y, int width, int height, uint32_t format, uint32_t type, const void *pixels);
void glGenerateMipmap(gl2_ctx *c, uint32_t target);
/* Internal backend copy: caller must complete GPU writes first. Pixel coordinates
 * use the bottom-left convention; source rows are top-to-bottom ARGB8888.
 * Supports defined RGB/RGBA ARGB8888 images; source/destination must be disjoint. */
int gl2_texture_copy_argb(gl2_ctx *,int dx,int dy,int sx,int sy,int w,int h,const uint32_t *,uint32_t width,uint32_t height,uint32_t stride);
/* Internal draw resolution; exposed only to keep the freestanding units separate. */
int gl2_resolve_textures(gl2_ctx *c, uint32_t layers, uint32_t samplers); /* legacy implicit mapping helper */
int gl2_resolve_texture_units(gl2_ctx *c, uint32_t layers, uint32_t samplers, const uint8_t units[2]);
void glGenBuffers(gl2_ctx *c, int n, uint32_t *names);
void glBindBuffer(gl2_ctx *c, uint32_t target, uint32_t name);
void glDeleteBuffers(gl2_ctx *c, int n, const uint32_t *names);
int glIsBuffer(gl2_ctx *c, uint32_t name);
void glBufferData(gl2_ctx *c, uint32_t target, intptr_t size, const void *data, uint32_t usage);
void glBufferSubData(gl2_ctx *c, uint32_t target, intptr_t offset, intptr_t size, const void *data);
int glGetBufferParameteriv(gl2_ctx *c, uint32_t target, uint32_t pname);
void glDrawArrays(gl2_ctx *c, uint32_t mode, int first, int count);
void glDrawElements(gl2_ctx *c, uint32_t mode, int count, uint32_t type, const void *indices);
const char *glGetString(gl2_ctx *c, uint32_t name);
void glGetIntegerv(gl2_ctx *c, uint32_t pname, int *params);
void glGetBooleanv(gl2_ctx *c, uint32_t pname, unsigned char *params);
void glGetFloatv(gl2_ctx *c, uint32_t pname, float *params);
void glGetShaderPrecisionFormat(gl2_ctx *c, uint32_t shadertype, uint32_t precisiontype, int *range, int *precision);
void glValidateProgram(gl2_ctx *c, uint32_t program);
void glFlush(gl2_ctx *c);
void glFinish(gl2_ctx *c);
void glGenFramebuffers(gl2_ctx *c, int n, uint32_t *names);
void glBindFramebuffer(gl2_ctx *c, uint32_t target, uint32_t name);
void glDeleteFramebuffers(gl2_ctx *c, int n, const uint32_t *names);
int glIsFramebuffer(gl2_ctx *c, uint32_t name);
uint32_t glCheckFramebufferStatus(gl2_ctx *c, uint32_t target);
void glFramebufferTexture2D(gl2_ctx *c, uint32_t target, uint32_t attachment, uint32_t textarget, uint32_t texture, int level);
void glFramebufferRenderbuffer(gl2_ctx *c, uint32_t target, uint32_t attachment, uint32_t rbtarget, uint32_t renderbuffer);
void glGetFramebufferAttachmentParameteriv(gl2_ctx *c, uint32_t target, uint32_t attachment, uint32_t pname, int *params);
void glGenRenderbuffers(gl2_ctx *c, int n, uint32_t *names);
void glBindRenderbuffer(gl2_ctx *c, uint32_t target, uint32_t name);
void glDeleteRenderbuffers(gl2_ctx *c, int n, const uint32_t *names);
int glIsRenderbuffer(gl2_ctx *c, uint32_t name);
void glRenderbufferStorage(gl2_ctx *c, uint32_t target, uint32_t internalformat, int width, int height);
void glGetRenderbufferParameteriv(gl2_ctx *c, uint32_t target, uint32_t pname, int *params);
void glClearColor(gl2_ctx *c, float r, float g, float b, float a);
void glClearDepthf(gl2_ctx *c, float depth);
void glClearStencil(gl2_ctx *c, int stencil);
void glColorMask(gl2_ctx *c, int r, int g, int b, int a);
void glScissor(gl2_ctx *c, int x, int y, int width, int height);
void glClear(gl2_ctx *c, uint32_t mask);
void glReadPixels(gl2_ctx *c, int x, int y, int width, int height, uint32_t format, uint32_t type, void *pixels);
void glCopyTexImage2D(gl2_ctx *c, uint32_t target, int level, uint32_t internalformat, int x, int y, int width, int height, int border);
void glCopyTexSubImage2D(gl2_ctx *c, uint32_t target, int level, int xoffset, int yoffset, int x, int y, int width, int height);
int gl2_texture_store_argb(gl2_ctx *c, gl2_texture_obj *t, int dx, int dy, int w, int h, const uint32_t *surface, uint32_t sw, uint32_t sh, uint32_t stride);
int gl2_texture_store_name(gl2_ctx *c, uint32_t name, int dx, int dy, int w, int h, const uint32_t *surface, uint32_t sw, uint32_t sh, uint32_t stride);
int gl2_fbo_target(gl2_ctx *c, uint32_t *texture, uint32_t *width, uint32_t *height);
/* Landscape window surface: draws to the default framebuffer are rotated onto the portrait
 * panel in the GPU header (see gl2rt.c build_header); FBO targets are not rotated. Resets the
 * viewport and scissor box to the logical surface size. */
void gl2_set_landscape(gl2_ctx *c, uint32_t mode);
#endif
