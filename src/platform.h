#pragma once
/*
 * The platform interface the compatibility layer (compat/) is written
 * against: threads and semaphores, audio, a small GU-style drawing API, and
 * the filesystem and boot hooks. src/ implements it for the Wii U.
 */
#include "wiiu_system.h"

int sceKernelCreateThread(const char *, int (*)(SceSize, void *), int, unsigned, int, void *);
int sceKernelStartThread(int id, unsigned size, const void *arg);
int sceKernelWaitThreadEnd(int id, void *timeout);
void sceKernelDeleteThread(int id);
int sceKernelCreateSema(const char *, int, int, int, void *);
int sceKernelWaitSema(int sem, int count, void *timeout);
int sceKernelPollSema(int sem, int count);
int sceKernelSignalSema(int sem, int count);

#define PSP_AUDIO_VOLUME_MAX 255
#define PSP_AUDIO_NEXT_CHANNEL -1
#define PSP_AUDIO_FORMAT_STEREO 2

enum {
    GU_FIX, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, GU_DST_ALPHA,
    GU_ONE_MINUS_DST_ALPHA, GU_SRC_COLOR, GU_ONE_MINUS_SRC_COLOR,
    GU_DST_COLOR, GU_ONE_MINUS_DST_COLOR
};
enum { GU_ADD, GU_SUBTRACT, GU_REVERSE_SUBTRACT, GU_MIN, GU_MAX };
enum { GU_TEXTURE_2D, GU_BLEND, GU_SCISSOR_TEST, GU_DEPTH_TEST, GU_CULL_FACE };

enum { GU_PSM_8888, GU_PSM_4444, GU_PSM_T8 };
enum { GU_TRIANGLES, GU_SPRITES, GU_QUADS };
enum { GU_NEAREST, GU_LINEAR };
enum {
    GU_DIRECT, GU_TFX_MODULATE, GU_TCC_RGBA, GU_CLAMP, GU_SMOOTH,
    GU_COLOR_BUFFER_BIT, GU_TRUE, GU_TEXTURE_32BITF, GU_COLOR_8888,
    GU_VERTEX_32BITF, GU_TRANSFORM_2D
};

// src/gfx.c: a GU-style API over SDL2, drawing into the current display
void sceGuInit(void);
void sceGuTerm(void);
void sceGuStart(int mode, void *list);
int sceGuCheckList(void);
void *sceGuGetMemory(size_t size);
void sceGuFinish(void);
void sceGuSync(int mode, int what);
void sceGuSwapBuffers(void);
void platform_queue_frame_copy(void);
void sceGuDisplay(int enabled);
void sceGuEnable(int state);
void sceGuDisable(int state);
void sceGuScissor(int left, int top, int width, int height);
void sceGuBlendFunc(int op, int src, int dst, unsigned sf, unsigned df);
void sceGuTexMode(int format, int mip, int a, int swizzled);
void sceGuTexImage(int level, int width, int height, int stride, void *pixels);
void sceGuTexFilter(int min, int mag);
void sceGuClutLoad(int blocks, void *palette);
void sceGuClearColor(unsigned color);
void sceGuClear(int flags);
void sceGuDrawArray(int primitive, int format, int count, const void *indices, const void *vertices);
void platform_invalidate_textures(void);

#define sceGuDrawBuffer(...) ((void)0)
#define sceGuDispBuffer(...) ((void)0)
#define sceGuDepthBuffer(...) ((void)0)
#define sceGuDepthMask(...) ((void)0)
#define sceGuOffset(...) ((void)0)
#define sceGuViewport(...) ((void)0)
#define sceGuShadeModel(...) ((void)0)
#define sceGuTexFunc(...) ((void)0)
#define sceGuTexWrap(...) ((void)0)
#define sceGuClutMode(...) ((void)0)

// compat/ctru.c keeps these for the menus' D-pad focus
extern bool platform_opti_layouts;
extern const void *platform_focus_target;
extern const void *platform_hover_target;
// the last touch was a finger on the GamePad (not the cursor and A)
extern bool platform_finger_touch;
// before the program ends: back to the Wii U Menu the way the system expects
void platform_finish_exit(void);
// the last thing before main returns: SDL gives the app back to the system
void platform_final_exit(void);
// the game's loop ended: closing (no more GPU work: textures stay for SDL_Quit)
void platform_begin_exit(void);
bool platform_closing(void);
// a line in the SD card's exit_trace.txt (the steps of closing)
void platform_trace(const char *step);

// src/platform.c
void platform_mount_filesystems(void);
const char *platform_asset_root(void);
bool platform_has_sd(void);
void platform_missing_assets(void);
void platform_boot_error(const char *message, const char *detail);
bool platform_exit_requested(void);
// the GamePad's touch in its own pixels (854x480), this frame
extern bool platform_raw_touch;
extern bool platform_ir_valid, platform_ir_click;
extern int platform_ir_x, platform_ir_y;
extern int platform_raw_tx, platform_raw_ty;
// the Wii U's own keyboard: open it, then poll each frame (0 open, 1 OK with
// the text, -1 cancelled)
struct SDL_Window;
struct SDL_Window *platform_gamepad_window(void);
void platform_swkbd_close(void);
void platform_swkbd_open(const char *hint, const char *initial, bool numpad);
int platform_swkbd_poll(char *out, size_t size);
