#pragma once
/*
 * Wii U system layer: the console calls the game and the compatibility layer
 * make (time, threads, controller, audio, display), mapped onto wut and SDL2.
 * The wut and SDL calls themselves live in the src C files, so their headers
 * never meet the game's own type names.
 */
#include <3ds.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

// the two displays: the TV shows the 3DS top screen, the GamePad the touch screen
enum { WIIU_DISPLAY_DRC, WIIU_DISPLAY_TV, WIIU_DISPLAYS };
#define WIIU_DRC_W 854
#define WIIU_DRC_H 480
#define WIIU_TV_W  1280
#define WIIU_TV_H  720

// the game's folder on the SD card: saves, the log, external levels and songs
#define WIIU_SAVE_DIR "fs:/vol/external01/wiiu/apps/GeometryDashWiiU"
// the installed title's ID (tools/make_title.py): its saves are its own
#define GD_TITLE_ID 0x0005000010474457ull
// installed as a title: progress and settings in its save data
// (platform_save_dir), the SD folder for external levels, songs and packs
bool platform_installed(void);
const char *platform_save_dir(void);
// commit what was saved (the installed title's save data needs it)
void platform_saves_written(void);

typedef int SceUID;
typedef unsigned SceSize;
typedef unsigned SceUInt;
// Controller buttons and stick, plus the GamePad touchscreen in 854x480 pixels.
// Rx, Ry: the right stick, -128..127 around 0 (0 when not set: released),
// down positive like Ly; the menus' lists scroll with it (ui_list.c)
typedef struct { u32 Buttons; int Lx, Ly; bool touched; int tx, ty; int Rx, Ry; } SceCtrlData;

enum {
    CTRL_BUTTON_CROSS = 1 << 0, CTRL_BUTTON_CIRCLE = 1 << 1,
    CTRL_BUTTON_SQUARE = 1 << 2, CTRL_BUTTON_TRIANGLE = 1 << 3,
    CTRL_BUTTON_START = 1 << 4, CTRL_BUTTON_SELECT = 1 << 5,
    CTRL_BUTTON_RTRIGGER = 1 << 6, CTRL_BUTTON_LTRIGGER = 1 << 7,
    CTRL_BUTTON_UP = 1 << 8, CTRL_BUTTON_DOWN = 1 << 9,
    CTRL_BUTTON_LEFT = 1 << 10, CTRL_BUTTON_RIGHT = 1 << 11,
    // ZL and ZR are separate from L and R.
    CTRL_BUTTON_ZL = 1 << 12, CTRL_BUTTON_ZR = 1 << 13
};

#define PSP_THREAD_ATTR_USER 0
#define PSP_THREAD_ATTR_VFPU 0
#define CTRL_MODE_ANALOG 0

void sceCtrlPeekBufferPositive(SceCtrlData *pad, int count);
static inline void sceCtrlSetSamplingCycle(int mode) { (void)mode; }
static inline void sceCtrlSetSamplingMode(int mode) { (void)mode; }

u64 wiiu_time_us(void);
void wiiu_sleep_us(unsigned us);
void wiiu_wait_vblank(void);
int wiiu_thread_id(void);

static inline u64 sceKernelGetSystemTimeWide(void) { return wiiu_time_us(); }
static inline u32 sceKernelGetSystemTimeLow(void) { return (u32)wiiu_time_us(); }
static inline void sceRtcGetCurrentTick(u64 *tick) { *tick = wiiu_time_us(); }
static inline void sceKernelDelayThread(unsigned us) { wiiu_sleep_us(us); }
static inline int sceKernelGetThreadId(void) { return wiiu_thread_id(); }
void sceKernelExitGame(void);
static inline void scePowerSetClockFrequency(int a, int b, int c) { (void)a; (void)b; (void)c; }
static inline void pspSdkDisableFPUExceptions(void) {}
static inline void sceKernelDcacheWritebackAll(void) {}
static inline void sceKernelDcacheWritebackInvalidateRange(void *p, unsigned n) { (void)p; (void)n; }
static inline void sceDisplayWaitVblankStart(void) { wiiu_wait_vblank(); }
static inline void *sceGeEdramGetAddr(void) { return NULL; }
static inline int sceKernelDevkitVersion(void) { return 0; }
unsigned sceDisplayGetVcount(void);

// src/gfx.c: the display the following commands draw into; a texture's
// memory about to be freed (its copies on both displays go with it)
void wiiu_gfx_display(int display);
// levels: TV draws repeated on the GamePad at x * a + bx, y * a + by
void wiiu_gfx_mirror(bool on, float a, float bx, float by);
// the next draws on both displays (0), the TV only (1) or the GamePad only (2)
void wiiu_gfx_only(int which);
void wiiu_gfx_forget(const void *pixels);

// src/audio.c: two 48 kHz stereo streams, one per display
int wiiu_audio_init(int rate, int frames, int buffers);
void wiiu_audio_output(const short *tv, const short *drc, int frames);
void wiiu_audio_exit(void);
