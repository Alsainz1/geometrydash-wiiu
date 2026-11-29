#pragma once
#include <3ds.h>

// the scan's animation, seconds: darken, logo bounce + sparkles, shrink
#define AMIIBO_ANIM_LEN 3.0f

// the title screen opened / left: the GamePad's NFC reader on / off
void amiibo_start(void);
void amiibo_stop(void);
// each frame: true once the animation ended (show the popup then)
bool amiibo_update(float dt, u32 kHeld);
bool amiibo_active(void);
// over the menu, in the touch screen's coordinates
void amiibo_draw(void);
