#ifndef GL2_STD_H
#define GL2_STD_H
#include <stdint.h>
struct gl2_ctx;
void gl2std_set_context(struct gl2_ctx *c);
/* NPOT textures: CPU scratch for resampling to a power of two (gl2api.h gl2_texture_npot_scratch) */
void gl2std_texture_npot_scratch(void *buf, unsigned bytes);
int gl2std_host_init(void);
uint32_t *gl2std_host_target(void);
typedef void (*gl2std_frame_fn)(void);
void gl2std_set_frame_hooks(gl2std_frame_fn ensure, gl2std_frame_fn changed);
/* Multi-pass fragment shaders (gl2api.h gl2_fragment_passes): 0 off (default), 1 shaders with no single-pass plan, 2 also in place of approximated plans. */
void gl2std_fragment_passes(int mode);
int gl2std_program_passes(unsigned program);
int gl2std_program_passes_additive(unsigned program);
const uint32_t *gl2std_lut_stats(void);
/* Diagnostics: where the pending GL error was raised (gl2api.c line, 0x10000 | gl2tex.c line) and
 * its detail word, read before glGetError clears them; the texture arena map, one line per block. */
unsigned gl2std_error_site(void);
unsigned gl2std_error_aux(void);
void gl2std_texture_report(void (*line)(const char *));
void gl2std_texture_stats(unsigned *used, unsigned *derived, unsigned *largest_free);
unsigned gl2std_derived_builds(void);   /* channel copies built so far */
unsigned gl2std_derived_us(void);       /* time converting them, microseconds (needs gl2_prof_clock set) */   /* texture memory: in use, channel copies, largest free run */
#endif
