#ifndef NANOOS_SDK_HEAP_LAYOUT_H
#define NANOOS_SDK_HEAP_LAYOUT_H
/* MM_GAME_HEAP (0x0a000000..0x0b000000): the SDK's file system state (struct ns_game, nano_fs.c)
 * at the bottom, one heap region above it (nano_heap.c). */
#define NANO_FS_STATE_ADDR  0x0a000000u
#define NANO_FS_STATE_BYTES 0x001c0000u   /* 1.75 MiB: sizeof(struct ns_game) is ~1.64 MiB */
#define NANO_HEAP_MAIN_LO   (NANO_FS_STATE_ADDR + NANO_FS_STATE_BYTES)
#define NANO_HEAP_MAIN_HI   0x0b000000u
#endif
