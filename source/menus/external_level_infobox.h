#pragma once
#include <3ds.h>
#include "save/saving.h"

void external_level_infobox_init(const char *level_name, const LevelData *data);
int external_level_infobox_loop();

void external_level_infobox_draw();
