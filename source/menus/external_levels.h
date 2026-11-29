#pragma once

extern bool external_start_level;
// opened from the Extras screen: back goes there instead of the creator menu
extern bool external_from_extras;
// the level came from the search page: back (or out of it) goes to the search
// results again, not to the saved levels
extern bool external_from_search;
// the map packs: the same browser, on the map packs' folder
extern bool external_mappacks_mode;
extern bool external_saved_mode;

void external_levels_open_file(const char *path);
void external_levels_loop();
