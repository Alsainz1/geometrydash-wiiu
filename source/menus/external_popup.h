#pragma once
#include <3ds.h>

enum ExternalPopupResult {
    EXTERNAL_POPUP_OPEN,
    EXTERNAL_POPUP_CLOSED,
    EXTERNAL_POPUP_DELETED
};

bool external_popup_init(void);
bool external_level_is_saved(const char *gmd);
int external_level_difficulty_face(int stars);
bool external_popup_fullscreen(void);
void external_popup_close(bool keep_progress);
int external_popup_loop();

void external_popup_draw_top();
void external_popup_draw_bot();
