#include <3ds.h>
#include <citro2d.h>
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
    free(gmd);

    char progress_key[516];
    snprintf(progress_key, sizeof(progress_key), "ext_%.255s_%.255s",
             name ? name : tr("Unknown"), creator ? creator : tr("Unknown"));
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
    
    if (entries && list) {
        for (int i = 0; i < count; i++) {
            FileOrFolder *entry = &entries[i];
            if (strlen(entry->name) >= sizeof(((LevelCardData *)0)->path)) continue;
            if (external_saved_mode) {
                if (add_saved_row(entry, shown)) shown++;
                continue;
            }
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

static UIAction actions[] = {
    {"exit", action_exit },
    {"go_back", action_go_back },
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

        if (!in_external_popup) ui_screen_update(&screen, &touch);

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
