#pragma once
#include <3ds.h>

enum ExternalPopupResult {
    EXTERNAL_POPUP_OPEN,
    EXTERNAL_POPUP_CLOSED,
    EXTERNAL_POPUP_DELETED
};

bool external_popup_init(void);
bool external_level_is_saved(const char *gmd);
// the name a level's progress is saved under: a level downloaded from
// RobTop's servers by its ID ("online_<id>"), any other .gmd by its name and
// creator ("ext_<name>_<creator>"). Downloaded levels all have the creator
// "RobTop servers", so by name two levels called the same shared one progress
void external_level_progress_key(const char *gmd, const char *name, const char *creator,
                                 char *out, size_t size);
// the same for a search result: by its ID
void online_level_progress_key(int id, char *out, size_t size);
int external_level_difficulty_face(int stars);
bool external_popup_fullscreen(void);
void external_popup_close(bool keep_progress);
int external_popup_loop();

void external_popup_draw_top();
void external_popup_draw_bot();
