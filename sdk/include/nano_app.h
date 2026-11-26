#ifndef NANOOS_SDK_APP_H
#define NANOOS_SDK_APP_H

#include <stdint.h>
#include "gameabi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NANO_SCREEN_W 240u
#define NANO_SCREEN_H 432u

typedef struct {
    int down;          /* 1 while finger is touching screen */
    int pressed;       /* 1 on transition from up -> down */
    int released;      /* 1 on transition from down -> up */
    int moved;         /* 1 when down and coordinates changed */
    int x;             /* Display X in [0, 239] (landscape: [0, 431]) */
    int y;             /* Display Y in [0, 431] (landscape: [0, 239]) */
    int prev_x;        /* Previous display X in [0, 239] */
    int prev_y;        /* Previous display Y in [0, 431] */
    uint32_t buttons;  /* Raw NGAME_* button bitmask */
    int home_pressed;  /* 1 if NGAME_HOME is currently pressed */
} nano_input_t;

/* Initialize NanoOS application SDK (heap, EGL platform, input state).
 * Call once at the start of nano_example_main / game entry. */
int nano_app_init(const struct nanoos_api *api);

/* Return the active NanoOS system services table (or NULL before init). */
const struct nanoos_api *nano_app_api(void);

/* Monotonic microsecond timer. */
uint32_t nano_app_usec(void);

/* Clean CPU D-cache to DRAM. */
void nano_app_dcache_clean(void);

/* Audio (kernel API v30). The app owns a ring of 16-bit PCM (mono, or interleaved stereo) that
 * the kernel plays in a loop at `rate` Hz (resampled to the codec's 44.1 kHz) until stopped. A
 * mixer writes ahead of nano_app_audio_position() (the frame the next DMA pass reads) and calls
 * nano_app_audio_service() at least every ~40 ms (every frame); a longer gap restarts the stream.
 * The ring must be at least a few DMA passes long (0.25 s or more). Returns 0 when the kernel
 * has no audio API. */
int nano_app_audio_start(const int16_t *ring, uint32_t frames, uint32_t rate, int stereo);
uint32_t nano_app_audio_position(void);
/* The PMU's temperature in degrees C (kernel API v31; read at most once a second), -1000 if
 * unknown (older kernel, PMU silent). */
int nano_app_temperature_c(void);
void nano_app_audio_service(void);
void nano_app_audio_stop(void);

/* Screen orientation. Call before eglCreateWindowSurface. LANDSCAPE: the EGL window is
 * 432x240 (home button on the right), LANDSCAPE_LEFT: home button on the left. Touch
 * coordinates from nano_app_poll_input follow the orientation (top-left origin). */
#define NANO_ORIENT_PORTRAIT       0u
#define NANO_ORIENT_LANDSCAPE      1u
#define NANO_ORIENT_LANDSCAPE_LEFT 2u
int nano_app_set_orientation(uint32_t orientation);
/* Logical screen size for the current orientation. */
int nano_app_screen_w(void);
int nano_app_screen_h(void);

/* Poll touchscreen (display coords for the current orientation: 240x432 portrait,
 * 432x240 landscape) and physical buttons. */
void nano_app_poll_input(nano_input_t *out);

/* Multitouch. The panel can report several fingers at once (kernel API v27); on an older
 * kernel only slot 0 is ever used. nano_app_poll_touches() fills out[0..NANO_TOUCH_MAX-1]:
 * a finger keeps its slot from press to release, so slot index is a stable finger handle.
 * Per slot: down (finger on the screen now), pressed / released (edge this call; a released
 * slot keeps its last x/y for that one call), moved, display coordinates for the current
 * orientation (same frame as nano_app_poll_input), prev_x/prev_y from the previous call.
 * Returns the number of fingers down. Call once per frame; it reads the panel itself
 * (do not rely on nano_app_poll_input having done so). */
#define NANO_TOUCH_MAX 5
typedef struct {
    int down, pressed, released, moved;
    int x, y, prev_x, prev_y;
    int id;            /* panel contact id (diagnostic) */
} nano_touch_t;
int nano_app_poll_touches(nano_touch_t out[NANO_TOUCH_MAX]);
/* Most fingers any single panel report has carried since boot (0 if the kernel cannot say). */
int nano_app_touch_max_seen(void);

/* Return 1 if NGAME_HOME button is pressed. */
int nano_app_home_pressed(void);

/* Query EGL/GL2 rendering stats (frames, software_frames, fault). */
void nano_app_gfx_stats(uint32_t *frames, uint32_t *software_frames, uint32_t *fault);

#ifdef __cplusplus
}
#endif

#endif /* NANOOS_SDK_APP_H */
