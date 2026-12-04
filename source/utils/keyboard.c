#include "keyboard.h"
#include <citro2d.h>
#include <stdint.h>
#include <string.h>
#include "main.h"
#include "compat.h"
#include "fonts/bigFont.h"
#include "menus/core/ui_element.h"
#include "menus/core/ui_screen.h"
#include "menus/components/ui_label.h"
#include "platform.h"
#include "menus/settings.h"
#include "easing.h"
#include "utils/gfx.h"

static UIScreen kb_screen = { .isBottom = true };
static char kb_text[64];
static size_t kb_limit;
static bool kb_done, kb_accept, kb_caps;
static UILabel *kb_preview;

static void kb_refresh(void) {
    if (kb_preview) ui_label_set_text(kb_preview, kb_text);
}

static void kb_put(char ch) {
    size_t len = strlen(kb_text);
    if (len >= kb_limit || len + 1 >= sizeof(kb_text)) return;
    kb_text[len] = ch;
    kb_text[len + 1] = 0;
    kb_refresh();
}

static void kb_key(UIElement *e) {
    int ch = (int)(intptr_t) e->userdata;
    if (kb_caps && ch >= 'a' && ch <= 'z') ch -= 32;
    if (!kb_caps && ch >= 'A' && ch <= 'Z') ch += 32;
    if (ch) kb_put((char) ch);
}

static void kb_space(UIElement *e) { (void)e; kb_put(' '); }

static void kb_back(UIElement *e) {
    (void)e;
    size_t len = strlen(kb_text);
    if (len) kb_text[len - 1] = 0;
    kb_refresh();
}

static void kb_ok(UIElement *e) { (void)e; kb_accept = true; kb_done = true; }
static void kb_cancel(UIElement *e) { (void)e; kb_accept = false; kb_done = true; }

void draw_gamepad_keyboard(UIScreen *keyboard) {
    // In merged layouts, draw after the deferred menu layers too.
    bool merged = psp_view == PSP_VIEW_MERGED;
    float dx = 0.f, dy = 0.f, scale = 1.f;
    if (merged) psp_get_merge(&dx, &dy, &scale);
    float x = (SCREEN_WIDTH / 2.f - dx) / scale;
    float y = (SCREEN_HEIGHT / 2.f - dy) / scale;
    C2D_ViewReset();
    C2D_SceneBegin(merged ? bot : top);
    PSP_DisplayOnly(PSP_DISPLAY_TV);
    C2D_DrawRectSolid(-dx / scale, -dy / scale, 0, SCREEN_WIDTH / scale,
                      SCREEN_HEIGHT / scale, C2D_Color32(0, 0, 0, 255));
    // a blue GD popup (GJ_square02) with the GamePad's picture over the text;
    // it pops in (the menus' elastic zoom) each time the keyboard opens
    static u64 last_ms;
    static float pop_t;
    u64 now = osGetTime();
    if (now - last_ms > 250) pop_t = 0.f;  // not drawn just before: a new keyboard
    else pop_t += (now - last_ms) / 1000.f;
    last_ms = now;
    float pop = pop_t < 0.5f ? easeValue(ELASTIC_OUT, 0.f, 1.f, pop_t, 0.5f, 0.6f) : 1.f;
    float s = pop / scale;
    if (window_sheet && pop > 0.f) {
        C2D_Image square = C2D_SpriteSheetGetImage(window_sheet, 6);  // GJ_square02
        if (square.tex)
            draw_9_slice(square, x, y, s, s, 300, 170, square.subtex->width / 3.f,
                         C2D_Color32(255, 255, 255, 255));
    }
    if (extras_sheet && pop > 0.f) {
        C2D_Sprite pad;
        C2D_SpriteFromSheet(&pad, extras_sheet, 6);  // wiiu_gamepad.png
        C3D_TexSetFilter(pad.image.tex, GPU_LINEAR, GPU_LINEAR);
        C2D_SpriteSetCenter(&pad, 0.5f, 0.5f);
        C2D_SpriteSetPos(&pad, x, y - 22.f * s);
        C2D_SpriteSetScale(&pad, s, s);  // 180x95 in the 320x240 view
        C2D_DrawSprite(&pad);
    }
    if (pop > 0.f)
        draw_text(&bigFont_fontCharset, &bigFont_sheet, x, y + 52.f * s, 0.44f * s,
                  0.44f * s, 0.5f, false, "Please type in your GamePad.");
    if (!merged) C2D_SceneBegin(bot);
    PSP_DisplayOnly(PSP_DISPLAY_GAMEPAD);
    C2D_DrawRectSolid(-320.f, -240.f, 0, 960.f, 720.f, C2D_Color32(0, 0, 0, 255));
    PSP_GamePadCursorThisFrame();
    if (keyboard) ui_screen_draw(keyboard);
    PSP_DisplayOnly(PSP_DISPLAY_BOTH);
}

// In-game keyboard for environments where the system keyboard misses touch input.
static SwkbdButton read_text_gd(char *text, char *title, int limit) {
    (void)title;
    static UIAction acts[] = {
        { "key", kb_key }, { "space", kb_space }, { "back", kb_back },
        { "ok", kb_ok }, { "cancel", kb_cancel },
    };
    snprintf(kb_text, sizeof(kb_text), "%s", text ? text : "");
    kb_limit = limit > 0 ? (size_t) limit : sizeof(kb_text) - 1;
    kb_done = kb_accept = false;
    kb_caps = true;

    ui_load_screen(&kb_screen, acts, sizeof(acts) / sizeof(acts[0]), "romfs:/menus/keyboard.txt");
    ui_screen_open(&kb_screen, ANIM_ZOOM);
    kb_preview = (UILabel *) ui_get_element_by_tag(&kb_screen, "name_preview");
    // the letter keys carry their character in their tag (k_Q, k_A, k_0...)
    for (size_t i = 0; i < kb_screen.count; i++) {
        UIElement *el = kb_screen.elements[i];
        if (el->tag[0][0] == 'k' && el->tag[0][1] == '_' && el->tag[0][2]) {
            ui_element_set_userdata(el, (void *) (intptr_t) (unsigned char) el->tag[0][2]);
            el->userdata_destroy = NULL;  // not a heap pointer
        }
    }
    kb_refresh();

    while (!kb_done && aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_R) kb_caps = !kb_caps;
        if (hidKeysDown() & KEY_Y) kb_back(NULL);  // Y deletes (Square on the PSP)

        UIInput touch;
        touchPosition tp;
        hidTouchRead(&tp);
        touch.touchPosition = tp;
        touch.did_something = false;
        touch.interacted = false;
        ui_screen_update(&kb_screen, &touch);

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        draw_gamepad_keyboard(&kb_screen);
        C3D_FrameEnd(0);
    }
    ui_unload_screen(&kb_screen);
    kb_preview = NULL;

    if (!kb_accept) return SWKBD_BUTTON_LEFT;
    if (text) {
        // the caller's buffer holds limit + 1 (swkbd's convention)
        snprintf(text, limit > 0 ? (size_t) limit + 1 : sizeof(kb_text), "%s", kb_text);
    }
    return SWKBD_BUTTON_CONFIRM;
}

/* the Wii U's own keyboard (SDL2's nn::swkbd) on the GamePad; OK gives the text, B/Cancel leaves it as it was.
   An ID ("Level ID...") gets the number pad */
SwkbdButton read_text(char *text, char *title, int limit) {
    if (settingsState.gameKeyboard)
        return read_text_gd(text, title, limit);
    bool numpad = title && strstr(title, "ID") && limit <= 12;
    platform_swkbd_open(title ? title : "", text ? text : "", numpad);
    char got[256] = "";
    int r = 0;
    while (aptMainLoop() && !(r = platform_swkbd_poll(got, sizeof(got)))) {
        hidScanInput();  // feeds the keyboard
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        draw_gamepad_keyboard(NULL);
        C3D_FrameEnd(0);
    }
    platform_swkbd_close();
    hidScanInput();  // the button that closed it doesn't also press a menu one
    if (r == -2) return read_text_gd(text, title, limit);
    if (r != 1) return SWKBD_BUTTON_LEFT;
    if (text) snprintf(text, limit > 0 ? (size_t) limit + 1 : sizeof(got), "%s", got);
    return SWKBD_BUTTON_CONFIRM;
}
