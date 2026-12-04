/*
 * Wii U platform layer: GamePad input, threads, semaphores, time, the game's
 * content folder and the SD card, behind the calls the compatibility layer
 * makes. Drawing is in gfx.c, sound in audio.c.
 */
#include <coreinit/cache.h>
#include <coreinit/screen.h>
#include <coreinit/semaphore.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <gx2/event.h>
#include <coreinit/title.h>
#include <sysapp/launch.h>
#include <proc_ui/procui.h>
#include <coreinit/filesystem_fsa.h>
#include <dirent.h>
#include <nn/save.h>
#include <malloc.h>
#include <math.h>
#include <string.h>
#include <sys/stat.h>
#include <vpad/input.h>
#include <padscore/kpad.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>
#include <SDL2/SDL_system.h>

#include "platform.h"

// the system keyboard is up (platform_swkbd_open, below)
static bool kb_open;

// the GamePad's touch as it is (854x480 pixels): the level viewer drags with it
bool platform_raw_touch;
bool platform_ir_valid, platform_ir_click;
int platform_ir_x, platform_ir_y;
int platform_raw_tx, platform_raw_ty;

/* ------------------------------------------------------------------------ */
/* time                                                                     */

u64 wiiu_time_us(void)
{
    return (u64)OSTicksToMicroseconds(OSGetSystemTime());
}

void wiiu_sleep_us(unsigned us)
{
    if (us == 0)
        OSYieldThread();
    else
        OSSleepTicks(OSMicrosecondsToTicks(us));
}

// The frame pacing (compat/c2d.c) on the TV's real retraces: it waits for
// one with GX2, and counts them from the time of the last one GX2 saw. A
// clock of its own drifted from the TV's, and the frames went up mid-refresh
// (the tearing on a real Wii U; the renderers present with vsync too)
#define RETRACE_US 16683ull

// the retraces are counted by the clock (the waits themselves are the real
// ones, wiiu_wait_vblank): GX2's time of the last retrace froze in Cemu,
// the count stopped, and the frame's wait never ended (stuck at boot)
unsigned sceDisplayGetVcount(void)
{
    return (unsigned)(wiiu_time_us() / RETRACE_US);
}

void wiiu_wait_vblank(void)
{
    // in the background (closing) the GPU is the system's: its retraces never
    // come to this app, and the wait would never end
    if (!ProcUIInForeground()) {
        OSSleepTicks(OSMicrosecondsToTicks(RETRACE_US));
        return;
    }
    GX2WaitForVsync();
}

void sceKernelExitGame(void)
{
    platform_finish_exit();
    SDL_Quit();
    exit(0);
}

/* ------------------------------------------------------------------------ */
/* controller                                                               */
static bool kpad_ready;

// a stick axis (-1..1) as -128..127 around 0
static int stick_axis(float v)
{
    int i = (int)(v * 127.0f);
    if (i > 127) i = 127;
    if (i < -128) i = -128;
    return i;
}

void sceCtrlPeekBufferPositive(SceCtrlData *pad, int count)
{
    if (!kpad_ready) {
        KPADInit();
        WPADEnableURCC(TRUE);
        kpad_ready = true;
    }

    static SceCtrlData last_vpad = { .Lx = 128, .Ly = 128 };
    static KPADStatus wireless[4];
    static bool wireless_ready[4];
    static int touch_x, touch_y;
    VPADStatus status;
    VPADReadError error = VPAD_READ_SUCCESS;
    (void)count;

    platform_ir_valid = platform_ir_click = false;
    VPADRead(VPAD_CHAN_0, &status, 1, &error);

    // the system keyboard is up: it gets the GamePad every frame (a lasting
    // copy: SDL may keep the pointer; its touch point calibrated as it wants
    // it; a frame with no new sample repeats the last one without its
    // presses), the game nothing
    if (kb_open) {
        static VPADStatus kb;
        if (error == VPAD_READ_SUCCESS) {
            kb = status;
            VPADGetTPCalibratedPoint(VPAD_CHAN_0, &kb.tpNormal, &status.tpNormal);
        } else {
            kb.trigger = kb.release = 0;
        }
        SDL_WiiUSetSWKBDVPAD(&kb);
        *pad = (SceCtrlData){ .Lx = 128, .Ly = 128 };
        return;
    }

    if (error == VPAD_READ_NO_SAMPLES) {
        *pad = last_vpad;
    } else {
        *pad = (SceCtrlData){ .Lx = 128, .Ly = 128 };
    }

    if (error == VPAD_READ_SUCCESS) {
        // the touchscreen, in GamePad pixels (854x480); a sample with a bad axis
        // keeps the last good point while the finger stays down
        if (status.tpNormal.touched) {
            VPADTouchData tp;
            VPADGetTPCalibratedPointEx(VPAD_CHAN_0, VPAD_TP_854X480, &tp, &status.tpNormal);
            if (tp.validity == VPAD_VALID) {
                touch_x = tp.x;
                touch_y = tp.y;
            }
            pad->touched = true;
            pad->tx = touch_x;
            pad->ty = touch_y;
        }
        platform_raw_touch = pad->touched;
        platform_raw_tx = touch_x;
        platform_raw_ty = touch_y;

        uint32_t b = status.hold;
        // A jumps and confirms, B goes back, + pauses; the shoulders page menus
        if (b & VPAD_BUTTON_A) pad->Buttons |= CTRL_BUTTON_CROSS;
        if (b & VPAD_BUTTON_B) pad->Buttons |= CTRL_BUTTON_CIRCLE;
        if (b & VPAD_BUTTON_Y) pad->Buttons |= CTRL_BUTTON_SQUARE;
        if (b & VPAD_BUTTON_X) pad->Buttons |= CTRL_BUTTON_TRIANGLE;
        if (b & VPAD_BUTTON_PLUS) pad->Buttons |= CTRL_BUTTON_START;
        if (b & VPAD_BUTTON_MINUS) pad->Buttons |= CTRL_BUTTON_SELECT;
        if (b & VPAD_BUTTON_L) pad->Buttons |= CTRL_BUTTON_LTRIGGER;
        if (b & VPAD_BUTTON_R) pad->Buttons |= CTRL_BUTTON_RTRIGGER;
        if (b & VPAD_BUTTON_ZL) pad->Buttons |= CTRL_BUTTON_ZL;
        if (b & VPAD_BUTTON_ZR) pad->Buttons |= CTRL_BUTTON_ZR;
        if (b & VPAD_BUTTON_UP) pad->Buttons |= CTRL_BUTTON_UP;
        if (b & VPAD_BUTTON_DOWN) pad->Buttons |= CTRL_BUTTON_DOWN;
        if (b & VPAD_BUTTON_LEFT) pad->Buttons |= CTRL_BUTTON_LEFT;
        if (b & VPAD_BUTTON_RIGHT) pad->Buttons |= CTRL_BUTTON_RIGHT;

        // the stick goes -1..1, up positive; the game expects 0..255 around 128
        int x = (int)(status.leftStick.x * 127.0f), y = (int)(-status.leftStick.y * 127.0f);
        if (x > 127) x = 127;
        if (x < -128) x = -128;
        if (y > 127) y = 127;
        if (y < -128) y = -128;
        pad->Lx = 128 + x;
        pad->Ly = 128 + y;
        // the right stick, around 0 (the lists scroll with it)
        pad->Rx = stick_axis(status.rightStick.x);
        pad->Ry = stick_axis(-status.rightStick.y);
        last_vpad = *pad;
    }

    platform_raw_touch = pad->touched;
    for (int channel = 0; channel < 4; channel++) {
        KPADStatus sample;
        KPADError wireless_error;
        if (KPADReadEx(channel, &sample, 1, &wireless_error) > 0 && sample.error == KPAD_ERROR_OK) {
            bool remote = sample.extensionType == WPAD_EXT_CORE || sample.extensionType == WPAD_EXT_NUNCHUK
                || sample.extensionType == WPAD_EXT_MPLUS || sample.extensionType == WPAD_EXT_MPLUS_NUNCHUK;
            if (remote && !wireless_ready[channel]) KPADEnableDPD(channel);
            wireless[channel] = sample;
            wireless_ready[channel] = true;
        } else if (wireless_error != KPAD_ERROR_NO_SAMPLES && wireless_error != KPAD_ERROR_BUSY) {
            wireless_ready[channel] = false;
        }
        if (!wireless_ready[channel]) continue;

        const KPADStatus *k = &wireless[channel];
        bool pro = k->extensionType == WPAD_EXT_PRO_CONTROLLER;
        bool classic = k->extensionType == WPAD_EXT_CLASSIC || k->extensionType == WPAD_EXT_MPLUS_CLASSIC;
        if (pro || classic) {
            uint32_t buttons = pro ? k->pro.hold : k->classic.hold;
#define MAP_EXT(button, target) \
            if (buttons & (pro ? WPAD_PRO_BUTTON_##button : WPAD_CLASSIC_BUTTON_##button)) pad->Buttons |= CTRL_BUTTON_##target
            MAP_EXT(A, CROSS);
            MAP_EXT(B, CIRCLE);
            MAP_EXT(X, TRIANGLE);
            MAP_EXT(Y, SQUARE);
            MAP_EXT(PLUS, START);
            MAP_EXT(MINUS, SELECT);
            MAP_EXT(L, LTRIGGER);
            MAP_EXT(R, RTRIGGER);
            MAP_EXT(ZL, ZL);
            MAP_EXT(ZR, ZR);
            MAP_EXT(LEFT, LEFT);
            MAP_EXT(RIGHT, RIGHT);
            MAP_EXT(UP, UP);
            MAP_EXT(DOWN, DOWN);
#undef MAP_EXT
            KPADVec2D left = pro ? k->pro.leftStick : k->classic.leftStick;
            KPADVec2D right = pro ? k->pro.rightStick : k->classic.rightStick;
            if (abs(pad->Lx - 128) < 32 && abs(pad->Ly - 128) < 32) {
                pad->Lx = 128 + stick_axis(left.x);
                pad->Ly = 128 + stick_axis(-left.y);
            }
            if (abs(pad->Rx) < 32 && abs(pad->Ry) < 32) {
                pad->Rx = stick_axis(right.x);
                pad->Ry = stick_axis(-right.y);
            }
        } else if (k->extensionType == WPAD_EXT_CORE || k->extensionType == WPAD_EXT_NUNCHUK
                   || k->extensionType == WPAD_EXT_MPLUS || k->extensionType == WPAD_EXT_MPLUS_NUNCHUK) {
            uint32_t buttons = k->hold;
            if (buttons & (WPAD_BUTTON_A | WPAD_BUTTON_2)) pad->Buttons |= CTRL_BUTTON_CROSS;
            if (buttons & WPAD_BUTTON_B) pad->Buttons |= CTRL_BUTTON_CIRCLE;
            if (buttons & WPAD_BUTTON_1) pad->Buttons |= CTRL_BUTTON_TRIANGLE;
            if (buttons & WPAD_BUTTON_PLUS) pad->Buttons |= CTRL_BUTTON_START;
            if (buttons & WPAD_BUTTON_MINUS) pad->Buttons |= CTRL_BUTTON_SELECT;
            if (buttons & WPAD_BUTTON_LEFT) pad->Buttons |= CTRL_BUTTON_LEFT;
            if (buttons & WPAD_BUTTON_RIGHT) pad->Buttons |= CTRL_BUTTON_RIGHT;
            if (buttons & WPAD_BUTTON_UP) pad->Buttons |= CTRL_BUTTON_UP;
            if (buttons & WPAD_BUTTON_DOWN) pad->Buttons |= CTRL_BUTTON_DOWN;

            if (!platform_ir_valid && k->posValid > 0 && fabsf(k->pos.x) <= 1.f && fabsf(k->pos.y) <= 1.f) {
                platform_ir_valid = true;
                platform_ir_click = (buttons & WPAD_BUTTON_A) != 0;
                platform_ir_x = (int)((k->pos.x + 1.f) * 0.5f * (WIIU_DRC_W - 1));
                platform_ir_y = (int)((k->pos.y + 1.f) * 0.5f * (WIIU_DRC_H - 1));
            }
        }
    }
}

/* ------------------------------------------------------------------------ */
/* threads                                                                  */

typedef struct {
    int (*entry)(SceSize, void *);
    OSThread *thread;
    void *stack;
    unsigned stack_size;
    unsigned arg_size;
    void *arg;
    int priority;
} WiiUThread;

static WiiUThread threads[8];

int wiiu_thread_id(void)
{
    return (int)(uintptr_t)OSGetCurrentThread();
}

static int thread_start(int argc, const char **argv)
{
    WiiUThread *thread = (WiiUThread *)argv;
    (void)argc;
    return thread->entry(thread->arg_size, thread->arg);
}

int sceKernelCreateThread(const char *name, int (*entry)(SceSize, void *), int priority,
                          unsigned stack_size, int attr, void *options)
{
    (void)name; (void)attr; (void)options;
    for (unsigned i = 0; i < sizeof(threads) / sizeof(threads[0]); i++) {
        if (!threads[i].entry) {
            threads[i].entry = entry;
            threads[i].stack_size = stack_size < 64 * 1024 ? 64 * 1024 : stack_size;
            // PSP: lower is more urgent. Wii U: 0 (most) .. 31, the main thread
            // at 16. The audio mixer (0x12) has to win against the game.
            threads[i].priority = priority <= 0x12 ? 10 : 15;
            return i;
        }
    }
    return -1;
}

int sceKernelStartThread(int id, unsigned size, const void *arg)
{
    WiiUThread *thread = &threads[id];
    if (size) {
        thread->arg = malloc(size);
        if (!thread->arg)
            return -1;
        memcpy(thread->arg, arg, size);
    }
    thread->arg_size = size;
    thread->thread = memalign(16, sizeof(OSThread));
    thread->stack = memalign(16, thread->stack_size);
    if (!thread->thread || !thread->stack)
        return -1;
    memset(thread->thread, 0, sizeof(OSThread));
    // the threads the game starts (the audio mixer, the songs' decoding, the
    // loaders) on the third core: the game's own loop is on the second, and in
    // its heaviest moments they starved on it (the music stuttered)
    if (!OSCreateThread(thread->thread, thread_start, 0, (char *)thread,
                        (uint8_t *)thread->stack + thread->stack_size, thread->stack_size,
                        thread->priority, OS_THREAD_ATTRIB_AFFINITY_CPU2))
        return -1;
    OSResumeThread(thread->thread);
    return 0;
}

int sceKernelWaitThreadEnd(int id, void *timeout)
{
    int result = 0;
    (void)timeout;
    if (threads[id].thread)
        OSJoinThread(threads[id].thread, &result);
    return result;
}

void sceKernelDeleteThread(int id)
{
    free(threads[id].arg);
    free(threads[id].thread);
    free(threads[id].stack);
    threads[id] = (WiiUThread){0};
}

/* ------------------------------------------------------------------------ */
/* semaphores                                                               */

static OSSemaphore semaphores[32];
static int semaphore_limit[32];
static unsigned semaphore_count = 1;

int sceKernelCreateSema(const char *name, int attr, int initial, int max, void *options)
{
    (void)name; (void)attr; (void)options;
    if (semaphore_count >= sizeof(semaphores) / sizeof(semaphores[0]))
        return -1;
    unsigned id = semaphore_count++;
    semaphore_limit[id] = max;
    OSInitSemaphore(&semaphores[id], initial);
    return (int)id;
}

int sceKernelWaitSema(int id, int count, void *timeout)
{
    (void)count; (void)timeout;
    OSWaitSemaphore(&semaphores[id]);
    return 0;
}

int sceKernelPollSema(int id, int count)
{
    (void)count;
    return OSTryWaitSemaphore(&semaphores[id]) > 0 ? 0 : -1;
}

int sceKernelSignalSema(int id, int count)
{
    (void)count;
    if (OSGetSemaphoreCount(&semaphores[id]) >= semaphore_limit[id])
        return -1;
    OSSignalSemaphore(&semaphores[id]);
    return 0;
}

/* ------------------------------------------------------------------------ */
/* filesystem                                                               */

// the content folder of the .wuhb: romfs/ with the game's data
static const char *asset_root;

/*
Installed as a title (tools/make_title.py), not run as a .wuhb: the progress
and settings go in the title's own save data, like a Wii U game's; the SD
card folder keeps only what the player adds (external levels, their songs,
map packs) and the log. The first time, what an earlier .wuhb saved on the SD
card is copied over. A .wuhb keeps everything on the SD card
*/
static bool installed;
static char save_dir[64] = WIIU_SAVE_DIR;
static FSAClientHandle fsa = -1;

bool platform_installed(void) { return installed; }
const char *platform_save_dir(void) { return save_dir; }

// written saves only stay once committed (a power-off would lose them)
void platform_saves_written(void)
{
    if (installed && fsa >= 0)
        FSAFlushQuota(fsa, "/vol/save/common");
}

static bool copy_file(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb");
    if (!in)
        return false;
    FILE *out = fopen(to, "wb");
    if (!out) {
        fclose(in);
        return false;
    }
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
        fwrite(buf, 1, n, out);
    fclose(in);
    fclose(out);
    return true;
}

// the files of one folder (not its folders, not the log)
static void copy_folder_files(const char *from, const char *to)
{
    DIR *d = opendir(from);
    if (!d)
        return;
    mkdir(to, 0777);
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_type == DT_DIR || !strcmp(e->d_name, "output.txt") || !strcmp(e->d_name, "log.txt"))
            continue;
        char a[512], b[512];
        snprintf(a, sizeof(a), "%s/%s", from, e->d_name);
        snprintf(b, sizeof(b), "%s/%s", to, e->d_name);
        copy_file(a, b);
    }
    closedir(d);
}

static void mount_save_data(void)
{
    installed = OSGetTitleID() == GD_TITLE_ID;
    if (!installed)
        return;
    SAVEInit();
    if (SAVEInitCommonSaveDir() != SAVE_STATUS_OK) {
        installed = false; // no save data: everything on the SD card, as a .wuhb
        return;
    }
    snprintf(save_dir, sizeof(save_dir), "fs:/vol/save/common");
    FSAInit();
    fsa = FSAAddClient(NULL);

    // the first time: the progress an earlier .wuhb kept on the SD card
    struct stat st;
    char probe[128];
    snprintf(probe, sizeof(probe), "%s/config.json", save_dir);
    if (stat(probe, &st) != 0) {
        snprintf(probe, sizeof(probe), "%s/config.json", WIIU_SAVE_DIR);
        if (stat(probe, &st) == 0) {
            char from[128], to[128];
            copy_folder_files(WIIU_SAVE_DIR, save_dir);
            snprintf(from, sizeof(from), "%s/data", WIIU_SAVE_DIR);
            snprintf(to, sizeof(to), "%s/data", save_dir);
            copy_folder_files(from, to);
            platform_saves_written();
        }
    }
}

void platform_mount_filesystems(void)
{
    mount_save_data();

    static const char *const roots[] = { "fs:/vol/content", WIIU_SAVE_DIR "/content" };
    for (unsigned i = 0; i < sizeof(roots) / sizeof(roots[0]) && !asset_root; i++) {
        char probe[256];
        snprintf(probe, sizeof(probe), "%s/romfs/gfx/ui.psheet", roots[i]);
        FILE *f = fopen(probe, "rb");
        if (f) {
            fclose(f);
            asset_root = roots[i];
        }
    }
}

const char *platform_asset_root(void) { return asset_root; }

bool platform_has_sd(void)
{
    struct stat st;
    return stat("fs:/vol/external01", &st) == 0;
}

/*
The Wii U's own keyboard (nn::swkbd, through SDL2's Wii U port): SDL shows it
on SDL_StartTextInput and draws it over our frames when they're presented.
It needs the GamePad's input (we read the VPAD ourselves: forwarded in
sceCtrlReadBufferPositive, which then hands the game nothing); the text comes
as SDL_TEXTINPUT between the OK start/finish events, a cancel as its own.
*/
static bool kb_open, kb_finished, kb_ok;
static char kb_buf[256];
static SDL_Window *kb_previous_focus;
static Uint32 kb_open_ticks;
static bool kb_seen;

// SDL2's Wii U backend attaches the input form to its keyboard focus.
// This static SDL build exports the focus setter used by its video drivers.
extern int SDL_SetKeyboardFocus(SDL_Window *window);

// SDL2 draws the native keyboard on both renderers. The game draws its own
// prompt on the TV, so leave only SDL2's GamePad keyboard draw active.
void __wrap__ZN2nn5swkbd6DrawTVEv(void) {}

void platform_swkbd_open(const char *hint, const char *initial, bool numpad)
{
    SDL_EventState(SDL_SYSWMEVENT, SDL_ENABLE);
    SDL_WiiUSetSWKBDHintText(hint);
    SDL_WiiUSetSWKBDInitialText(initial && initial[0] ? initial : NULL);
    SDL_WiiUSetSWKBDShowWordSuggestions(SDL_FALSE);
    SDL_WiiUSetSWKBDKeyboardMode(numpad ? SDL_WIIU_SWKBD_KEYBOARD_MODE_NUMPAD
                                       : SDL_WIIU_SWKBD_KEYBOARD_MODE_FULL);
    kb_buf[0] = '\0';
    kb_finished = kb_ok = false;
    kb_open = true;
    kb_seen = false;
    kb_open_ticks = SDL_GetTicks();
    kb_previous_focus = SDL_GetKeyboardFocus();
    SDL_SetKeyboardFocus(platform_gamepad_window());
    SDL_StartTextInput();
}

void platform_swkbd_close(void)
{
    if (!kb_open) return;
    kb_open = false;
    SDL_StopTextInput();
    SDL_SetKeyboardFocus(kb_previous_focus);
}

// 0: still open; 1: OK; -1: cancelled; -2: the GamePad form did not open.
int platform_swkbd_poll(char *out, size_t size)
{
    platform_exit_requested();  // the events
    if (!kb_finished) {
        if (SDL_IsScreenKeyboardShown(platform_gamepad_window())) kb_seen = true;
        if (kb_seen || SDL_GetTicks() - kb_open_ticks < 1000) return 0;
        platform_swkbd_close();
        return -2;
    }
    platform_swkbd_close();
    if (!kb_ok) return -1;
    snprintf(out, size, "%s", kb_buf);
    return 1;
}

// the system said the app is closing (HOME -> close, or after SYSLaunchMenu)
static bool system_quit;

bool platform_exit_requested(void)
{
    // SDL runs the HOME menu and the exit through ProcUI; this keeps it fed
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT)
            system_quit = true;
        else if (event.type == SDL_TEXTINPUT && kb_open)
            strncat(kb_buf, event.text.text, sizeof(kb_buf) - strlen(kb_buf) - 1);
        else if (event.type == SDL_SYSWMEVENT && kb_open && event.syswm.msg) {
            unsigned e = event.syswm.msg->msg.wiiu.event;
            if (e == SDL_WIIU_SYSWM_SWKBD_OK_START_EVENT) kb_buf[0] = '\0';
            else if (e == SDL_WIIU_SYSWM_SWKBD_OK_FINISH_EVENT) kb_finished = kb_ok = true;
            else if (e == SDL_WIIU_SYSWM_SWKBD_CANCEL_EVENT) kb_finished = true;
        }
    }
    return system_quit;
}

/*
Before the program ends. The system has to be the one closing it: quitting
from the game's own menu asks it to go back to the Wii U Menu and waits,
still answering it (through SDL's ProcUI), until it says the app is closing.
Ending without that left the Wii U Menu's screen waiting forever
*/
void platform_finish_exit(void)
{
    platform_trace(system_quit ? "closing (the system asked)" : "closing (quit from the game)");
    if (system_quit)
        return;
    SYSLaunchMenu();
    platform_trace("asked for the Wii U Menu");
    while (!platform_exit_requested())
        OSSleepTicks(OSMillisecondsToTicks(10));
    platform_trace("the system is closing the app");
}

// the main loop is over: closing (gfx.c leaves the GPU alone from here)
static bool closing;
bool platform_closing(void) { return closing; }
void platform_begin_exit(void)
{
    closing = true;
    platform_trace("the game's loop ended");
}

// the very end: SDL hands the app back to the system (ProcUI) as it quits;
// returning without it left the Wii U Menu waiting forever
void platform_final_exit(void)
{
    platform_trace("SDL_Quit");
    SDL_Quit();
    platform_trace("done, returning to the system");
}

// the steps of starting and closing, in trace.txt next to the saves on the SD
// card (the console shows nothing meanwhile: this says how far it got)
void platform_trace(const char *step)
{
    static bool started;
    FILE *f = fopen(WIIU_SAVE_DIR "/trace.txt", started ? "a" : "w");
    started = true;
    if (!f)
        return;
    fprintf(f, "%10llu ms  %s\n", (unsigned long long)(wiiu_time_us() / 1000), step);
    fclose(f);
}

/* ------------------------------------------------------------------------ */
/* boot errors: plain text on both screens until HOME or +                  */

void platform_boot_error(const char *message, const char *detail)
{
    OSScreenInit();
    uint32_t tv_size = OSScreenGetBufferSizeEx(SCREEN_TV);
    uint32_t drc_size = OSScreenGetBufferSizeEx(SCREEN_DRC);
    void *tv = memalign(0x100, tv_size), *drc = memalign(0x100, drc_size);
    if (!tv || !drc)
        return;
    OSScreenSetBufferEx(SCREEN_TV, tv);
    OSScreenSetBufferEx(SCREEN_DRC, drc);
    OSScreenEnableEx(SCREEN_TV, TRUE);
    OSScreenEnableEx(SCREEN_DRC, TRUE);

    for (;;) {
        for (int screen = SCREEN_TV; screen <= SCREEN_DRC; screen++) {
            OSScreenClearBufferEx(screen, 0x00000000);
            OSScreenPutFontEx(screen, 2, 2, "Geometry Dash");
            OSScreenPutFontEx(screen, 2, 4, message);
            if (detail)
                OSScreenPutFontEx(screen, 2, 5, detail);
            OSScreenPutFontEx(screen, 2, 7, "Press + or HOME to exit.");
        }
        DCFlushRange(tv, tv_size);
        DCFlushRange(drc, drc_size);
        OSScreenFlipBuffersEx(SCREEN_TV);
        OSScreenFlipBuffersEx(SCREEN_DRC);

        SceCtrlData pad;
        sceCtrlPeekBufferPositive(&pad, 1);
        if ((pad.Buttons & CTRL_BUTTON_START) || platform_exit_requested())
            break;
        OSSleepTicks(OSMillisecondsToTicks(16));
    }
    free(tv);
    free(drc);
}

void platform_missing_assets(void)
{
    platform_boot_error("The game's data is missing.",
                        "Rebuild the .wuhb with its content folder (make).");
}
