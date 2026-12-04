#include <3ds.h>
#include <citro2d.h>
#include <sys/stat.h>
#include "menus/components/ui_button.h"
#include "menus/components/ui_window_button.h"
#include "menus/core/common_setters.h"
#include "menus/core/ui_element.h"
#include "menus/core/ui_screen.h"
#include "math_helpers.h"
#include "menus/components/ui_list.h"
#include "menus/components/ui_window.h"
#include "menus/components/ui_textbox.h"
#include "menus/components/ui_image.h"
#include "menus/components/ui_progress_bar.h"
#include "menus/components/ui_label.h"
#include "menus/components/ui_rectangle.h"
#include "fonts/bigFont.h"
#include "main.h"
#include "platform.h"
#include "utils/i18n.h"
#include "easing.h"
#include "color_channels.h"
#include "mp3_player.h"
#include "graphics.h"
#include "main_menu.h"
#include "level_select.h"
#include "state.h"

#include "settings.h"
#include "external_levels.h"

#include "gameplay.h"

#include "save/config.h"
#include "save/saving.h"
#include "utils/folders.h"
#include "level_loading.h"

#include "menus/external_popup.h"
#include "menus/info_card.h"
#include "menus/level_row.h"
#include "utils/online.h"

const char *error_strings[] = {
    "Invalid gmd.",
    "Invalid level data.",
    "Level string missing sections.",
    "Out of memory.",
    "Couldn't parse objects."
};

static bool exit_flag = false;
bool external_start_level = false;
bool external_from_extras = false;
bool external_from_search = false;
// the Extras screen's map packs: the same folder browser, on their own folder
bool external_mappacks_mode = false;
bool external_saved_mode = false;
static bool last_mappacks_mode = false;
static bool first_time_loaded = true;

static bool in_external_popup = false;
static char file_to_open[sizeof(state.custom_level_path)];

void external_levels_open_file(const char *path) {
    snprintf(file_to_open, sizeof(file_to_open), "%s", path);
    external_saved_mode = true;
    external_mappacks_mode = false;
    external_from_extras = false;
}

static bool reload_pending;
// the Saved page shown (10 levels a page: fill_saved_page)
static int saved_page;
static char reload_path[320];

static UIScreen screen = {
    .isBottom = true
};
static UIScreen screen_top;
static UIImage *bg_gradient;
static UIImage *bg_gradient_top;
static UIList *list;
static UILabel *path_label;

char current_path[320] = { 0 };
char last_path[320] = { 1 };

typedef struct {
    char path[256];
    bool is_dir;
} LevelCardData;

static void open_folder(UIElement *e);

// a map pack's face, from the pack's name: GD's own packs are Easy demon,
// Easy and Harder (the ids the level info uses)
static int mappack_face(const char *name) {
    char lower[64];
    size_t i = 0;

    for (; i + 1 < sizeof(lower) && name[i]; i++) {
        char c = name[i];
        lower[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
    }
    lower[i] = '\0';

    if (strstr(lower, "demon")) return 258;                               // easy demon
    if (strstr(lower, "beginner") || strstr(lower, "alpha")) return 252;  // easy
    if (strstr(lower, "challenge")) return 255;                           // harder
    if (strstr(lower, "insane") || strstr(lower, "2.0") || strstr(lower, "dorabae")) return 256;  // insane
    return -1;
}

static void action_exit(UIElement *e) {
    exit_flag = true;
    saved_page = 0; // the saved levels open on their first page again
    current_path[0] = '\0'; // Reset it
    set_folder_base(NULL); // back to the custom levels
    set_fade_status(FADE_STATUS_OUT);
}

static void open_external_popup(UIElement *e) {
    LevelCardData *entry = e->userdata;
    strcpy(state.custom_level_path, entry->path);
    in_external_popup = external_popup_init();
}

static char *read_saved_level(const FileOrFolder *entry) {
    if (entry->is_dir) return NULL;
    FILE *file = fopen(entry->name, "rb");
    if (!file) return NULL;
    char header[1024];
    size_t size = fread(header, 1, sizeof(header) - 1, file);
    fclose(file);
    header[size] = '\0';
    if (!external_level_is_saved(header)) return NULL;
    size_t file_size;
    return read_file(entry->name, &file_size);
}

static bool add_saved_row(const FileOrFolder *entry, int index) {
    char *gmd = read_saved_level(entry);
    if (!gmd) return false;
    char *name = extract_gmd_key(gmd, "k2", "s");
    char *creator = extract_gmd_key(gmd, "k5", "s");
    char *author = online_level_display_author(gmd);
    char *stars = extract_gmd_key(gmd, "k26", "i");
    char *downloads = extract_gmd_key(gmd, "k11", "i");
    char *likes = extract_gmd_key(gmd, "k22", "i");
    char *length = extract_gmd_key(gmd, "kWiiULength", "i");

    // by its ID (two downloaded levels with the same name shared one progress)
    char progress_key[516];
    external_level_progress_key(gmd, name ? name : tr("Unknown"), creator ? creator : tr("Unknown"),
                                progress_key, sizeof(progress_key));
    free(gmd);
    LevelData progress = {0};
    peek_level_progress(progress_key, &progress);

    LevelRow content = {
        .name = name ? name : tr("Unknown"), .creator = author ? author : tr("Unknown"),
        .downloads = downloads ? downloads : "-", .likes = likes ? likes : "-",
        .stars = stars ? atoi(stars) : 0, .length = length ? atoi(length) : -1,
        .progress = progress.normal_progress,
    };
    content.face = external_level_difficulty_face(content.stars);
    LevelCardData *data = malloc(sizeof(*data));
    UIElement *row = NULL;
    if (data) {
        strcpy(data->path, entry->name);
        data->is_dir = false;
        row = create_level_row(&screen.ctx, list->base.w, index, &content,
                               open_external_popup, data, free);
        if (row) ui_list_add(list, row);
        else free(data);
    }
    free(name);
    free(creator);
    free(author);
    free(stars);
    free(downloads);
    free(likes);
    free(length);
    return row != NULL;
}

/*
The saved (downloaded) levels: 10 a page, the newest download first, as GD's
Saved page. online.c writes the time of the download in the file
(kWiiUSavedAt); downloads from before it have the file's date.
*/
#define SAVED_PAGE_SIZE 10

typedef struct {
    int index;
    long long when;
} SavedEntry;

// whether the file is a saved online level, and when it was downloaded
static bool saved_level_time(const FileOrFolder *entry, long long *when) {
    if (entry->is_dir) return false;
    FILE *file = fopen(entry->name, "rb");
    if (!file) return false;
    char header[1024];
    size_t size = fread(header, 1, sizeof(header) - 1, file);
    fclose(file);
    header[size] = '\0';
    if (!external_level_is_saved(header)) return false;
    static const char saved_at[] = "<k>kWiiUSavedAt</k><i>";
    const char *at = strstr(header, saved_at);
    if (at) {
        *when = atoll(at + sizeof(saved_at) - 1);
    } else {
        struct stat st;
        *when = stat(entry->name, &st) == 0 ? (long long) st.st_mtime : 0;
    }
    return true;
}

static int newest_first(const void *a, const void *b) {
    const SavedEntry *x = a, *y = b;
    if (x->when != y->when) return x->when < y->when ? 1 : -1;
    return x->index - y->index;
}

// the current page of the saved levels; returns how many there are in all
static int fill_saved_page(FileOrFolder *entries, int count) {
    SavedEntry *saved = count > 0 ? malloc(sizeof(*saved) * count) : NULL;
    int total = 0;
    if (saved) {
        for (int i = 0; i < count; i++) {
            if (strlen(entries[i].name) >= sizeof(((LevelCardData *)0)->path)) continue;
            long long when;
            if (saved_level_time(&entries[i], &when)) saved[total++] = (SavedEntry){ i, when };
        }
        qsort(saved, total, sizeof(*saved), newest_first);
    }

    int pages = (total + SAVED_PAGE_SIZE - 1) / SAVED_PAGE_SIZE;
    if (saved_page >= pages) saved_page = pages > 0 ? pages - 1 : 0;
    if (saved_page < 0) saved_page = 0;
    int first = saved_page * SAVED_PAGE_SIZE, shown = 0;
    for (int k = first; k < total && k < first + SAVED_PAGE_SIZE; k++)
        if (add_saved_row(&entries[saved[k].index], shown)) shown++;
    free(saved);

    // "1 to 10 of 23", top right, and the arrows and Delete all when they apply
    UILabel *page_count = (UILabel *) ui_get_element_by_tag(&screen, "page_count");
    if (page_count) {
        char text[64] = "";
        if (total) snprintf(text, sizeof(text), "%d to %d of %d", first + 1, first + shown, total);
        ui_label_set_text(page_count, text);
    }
    ui_run_func_on_tag(&screen, "saved_prev", saved_page > 0 ? ui_enable_element : ui_disable_element);
    ui_run_func_on_tag(&screen, "saved_next", saved_page + 1 < pages ? ui_enable_element : ui_disable_element);
    ui_run_func_on_tag(&screen, "delete_all", total ? ui_enable_element : ui_disable_element);
    return total;
}

void load_level_folder(char *folder) {
    if (strncmp(last_path, current_path, sizeof(last_path)) == 0) return;
    path_label = (UILabel *) ui_get_element_by_tag(&screen, "path");
    ui_run_func_on_tag(&screen, "no_levels", ui_disable_element);
    ui_run_func_on_tag(&screen, "no_mappacks", ui_disable_element);

    char path[320+5];
    snprintf(path, sizeof(path), external_mappacks_mode ? "Map packs/%s" : "External levels/%s", current_path);
    truncate_filename_start(path, 27, sizeof(path));
    
    ui_label_set_text(path_label,path);

    int count = 0;
    FileOrFolder *entries = load_folder(folder, &count);
    char level_name[256];
    int shown = 0;
    
    ui_list_reset(list);
    
    if (external_saved_mode) {
        // a page of them, newest first (fill_saved_page)
        if (list) shown = fill_saved_page(entries, entries ? count : 0);
        if (shown == 0) ui_run_func_on_tag(&screen, "no_levels", ui_enable_element);
    } else if (entries && list) {
        for (int i = 0; i < count; i++) {
            FileOrFolder *entry = &entries[i];
            if (strlen(entry->name) >= sizeof(((LevelCardData *)0)->path)) continue;
            strncpy(level_name, entry->name, sizeof(level_name) - 1);
            level_name[sizeof(level_name) - 1] = '\0';

            UIElement *card = NULL;

            u32 color = shown & 1 ? C2D_Color32(50,50,50,255) : C2D_Color32(75,75,75,255);
            char *name = NULL;
            if (entry->is_dir) {
                // Folder
                name = strip_filename(level_name);
                truncate_filename(name, 16);
            } else {
                // File
                strip_extension(level_name);
                name = strip_filename(level_name);
                truncate_filename(name, 16);
            }

            float list_width = list->base.w * 0.5f;

            card = (UIElement *) ui_create_rectangle(&screen.ctx);

            if (card) {
                ui_rectangle_set_color((UIRectangle *) card, color);
                ui_element_set_size(card, 0, 28);
                
                UIButton *button = ui_create_button(&screen.ctx);
                if (button) {
                    // Store in the user data
                    LevelCardData *data = malloc(sizeof(*data));

                    strcpy(data->path, entry->name);
                    data->is_dir = entry->is_dir;

                    ui_element_set_userdata((UIElement *) button, data);

                    ui_button_set_image(button, (entry->is_dir ? 7 : 6), 0);
                    ui_element_set_position((UIElement *) button, list_width - 15, 0);
                    ui_element_set_scale_xy((UIElement *) button, -0.5f, 0.5f);
                    ui_element_set_action((UIElement *) button, (entry->is_dir ? open_folder : open_external_popup));

                    ui_element_add_child(card, (UIElement *) button);
                }

                UIImage *icon = ui_create_image(&screen.ctx);
                if (icon) {
                    int icon_id = (entry->is_dir ? 320 : 420);
                    // the map packs' folders wear their pack's difficulty
                    if (external_mappacks_mode && entry->is_dir) {
                        int face = mappack_face(name);
                        if (face >= 0) icon_id = face;
                    }
                    ui_image_set_image(icon, icon_id, 0);
                    ui_element_set_position((UIElement *) icon, -list_width + 15, 0);
                    ui_element_set_scale((UIElement *) icon, 0.58f);

                    ui_element_add_child(card, (UIElement *) icon);
                }

                // Name
                UILabel *label = ui_create_label(&screen.ctx);
                if (label) {
                    ui_label_set_text(label, name);
                    ui_element_set_position((UIElement *) label, -list_width + 29, 1);
                    ui_element_set_scale((UIElement *) label, 0.54f);
                    
                    ui_element_add_child(card, (UIElement *) label);
                }

                ui_list_add(list, card);
                shown++;
            }
        }
        
        if (shown == 0) {
            ui_run_func_on_tag(&screen, external_mappacks_mode ? "no_mappacks" : "no_levels", ui_enable_element);
        }
    } else {
        ui_run_func_on_tag(&screen, external_mappacks_mode ? "no_mappacks" : "no_levels", ui_enable_element);
    }

    strncpy(last_path, current_path, sizeof(last_path));
}

static void action_go_back(UIElement *e) {
    if (strlen(current_path) > 0) {
        go_back_directory(current_path);
        load_level_folder(current_path);
    }
}

// Go my warning suppresion gadget
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"

static void open_folder(UIElement *e) {
    LevelCardData *entry = e->userdata;
    char tmp[320];

    if (current_path[0] == '\0') {
        // First level: no leading slash
        snprintf(tmp, sizeof(tmp), "%s", entry->path);
    } else {
        snprintf(tmp, sizeof(tmp), "%s/%s", current_path, entry->path);
    }

    strncpy(current_path, tmp, sizeof(current_path) - 1);
    current_path[sizeof(current_path) - 1] = '\0';

    reload_pending = true;
    strcpy(reload_path, current_path);
}

#pragma GCC diagnostic pop

// the saved levels' pages: read again at the top of the loop (not in the
// middle of the screen's update, which these run from)
static void reload_saved_page(void) {
    last_path[0] = '\1';
    last_path[1] = '\0';
    snprintf(reload_path, sizeof(reload_path), "%s", current_path);
    reload_pending = true;
}

static void action_saved_prev(UIElement *e) {
    saved_page--;
    reload_saved_page();
}

static void action_saved_next(UIElement *e) {
    saved_page++;
    reload_saved_page();
}

// the red X: "Delete all" asks first, then removes every saved online level
static UIScreen delete_all_dialog = { .isBottom = true };
static bool delete_all_close;

static void delete_all_cancel(UIElement *e) {
    delete_all_close = true;
}

static void delete_all_confirm(UIElement *e) {
    int count = 0;
    FileOrFolder *entries = load_folder(current_path, &count);
    for (int i = 0; entries && i < count; i++) {
        long long when;
        if (saved_level_time(&entries[i], &when)) remove(entries[i].name);
    }
    saved_page = 0;
    delete_all_close = true;
    reload_saved_page();
}

static void action_delete_all(UIElement *e) {
    static UIAction dialog_actions[] = {
        { "cancel", delete_all_cancel },
        { "confirm", delete_all_confirm },
    };
    delete_all_close = false;
    ui_load_screen(&delete_all_dialog, dialog_actions, 2, "romfs:/menus/delete_all_saved.txt");
    ui_screen_open(&delete_all_dialog, ANIM_ZOOM_SUBTLE);
}

static UIAction actions[] = {
    {"exit", action_exit },
    {"go_back", action_go_back },
    {"saved_prev", action_saved_prev },
    {"saved_next", action_saved_next },
    {"delete_all", action_delete_all },
};

static void show_error_message() {
    // Level gave error
    char tmp[512];

    int message_id = level_result - 1;
    char *message = "Ultra unknown error.";
    if (message_id < ARRAY_LEN(error_strings)) {
        message = (char *) error_strings[message_id]; 
    }

    snprintf(tmp, sizeof(tmp), "<red>ERROR</>:<p>%s", message);

    info_card_init();
    set_info_content(tmp);

    in_info_card = true;
    level_result = 0;
}

void external_levels_loop() {
    level_select_extras = false; // the level selector goes back to the main levels
    psp_loading_screen = true;
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_SceneBegin(bot);
    C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
    C2D_Fade(0);
    for (int eye = 0; begin_top_eye(eye); eye++) {
        begin_eye_layer(DEPTH_UI);
        draw_loading_message(tr("Loading..."), 0);
        end_eye_layer();
    }
    C3D_FrameEnd(0);
    psp_loading_screen = false;

    external_start_level = false;
    exit_flag = false;
    if (first_time_loaded) {
        ui_load_screen(&screen, actions, sizeof(actions) / sizeof(actions[0]),
            external_saved_mode ? "romfs:/menus/saved_downloads.txt" : "romfs:/menus/external_levels.txt");
        bg_gradient = (UIImage *) ui_get_element_by_tag(&screen, "gradient");
        ui_load_screen(&screen_top, actions, sizeof(actions) / sizeof(actions[0]),
            external_saved_mode ? "romfs:/menus/saved_downloads_top.txt" : "romfs:/menus/external_levels_top.txt");
        bg_gradient_top = (UIImage *) ui_get_element_by_tag(&screen_top, "gradient_top");
        list = (UIList *) ui_get_element_by_tag(&screen, "list");
        first_time_loaded = false;
    }

    // the title says which folder is being browsed
    ui_run_func_on_tag(&screen_top, "title", external_mappacks_mode ? ui_disable_element : ui_enable_element);
    ui_run_func_on_tag(&screen_top, "mappacks_title", external_mappacks_mode ? ui_enable_element : ui_disable_element);
    ui_run_func_on_tag(&screen, "title", external_mappacks_mode ? ui_disable_element : ui_enable_element);
    ui_run_func_on_tag(&screen, "mappacks_title", external_mappacks_mode ? ui_enable_element : ui_disable_element);

    ui_image_set_tint(bg_gradient, C2D_Color32(50, 110, 255, 255));
    ui_image_set_tint(bg_gradient_top, C2D_Color32(50, 110, 255, 255));

    // the map packs are read from their own folder, the custom levels from the
    // usual one; switching between them starts at the root again
    set_folder_base(external_mappacks_mode ? MAPPACKS_DIR : USER_LEVELS_DIR);
    if (last_mappacks_mode != external_mappacks_mode) {
        current_path[0] = '\0';
        last_path[0] = '\1'; // not "" : forces the folder to be read again
        last_path[1] = '\0';
        last_mappacks_mode = external_mappacks_mode;
    }
    if (external_saved_mode) current_path[0] = '\0';

    load_level_folder(current_path);

    if (level_result) {
        show_error_message();
    }

    set_fade_status(FADE_STATUS_IN);

    if (!playing_menu_loop) {
        play_mp3("romfs:/songs/menuLoop.mp3", true, 0);
        playing_menu_loop = true;
    }

    if (file_to_open[0]) {
        strcpy(state.custom_level_path, file_to_open);
        file_to_open[0] = '\0';
        in_external_popup = external_popup_init();
        platform_trace(in_external_popup ? "saved: opened new download" : "saved: could not open new download");
    }

    while (aptMainLoop()) {
        hidScanInput();
        /*
        if ((kDown & KEY_B) && !in_external_popup) {
            action_exit(NULL);
        }
        */

        UIInput touch;
        touchPosition touchPos;
        hidTouchRead(&touchPos);
        touch.touchPosition = touchPos;
        touch.did_something = false;
        touch.interacted = false;

        if (reload_pending) {
            load_level_folder(reload_path);
            reload_pending = false;
        }

        // the Delete all dialog takes the input while it's up
        if (delete_all_dialog.loaded) {
            ui_screen_update(&delete_all_dialog, &touch);
            if (delete_all_close) {
                ui_unload_screen(&delete_all_dialog);
                delete_all_close = false;
            }
        } else if (!in_external_popup) {
            ui_screen_update(&screen, &touch);
        }

        if (in_external_popup) {
            int returned = external_popup_loop();
            if (returned) {
                in_external_popup = false;
                if (external_from_search) {
                    exit_flag = true;
                    break;
                }
                if (returned == EXTERNAL_POPUP_DELETED) {
                    last_path[0] = '\1';
                    last_path[1] = '\0';
                    load_level_folder(current_path);
                }
            }
        }
        
        // Frees a render target, so keep it out of the frame below
        update_stereo_target();

        do {
            update_touch_effect(DT);
            
            C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
            
            // Bottom screen
            C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
            C2D_SceneBegin(bot);
            draw_fade();

            // one screen: the touch screen's half goes on top of the other,
            // so the list would cover the level's window
            if (!in_external_popup || (platform_opti_layouts && !external_popup_fullscreen()))
            ui_screen_draw(&screen);
            if (delete_all_dialog.loaded) ui_screen_draw(&delete_all_dialog);

            if (in_external_popup) external_popup_draw_bot();


            if (in_info_card) {
                int returned = info_card_loop();
                if (returned) {
                    in_info_card = false;
                }
            }

            change_blending(true);
            draw_touch_effect();
            change_blending(false);

            // Top screen, drawn once per eye when 3D is on
            for (int eye = 0; begin_top_eye(eye); eye++) {
                draw_fade();

                begin_eye_layer(DEPTH_UI);
                if (!in_external_popup || !external_popup_fullscreen()) ui_screen_draw(&screen_top);
                end_eye_layer();

                begin_eye_layer(DEPTH_POPUP);
                if (in_external_popup) external_popup_draw_top();
                end_eye_layer();
            }
            C2D_ViewReset();
            C3D_FrameEnd(0);
        } while (handle_fading());

        if (external_start_level) {
            stop_mp3();
            game_state = STATE_GAME;
            playing_menu_loop = false;
            break;
        }

        if (exit_flag) break;
    }
    if (exit_flag) {
        game_state = external_from_search ? STATE_SEARCH_MENU :
                     external_from_extras ? STATE_EXTRAS_MENU : STATE_CREATOR_MENU;
        external_from_extras = false;
        external_from_search = false;
    }
    // A loaded PSP layout puts the PSP in its one screen view: these stay
    // loaded only while the menu shows (the folder is read again anyway)
    ui_unload_screen(&screen);
    ui_unload_screen(&screen_top);
    if (delete_all_dialog.loaded) ui_unload_screen(&delete_all_dialog);
    if (in_external_popup) {
        external_popup_close(external_start_level);
        in_external_popup = false;
    }
    first_time_loaded = true;
    // the list went with the screen: read the folder again next time, even
    // the same one (coming back from a level)
    last_path[0] = 1;
    last_path[1] = '\0';
    C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
}
