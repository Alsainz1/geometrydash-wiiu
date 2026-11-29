#pragma once
#include "menus/core/ui_screen.h"

typedef struct {
    const char *name, *creator, *downloads, *likes;
    int face, stars, length, progress;
    bool needs_download;
} LevelRow;

UIElement *create_level_row(const UIContext *ctx, float width, int index, const LevelRow *data,
                            UIActionFn action, void *userdata, void (*destroy)(void *));
