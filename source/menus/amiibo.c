/* Wii U: an amiibo on the GamePad's NFC reader, on the title screen only.

The reader is polled with nfc.rpl (NFCInit / NFCDetect / NFCProc) while the
main menu is up. A tag (any NFC tag: the amiibo's own data isn't read yet)
plays assets/romfs/sfx/amiibo.wav, darkens the screen, bounces the amiibo
logo in with square sparkles, shrinks it away, then main_menu.c shows the
"not implemented yet" popup. ZL+ZR together on the title screen fakes a scan
(Cemu may not emulate raw NFC).
*/
#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <nfc/nfc.h>
#include "amiibo.h"
#include "easing.h"
#include "math_helpers.h"
#include "wav_player.h"

#define NFC_CHAN VPAD_CHAN_0
#define SPARKS 40
#define DROP_TIME 1.1f  // the fall and its bounces

static bool nfc_on, detecting;
static volatile bool tag_seen;
static bool sound_loaded;
static SFX amiibo_sound;
static C2D_SpriteSheet logo_sheet;

static bool active;
static float t;  // seconds since the scan
static struct { float x, y, vx, vy, size, life; u32 color; } sparks[SPARKS];

static void detect_cb(VPADChan chan, NFCError error, NFCUid *uid, BOOL readOnly,
                      BOOL hasLockedData, NFCNDEFFlags flags, void *ctx) {
    (void)chan; (void)uid; (void)readOnly; (void)hasLockedData; (void)flags; (void)ctx;
    detecting = false;
    if (error == 0) tag_seen = true;
}

void amiibo_start(void) {
    if (!nfc_on && NFCInit(NFC_CHAN) == 0) nfc_on = true;
    detecting = false;
    tag_seen = false;
    if (!sound_loaded) sound_loaded = load_wav("romfs:/sfx/amiibo.wav", &amiibo_sound);
    if (!logo_sheet) logo_sheet = C2D_SpriteSheetLoad("romfs:/gfx/amiibo.t3x");
}

void amiibo_stop(void) {
    if (nfc_on) {
        NFCAbort(NFC_CHAN, NULL, NULL);
        NFCShutdown(NFC_CHAN);
        nfc_on = false;
    }
    detecting = false;
    active = false;
}

static void begin(void) {
    // the logo's six colors
    const u32 colors[6] = {
        C2D_Color32(230, 0, 18, 255), C2D_Color32(172, 202, 0, 255), C2D_Color32(0, 174, 239, 255),
        C2D_Color32(0, 137, 100, 255), C2D_Color32(245, 171, 0, 255), C2D_Color32(200, 0, 130, 255),
    };
    active = true;
    t = 0;
    if (sound_loaded) play_sfx(&amiibo_sound, 2);
    for (int i = 0; i < SPARKS; i++) {
        float a = random_float(0, 6.2831853f), v = random_float(60, 190);
        sparks[i].x = 160;
        sparks[i].y = 120;  // from the logo
        sparks[i].vx = cosf(a) * v;
        sparks[i].vy = sinf(a) * v;
        sparks[i].size = random_float(3, 7);
        sparks[i].life = random_float(0.9f, 1.8f);
        sparks[i].color = colors[i % 6];
    }
}

bool amiibo_update(float dt, u32 kHeld) {
    if (nfc_on) {
        NFCProc(NFC_CHAN);
        if (!detecting && !active && NFCDetect(NFC_CHAN, 1000, detect_cb, NULL) == 0) detecting = true;
    }
    bool fake = (kHeld & KEY_ZL) && (kHeld & KEY_ZR);
    static bool fake_old;
    bool fake_pressed = fake && !fake_old;
    fake_old = fake;
    if (!active && (tag_seen || fake_pressed)) {
        tag_seen = false;
        begin();
    }
    if (!active) return false;
    t += dt;
    for (int i = 0; i < SPARKS; i++) {
        sparks[i].x += sparks[i].vx * dt;
        sparks[i].y += sparks[i].vy * dt;
        sparks[i].vx *= 0.97f;
        sparks[i].vy = sparks[i].vy * 0.97f + 40.f * dt;
    }
    if (t >= AMIIBO_ANIM_LEN) {
        active = false;
        tag_seen = false;
        return true;  // done: the popup now
    }
    return false;
}

bool amiibo_active(void) { return active; }

// the touch screen's coordinates (merged over the top screen: past 0..320 too)
void amiibo_draw(void) {
    if (!active) return;
    float dark = t < 0.25f ? t / 0.25f : 1.f;
    C2D_DrawRectSolid(-80, -20, 0, 480, 280, C2D_Color32(0, 0, 0, (u8)(170 * dark)));

    // the sparkles: out from behind the logo, fading
    for (int i = 0; i < SPARKS; i++) {
        float age = t - DROP_TIME / 2.75f;  // from the first impact
        if (age <= 0 || age > sparks[i].life) continue;
        float k = 1.f - age / sparks[i].life;
        u32 c = (sparks[i].color & 0x00FFFFFF) | ((u32)(255 * k) << 24);
        float s = sparks[i].size * (0.5f + 0.5f * k);
        C2D_DrawRectSolid(sparks[i].x - s / 2, sparks[i].y - s / 2, 0, s, s, c);
    }

    // the logo: dropped from above, bounces like a ball until it rests,
    // holds, then shrinks to nothing
    float y = 120.f;  // in the middle: it bounces in by its size, like a ball dropped onto the screen
    float scale = t < DROP_TIME ? easeValue(BOUNCE_OUT, 0.f, 1.f, t, DROP_TIME, 0.f) : 1.f;
    if (t >= AMIIBO_ANIM_LEN - 0.5f)
        scale = easeValue(EASE_IN, 1.f, 0.f, t - (AMIIBO_ANIM_LEN - 0.5f), 0.5f, 2.f);
    if (scale < 0) scale = 0;
    if (logo_sheet && scale > 0) {
        C2D_Sprite spr = { 0 };
        C2D_SpriteFromSheet(&spr, logo_sheet, 0);
        C3D_TexSetFilter(spr.image.tex, GPU_LINEAR, GPU_LINEAR);
        C2D_SpriteSetCenter(&spr, 0.5f, 0.5f);
        C2D_SpriteSetPos(&spr, 160, y);
        C2D_SpriteSetScale(&spr, 0.6f * scale, 0.6f * scale);
        C2D_DrawSprite(&spr);
    }
}
