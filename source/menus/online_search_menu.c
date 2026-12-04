#include <3ds.h>
#include <citro2d.h>
#include <dirent.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <unistd.h>
#include "level_loading.h"
#include "main.h"
#include "graphics.h"
#include "menus/components/ui_button.h"
#include "menus/components/ui_checkbox.h"
#include "menus/components/ui_list.h"
#include "menus/level_row.h"
#include "save/saving.h"
#include "menus/components/ui_label.h"
#include "menus/core/ui_screen.h"
#include "menus/download_level.h"
#include "menus/external_levels.h"
#include "menus/external_popup.h"
#include "state.h"
#include "utils/gfx.h"
#include "utils/keyboard.h"
#include "utils/json_config.h"
#include "utils/online.h"

static UIScreen screen = { .isBottom = true };
static UIScreen background;
static UIScreen advanced = { .isBottom = true };
static OnlineSearchResult results[ONLINE_SEARCH_PAGE_SIZE];
static OnlineSearchFilters filters, submitted_filters;
enum { SEARCH_QUERY_MAX = 20 };
static char query[SEARCH_QUERY_MAX + 1], submitted_query[SEARCH_QUERY_MAX + 1];
static int count, page, download_id;
static int result_total, result_offset;
static bool has_next, exit_pending, showing_results;
static char level_to_open[sizeof(state.custom_level_path)];
static char local_paths[ONLINE_SEARCH_PAGE_SIZE][sizeof(state.custom_level_path)];
static enum { SEARCH_IDLE, EDIT_QUERY, SEARCH, PREV, NEXT, SONG, GET_ID, DOWNLOAD, REFRESH, BACK_FROM_RESULTS } pending;

static const int difficulties[] = {0, -1, 1, 2, 3, 4, 5, -2, -3};
static const char *const difficulty_names[] = {
    "Any difficulty", "NA", "Easy", "Normal", "Hard", "Harder", "Insane", "Demon", "Auto"
};
static const char *const length_names[] = {"Any length", "Tiny", "Short", "Medium", "Long", "XL"};
// the quick searches in the layout's order (GD's types): Downloads, Likes,
// Featured / Trending, Recent, Magic / Awarded, Followed, Friends
static const int quick_search_types[] = {1, 2};  // Downloads, Likes
static bool adv_open;
// coming back from a level opened here: the same results, not a fresh page
static bool resume;
static int difficulty_index, rating_index, quick_search_type;

static void button_text(const char *tag, const char *text) {
    UIButton *button = (UIButton *)ui_get_element_by_tag(&screen, tag);
    if (button) ui_button_set_text(button, text);
}

static void label_text(const char *tag, const char *text) {
    ui_label_set_text((UILabel *)ui_get_element_by_tag(&screen, tag), text);
}

static void set_opacity(const char *tag, float opacity) {
    UIElement *e = ui_get_element_by_tag(&screen, tag);
    if (e) e->opacity = opacity;
}

static void refresh_filters(void) {
    label_text("query_text", *query ? query : "Enter a level or ID");
    // GD's look: the picked difficulty and length bright, the rest dim (all
    // bright when none is picked)
    for (int i = 1; i <= 8; i++) {
        char tag[16];
        float o = (!difficulty_index || difficulty_index == i) ? 1.f : 0.4f;
        snprintf(tag, sizeof(tag), "diff%d", i);
        set_opacity(tag, o);
        snprintf(tag, sizeof(tag), "difflabel%d", i);
        set_opacity(tag, o);
    }
    for (int i = 0; i < 5; i++) {
        char tag[16];
        snprintf(tag, sizeof(tag), "lenlabel%d", i);
        set_opacity(tag, filters.length == i ? 1.f : 0.45f);
    }
    UIButton *star = (UIButton *)ui_get_element_by_tag(&screen, "star");
    if (star) ui_button_set_image(star, filters.rated ? 184 : 185, 0);
    button_text("show22", filters.show_22 ? "Show 2.2 Levels: On" : "Show 2.2 Levels: Off");
    (void)length_names;
    (void)difficulty_names;
    // Advanced Options' checkboxes, and the song picked (beside "Song")
    static const struct { const char *tag; size_t offset; } checks[] = {
        { "chk_original", offsetof(OnlineSearchFilters, original) },
        { "chk_featured", offsetof(OnlineSearchFilters, featured) },
        { "chk_coins", offsetof(OnlineSearchFilters, coins) },
        { "chk_two_player", offsetof(OnlineSearchFilters, two_player) },
        { "chk_no_star", offsetof(OnlineSearchFilters, no_star) },
        { "chk_show22", offsetof(OnlineSearchFilters, show_22) },
    };
    for (size_t i = 0; i < sizeof(checks) / sizeof(checks[0]); i++) {
        UICheckBox *box = (UICheckBox *)ui_get_element_by_tag(&advanced, checks[i].tag);
        if (box) ui_set_checkbox_checked(box, *(bool *)((char *)&filters + checks[i].offset));
    }
    UICheckBox *song_box = (UICheckBox *)ui_get_element_by_tag(&advanced, "chk_song");
    if (song_box) ui_set_checkbox_checked(song_box, filters.song != 0);
    char song[48] = "Song";
    if (filters.song) snprintf(song, sizeof(song), "Song (%s %d)",
                               filters.custom_song ? "custom" : "official", filters.song);
    ui_label_set_text((UILabel *)ui_get_element_by_tag(&advanced, "song_label"), song);
}

static void pick(UIElement *e);

static void find_local_results(void) {
    int missing = count;
    memset(local_paths, 0, sizeof(local_paths));
    for (int i = 0; i < count; i++) {
        snprintf(local_paths[i], sizeof(local_paths[i]), USER_LEVELS_DIR "/%d.gmd", results[i].id);
        if (access(local_paths[i], F_OK) == 0) missing--;
        else local_paths[i][0] = '\0';
    }
    if (!missing) return;

    DIR *directory = opendir(USER_LEVELS_DIR);
    if (!directory) return;
    struct dirent *entry;
    while (missing && (entry = readdir(directory))) {
        const char *extension = strrchr(entry->d_name, '.');
        if (!extension || strcmp(extension, ".gmd") != 0) continue;
        char *numeric_end;
        strtol(entry->d_name, &numeric_end, 10);
        if (numeric_end == extension) continue; // already checked the standard ID filenames
        char path[sizeof(level_to_open)];
        int length = snprintf(path, sizeof(path), USER_LEVELS_DIR "/%s", entry->d_name);
        if (length < 0 || (size_t)length >= sizeof(path)) continue;
        char *gmd = read_file(path, NULL);
        if (!gmd) continue;
        char *id_text = extract_gmd_key(gmd, "k1", "i");
        free(gmd);
        if (!id_text) continue;
        long id = strtol(id_text, NULL, 10);
        free(id_text);
        for (int i = 0; i < count; i++) {
            if (results[i].id != id || local_paths[i][0]) continue;
            strcpy(local_paths[i], path);
            missing--;
        }
    }
    closedir(directory);
}

static void refresh_results(const char *message) {
    UIList *list = (UIList *)ui_get_element_by_tag(&screen, "result_list");
    ui_list_reset(list);
    find_local_results();
    for (int i = 0; i < count; i++) {
        OnlineSearchResult *entry = &results[i];
        if (local_paths[i][0]) online_cache_level_author(entry->id, entry->creator);
        // by its ID, as the saved level's (external_level_progress_key)
        char progress_key[160];
        online_level_progress_key(entry->id, progress_key, sizeof(progress_key));
        LevelData progress = {0};
        peek_level_progress(progress_key, &progress);
        LevelRow data = {
            .name = entry->name, .creator = entry->creator,
            .downloads = entry->downloads, .likes = entry->likes,
            .face = entry->difficulty_face, .stars = entry->stars, .length = entry->length,
            .progress = progress.normal_progress,
            .needs_download = !local_paths[i][0],
        };
        UIElement *row = create_level_row(&screen.ctx, list->base.w, i, &data, pick, entry, NULL);
        if (row) ui_list_add(list, row);
    }
    ui_get_element_by_tag(&screen, "prev")->enabled = page > 0;
    ui_get_element_by_tag(&screen, "next")->enabled = has_next;
    // "1 to 10 of 23" in gold, top right, as the Saved page (the line under
    // the table only for messages now)
    char page_text[64] = "";
    if (count && result_total >= 0)
        snprintf(page_text, sizeof(page_text), "%d to %d of %d", result_offset + 1,
                 result_offset + count, result_total);
    else if (count)
        snprintf(page_text, sizeof(page_text), "Page %d", page + 1);
    label_text("page_count", page_text);
    label_text("status", message ? message : "");
}

static void reset_filters(UIElement *e) {
    filters = (OnlineSearchFilters){ .length = -1 };
    difficulty_index = rating_index = 0;
    refresh_filters();
}
static void show_adv(bool show) {
    adv_open = show;
    ui_run_func_on_tag(&screen, "form", show ? ui_disable_element : ui_enable_element);
    if (show) ui_screen_open(&advanced, ANIM_ZOOM);
}

static float search_form_scale;

static void show_results(bool show) {
    screen.psp_scale = show && search_form_scale > 1.f ? 1.f : search_form_scale;
    showing_results = show;
    if (adv_open) show_adv(false);
    ui_run_func_on_tag(&screen, "form", show ? ui_disable_element : ui_enable_element);
    ui_run_func_on_tag(&screen, "results", show ? ui_enable_element : ui_disable_element);
    if (show) refresh_results("Searching...");
}

static void exit_menu(UIElement *e) {
    if (adv_open) {
        show_adv(false);
        return;
    }
    if (showing_results) {
        pending = BACK_FROM_RESULTS;
        return;
    }
    exit_pending = true;
    set_fade_status(FADE_STATUS_OUT);
}
static void edit_query(UIElement *e) { pending = EDIT_QUERY; }
static void search(UIElement *e) { quick_search_type = 0; pending = SEARCH; }
static void previous(UIElement *e) { pending = PREV; }
static void next(UIElement *e) { pending = NEXT; }
static void edit_song(UIElement *e) { pending = SONG; }
// the results' refresh button: the same page again
static void refresh_page(UIElement *e) { pending = REFRESH; }
static void direct_id(UIElement *e) { pending = GET_ID; }

static int tagged_button_index(UIElement *e, const char *prefix, int count) {
    for (int i = 0; i < count; i++) {
        char tag[20];
        snprintf(tag, sizeof(tag), "%s%d", prefix, i);
        if (e == ui_get_element_by_tag(&screen, tag)) return i;
    }
    return -1;
}

static void select_difficulty(UIElement *e) {
    int index = tagged_button_index(e, "diff", sizeof(difficulties) / sizeof(*difficulties));
    if (index < 1) return;
    difficulty_index = difficulty_index == index ? 0 : index;
    filters.difficulty = difficulties[difficulty_index];
    refresh_filters();
}

static void cycle_length(UIElement *e) {
    filters.length = filters.length == 4 ? -1 : filters.length + 1;
    refresh_filters();
}

static void quick_search(UIElement *e) {
    int index = tagged_button_index(e, "quick", sizeof(quick_search_types) / sizeof(*quick_search_types));
    if (index < 0) return;
    // Followed and Friends are the account's lists: no login here
    if (quick_search_types[index] == 12 || quick_search_types[index] == 13) {
        label_text("form_status", "Followed and Friends need a GD account (not supported yet).");
        return;
    }
    quick_search_type = quick_search_types[index];
    pending = SEARCH;
}

static void cycle_rating(UIElement *e) {
    rating_index = (rating_index + 1) % 3;
    filters.rated = rating_index == 1;
    filters.featured = rating_index == 2;
    refresh_filters();
}

// a length (tap again: any length)
static void pick_length(UIElement *e) {
    int index = tagged_button_index(e, "len", 5);
    if (index < 0) return;
    filters.length = filters.length == index ? -1 : index;
    refresh_filters();
}

// the star: rated levels only
static void toggle_star(UIElement *e) {
    filters.rated = !filters.rated;
    if (filters.rated) filters.featured = false;
    rating_index = filters.rated ? 1 : 0;
    refresh_filters();
}

static void clear_query(UIElement *e) {
    query[0] = '\0';
    refresh_filters();
}

static void open_adv(UIElement *e) { show_adv(true); }
static void close_adv(UIElement *e) { show_adv(false); }

// "Show 2.2 Levels" (off by default): levels uploaded with 2.2 may use
// objects this port doesn't have
static void toggle_22(UIElement *e) {
    filters.show_22 = !filters.show_22;
    refresh_filters();
}

static void toggle_original(UIElement *e) {
    filters.original = !filters.original;
    refresh_filters();
}

// Advanced Options' checkboxes (each one's filter; refresh_filters ticks them)
static void toggle_featured(UIElement *e) {
    filters.featured = !filters.featured;
    rating_index = filters.featured ? 2 : filters.rated ? 1 : 0;
    refresh_filters();
}
static void toggle_coins(UIElement *e) { filters.coins = !filters.coins; refresh_filters(); }
static void toggle_two_player(UIElement *e) { filters.two_player = !filters.two_player; refresh_filters(); }
static void toggle_no_star(UIElement *e) { filters.no_star = !filters.no_star; refresh_filters(); }
// Song: ticked, it asks for the song's ID; unticked, any song again
static void toggle_song(UIElement *e) {
    if (filters.song) {
        filters.song = 0;
        filters.custom_song = false;
        refresh_filters();
    } else {
        refresh_filters();  // stays unticked until an ID is entered
        pending = SONG;
    }
}

static void pick(UIElement *e) {
    const OnlineSearchResult *entry = e->userdata;
    if (!entry) return;
    online_cache_level_author(entry->id, entry->creator);
    const char *local_path = local_paths[entry - results];
    if (*local_path && access(local_path, F_OK) == 0) {
        strcpy(level_to_open, local_path);
        return;
    }
    download_id = entry->id;
    pending = DOWNLOAD;
}

// GD's loading circle (romfs:/gfx/loading.t3x, from loadingCircle-hd.png),
// spinning over the results while a page comes in
static C2D_SpriteSheet loading_sheet;
static bool searching;
static float spin;

static void draw_loading_circle(void) {
    if (!searching || !loading_sheet) return;
    C2D_Sprite spr = { 0 };
    C2D_SpriteFromSheet(&spr, loading_sheet, 0);
    C3D_TexSetFilter(spr.image.tex, GPU_LINEAR, GPU_LINEAR);
    C2D_SpriteSetCenter(&spr, 0.5f, 0.5f);
    // the list's middle (layout 160,137 under the page's @scale 1.14)
    C2D_SpriteSetPos(&spr, 160, 139);
    C2D_SpriteSetScale(&spr, 0.45f, 0.45f);
    C2D_SpriteSetRotation(&spr, spin);
    C2D_DrawSprite(&spr);
}

static void draw_frame(void) {
    spin += 0.12f;
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
    C2D_SceneBegin(bot);
    draw_fade();
    ui_screen_draw(&screen);
    if (adv_open) ui_screen_draw(&advanced);
    draw_loading_circle();
    for (int eye = 0; begin_top_eye(eye); eye++) {
        draw_fade();
        begin_eye_layer(DEPTH_UI);
        ui_screen_draw(&background);
        end_eye_layer();
    }
    C2D_ViewReset();
    C3D_FrameEnd(0);
}

static void fade_search_frame(void) {
    do { draw_frame(); } while (handle_fading());
}

static void transition_results(bool show) {
    fade_out_to_black();
    fade_search_frame();
    show_results(show);
    fade_in_from_black();
    fade_search_frame();
}

// while the page comes in: frames keep coming (the circle turns)
static bool search_progress(const char *status, float percent, size_t got, size_t total) {
    static u64 last;
    (void)status; (void)percent; (void)got; (void)total;
    u64 now = osGetTime();
    if (now - last >= 33) {
        last = now;
        draw_frame();
    }
    return true;
}

static void fetch_page(int wanted_page) {
    label_text("status", "Searching...");
    // the old page's rows go while the new one loads (the circle in their place)
    ui_list_reset((UIList *)ui_get_element_by_tag(&screen, "result_list"));
    searching = true;
    draw_frame();
    OnlineSearchResult new_results[ONLINE_SEARCH_PAGE_SIZE];
    int found, total, offset;
    bool more;
    online_set_progress(search_progress);
    int code = online_search_levels(submitted_query, &submitted_filters, wanted_page,
                                    new_results, &found, &more, &total, &offset);
    online_set_progress(NULL);
    searching = false;
    if (code != ONLINE_OK) {
        if (wanted_page == 0) {
            count = page = 0;
            has_next = false;
        }
        if (code == ONLINE_NOT_FOUND && wanted_page > page) has_next = false;
        refresh_results(code == ONLINE_NOT_FOUND ? "No levels found" :
                        code == ONLINE_NO_NETWORK ? "No network connection" : "Search request failed");
        return;
    }
    memcpy(results, new_results, found * sizeof(*results));
    count = found;
    page = wanted_page;
    result_total = total;
    result_offset = offset;
    has_next = more;
    refresh_results(NULL);
}

static void handle_action(void) {
    int action = pending;
    pending = SEARCH_IDLE;
    if (action == EDIT_QUERY) {
        char text[sizeof(query)] = "";
        if (read_text(text, "Level name or ID:", sizeof(text) - 1) == SWKBD_BUTTON_CONFIRM) {
            strcpy(query, text);
            refresh_filters();
        }
    } else if (action == SONG) {
        char text[16] = "";
        if (read_text(text, "Song ID: custom number, official o1, or 0:", 13) == SWKBD_BUTTON_CONFIRM) {
            bool official = text[0] == 'o' || text[0] == 'O';
            char *end;
            long id = strtol(text + official, &end, 10);
            if (*end || id < 0 || id > INT_MAX || (official && !text[1])) {
                ui_label_set_text((UILabel *)ui_get_element_by_tag(&advanced, "song_label"), "Song (invalid ID)");
                return;
            }
            filters.song = (int)id;
            filters.custom_song = id > 0 && !official;
            refresh_filters();
        }
    } else if (action == SEARCH) {
        snprintf(submitted_query, sizeof(submitted_query), "%s", quick_search_type ? "" : query);
        submitted_filters = filters;
        submitted_filters.type = quick_search_type;
        count = page = 0;
        has_next = false;
        transition_results(true);
        fetch_page(0);
    } else if (action == BACK_FROM_RESULTS) {
        transition_results(false);
    } else if (action == PREV) {
        if (page) fetch_page(page - 1);
    } else if (action == NEXT) {
        if (has_next) fetch_page(page + 1);
    } else if (action == REFRESH) {
        fetch_page(page);
    } else if (action == GET_ID || action == DOWNLOAD) {
        char message[256] = "";
        int saved;
        if (action == GET_ID) {
            if (!download_by_id(message, sizeof(message), &saved)) return;
        } else {
            download_selected_level(download_id, message, sizeof(message), &saved);
        }
        if (saved) {
            snprintf(level_to_open, sizeof(level_to_open), USER_LEVELS_DIR "/%d.gmd", saved);
        } else if (showing_results) {
            refresh_results(message);
        } else {
            label_text("form_status", message);
        }
    }
}

void online_search_menu_loop(void) {
    static UIAction actions[] = {
        {"exit", exit_menu}, {"query", edit_query}, {"search", search}, {"prev", previous},
        {"next", next}, {"song", edit_song}, {"direct", direct_id},
        {"difficulty", select_difficulty}, {"length", cycle_length}, {"quick", quick_search},
        {"rating", cycle_rating}, {"original", toggle_original}, {"reset", reset_filters},
        {"length_pick", pick_length}, {"star", toggle_star}, {"clear_query", clear_query},
        {"adv", open_adv}, {"adv_close", close_adv}, {"show22", toggle_22},
        {"featured", toggle_featured}, {"coins", toggle_coins}, {"two_player", toggle_two_player},
        {"no_star", toggle_no_star}, {"song_check", toggle_song}, {"refresh_page", refresh_page}
    };
    if (!loading_sheet) loading_sheet = C2D_SpriteSheetLoad("romfs:/gfx/loading.t3x");
    ui_load_screen(&background, NULL, 0, "romfs:/menus/online_search_top.txt");
    ui_load_screen(&screen, actions, sizeof(actions) / sizeof(*actions), "romfs:/menus/online_search.txt");
    search_form_scale = screen.psp_scale;
    ui_load_screen(&advanced, actions, sizeof(actions) / sizeof(*actions), "romfs:/menus/online_search_advanced.txt");
    bool resuming = resume;
    if (!resuming) {
        query[0] = '\0';
        count = page = 0;
        has_next = false;
    }
    exit_pending = false;
    level_to_open[0] = '\0';
    pending = SEARCH_IDLE;
    adv_open = false;
    if (resuming) {
        resume = false;
        refresh_filters();
        show_results(showing_results);
        if (showing_results) refresh_results(NULL);
    } else {
        resume = false;
        reset_filters(NULL);
        show_results(false);
    }
    set_fade_status(FADE_STATUS_IN);

    while (aptMainLoop()) {
        hidScanInput();
        UIInput input = {0};
        hidTouchRead(&input.touchPosition);
        ui_screen_update(adv_open ? &advanced : &screen, &input);
        handle_action();
        if (level_to_open[0]) fade_out_to_black();
        update_stereo_target();
        fade_search_frame();
        if (exit_pending || level_to_open[0]) break;
    }
    ui_unload_screen(&screen);
    ui_unload_screen(&background);
    ui_unload_screen(&advanced);
    if (level_to_open[0]) {
        external_levels_open_file(level_to_open);
        external_from_search = true;
        resume = true;
        game_state = STATE_EXTERNAL_LEVELS;
    } else {
        game_state = STATE_CREATOR_MENU;
    }
}
