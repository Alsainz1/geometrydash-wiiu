#pragma once
#include <stddef.h>
#include <stdbool.h>

// a level from RobTop's servers by ID (README: Online levels)
enum {
    ONLINE_OK = 0,
    ONLINE_NO_NETWORK,
    ONLINE_SERVER_ERROR,
    ONLINE_NOT_FOUND,
    ONLINE_SAVE_FAILED,
    ONLINE_SONG_FAILED, // the level was saved, its song wasn't
    ONLINE_CANCELLED,   // B during the download
};
#define ONLINE_HTTP_CANCELLED (-10)

// called while data comes in: the stage ("Downloading the level..."), the
// whole download's percent (a level: 0-90, its song's info 90-100; a song:
// its info 0-5, the song 5-100), this request's bytes so far and its size
// (0: unknown). Return false to cancel
typedef bool (*OnlineProgressFn)(const char *status, float percent, size_t got, size_t total);
void online_set_progress(OnlineProgressFn cb);

// writes external_levels/<id>.gmd, with its song's name, artist and size
// (kWiiUSongName, kWiiUSongArtist, kWiiUSongSize) but not the song itself;
// msg says how it went
int online_download_level(int id, char *msg, size_t msg_size, bool (*confirm_newer)(void), bool *saved);
// writes saved_songs/<song>.mp3 (the level page's Download button)
int online_download_song(int song_id, char *msg, size_t msg_size);

#define ONLINE_SEARCH_PAGE_SIZE 10
typedef struct {
    int id;
    int difficulty_face;
    int stars, length;
    char name[96];
    char creator[48];
    char downloads[16], likes[16];
    int game_version;  // key 13: 21 = 2.1, 22 = 2.2 (the last upload's)
} OnlineSearchResult;

typedef struct {
    int type, difficulty, length, song;
    bool rated, featured, original, custom_song;
    bool show_22;  // "Show 2.2 Levels" (off: levels uploaded in 2.2 are left out)
    bool coins, two_player, no_star;  // Advanced Options (GD's coins, twoPlayer, noStar)
} OnlineSearchFilters;

int online_search_levels(const char *query, const OnlineSearchFilters *filters, int page,
                         OnlineSearchResult results[ONLINE_SEARCH_PAGE_SIZE],
                         int *count, bool *has_next, int *total, int *offset);
void online_cache_level_author(int id, const char *name);
char *online_level_display_author(const char *gmd);
