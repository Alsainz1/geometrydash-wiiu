#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include "main.h"
#include "graphics.h"
#include "platform.h"
#include "menus/core/ui_screen.h"
#include "menus/components/ui_label.h"
#include "menus/components/ui_progress_bar.h"
#include "utils/keyboard.h"
#include "utils/online.h"
#include "compat.h"
#include "download_level.h"

// the download's screen (menus/download_progress.txt): what it's doing, GD's
// progress bar, the percent; B asks first (menus/download_cancel.txt). Drawn
// at most 30 times a second: a frame waits for the retrace
static UIScreen dl_screen = { .isBottom = true };
static UIScreen dl_cancel = { .isBottom = true };
static int dl_answer;  // the cancel popup: 0 open, 1 no, 2 yes

static void dl_no(UIElement *e) { (void)e; dl_answer = 1; }
static void dl_yes(UIElement *e) { (void)e; dl_answer = 2; }

static void dl_frame(bool with_popup) {
    psp_loading_screen = true;
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
    C2D_SceneBegin(bot);
    ui_screen_draw(&dl_screen);
    if (with_popup) ui_screen_draw(&dl_cancel);
    C3D_FrameEnd(0);
    psp_loading_screen = false;
}

static void dl_screens(bool load) {
    static UIAction no_actions[] = { { "none", NULL } };
    if (load) {
        ui_load_screen(&dl_screen, no_actions, 0, "romfs:/menus/download_progress.txt");
        ui_progress_bar_set_tint((UIProgressBar *) ui_get_element_by_tag(&dl_screen, "bar"), C2D_Color32(50, 190, 240, 255));
    } else {
        ui_unload_screen(&dl_screen);
    }
}

// The download waits while the user answers.
static int dl_confirm(const char *layout) {
    static UIAction cancel_actions[] = { { "no", dl_no }, { "yes", dl_yes } };
    ui_load_screen(&dl_cancel, cancel_actions, 2, layout);
    ui_screen_open(&dl_cancel, ANIM_ZOOM);
    dl_answer = 0;
    hidScanInput();  // the B that opened it doesn't also answer it
    while (!dl_answer && aptMainLoop()) {
        hidScanInput();
        UIInput touch;
        touchPosition tp;
        hidTouchRead(&tp);
        touch.touchPosition = tp;
        touch.did_something = false;
        touch.interacted = false;
        ui_screen_update(&dl_cancel, &touch);
        dl_frame(true);
    }
    ui_unload_screen(&dl_cancel);
    return dl_answer;
}

static bool download_progress(const char *status, float percent, size_t got, size_t total) {
    static u64 last_draw;
    hidScanInput();
    if ((hidKeysDown() & KEY_B) && dl_confirm("romfs:/menus/download_cancel.txt") == 2) return false;
    u64 now = osGetTime();
    if (now - last_draw < 33 && percent < 100.f) return true;
    last_draw = now;

    char line[96];
    if (total) snprintf(line, sizeof(line), "%d%%  (%u / %u KB)", (int)percent, (unsigned)(got / 1024), (unsigned)(total / 1024));
    else snprintf(line, sizeof(line), "%d%%  (%u KB)", (int)percent, (unsigned)(got / 1024));
    UILabel *st = (UILabel *) ui_get_element_by_tag(&dl_screen, "status");
    UILabel *pc = (UILabel *) ui_get_element_by_tag(&dl_screen, "percent");
    UIProgressBar *bar = (UIProgressBar *) ui_get_element_by_tag(&dl_screen, "bar");
    if (st) ui_label_set_text(st, status);
    if (pc) ui_label_set_text(pc, line);
    if (bar) { bar->max_value = 100; bar->value = percent; }
    dl_frame(false);
    return true;
}

static bool confirm_newer_level(void) {
    return dl_confirm("romfs:/menus/download_22_warning.txt") == 2;
}

bool download_by_id(char *msg, size_t size, int *saved_id) {
    *saved_id = 0;
    char text[16] = "";
    if (read_text(text, "Level ID to download:", 10) != SWKBD_BUTTON_CONFIRM) return false;
    char *end;
    long long id = strtoll(text, &end, 10);
    if (*end || id <= 0 || id > INT_MAX) {
        snprintf(msg, size, "Enter a valid level ID.");
        return true;
    }

    download_selected_level((int)id, msg, size, saved_id);
    return true;
}

void download_selected_level(int id, char *msg, size_t size, int *saved_id) {
    *saved_id = 0;
    char trace[80];
    snprintf(trace, sizeof(trace), "online: download requested for %d", id);
    platform_trace(trace);
    dl_screens(true);
    platform_trace("online: progress screen loaded");
    dl_frame(false);
    online_set_progress(download_progress);
    bool saved;
    online_download_level(id, msg, size, confirm_newer_level, &saved);
    platform_trace("online: transfer returned");
    if (saved) *saved_id = id;
    online_set_progress(NULL);
    dl_screens(false);
    snprintf(trace, sizeof(trace), "online: download finished for %d (saved=%d)", id, saved);
    platform_trace(trace);
}

int download_selected_song(int song_id, char *msg, size_t size) {
    dl_screens(true);
    dl_frame(false);
    online_set_progress(download_progress);
    int result = online_download_song(song_id, msg, size);
    online_set_progress(NULL);
    dl_screens(false);
    return result;
}
