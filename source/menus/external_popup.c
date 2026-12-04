#include <3ds.h>
#include <citro2d.h>
#include <stdlib.h>
#include "menus/external_popup.h"
#include "menus/core/ui_element.h"
#include "menus/core/ui_screen.h"
#include "menus/components/ui_list.h"
#include "menus/components/ui_image.h"
#include "menus/components/ui_label.h"
#include "menus/components/ui_progress_bar.h"
#include "main.h"
#include "platform.h"
#include "external_level_infobox.h"
#include "menus/external_levels.h"

#include "save/saving.h"

#include "fonts/chatFont.h"

#include "state.h"
#include "utils/i18n.h"
#include "utils/gfx.h"
#include "utils/online.h"
#include "menus/download_level.h"
#include "level_loading.h"

static bool yes_exit = false;

static bool in_infobox = false;
static bool fullscreen;
static bool launch_pending;
static bool deleted;
static bool delete_cancelled;
static UIScreen delete_dialog = { .isBottom = true };

static UIScreen screen_top = {
};
static UIScreen screen = {
    .isBottom = true,
};

static UILabel *level_name;
static UILabel *creator_name;
static UILabel *song_name_label, *song_artist_label, *song_info_label;
static UILabel *description;

static UILabel *downloads_label;
static UILabel *likes_label;
static UILabel *stars_label;
static UILabel *level_id_label;

static UIImage *difficulty_face;
static UIImage *like_image;

static UIProgressBar *normal_progress;
static UILabel *normal_progress_val;
static UIProgressBar *practice_progress;
static UILabel *practice_progress_val;

static int stars_num = 0;

#define MAX_STARS 10

#define NA_FACE     251
#define AUTO_FACE   267
#define EASY_FACE   252
#define NORMAL_FACE 253
#define HARD_FACE   254
#define HARDER_FACE 255
#define INSANE_FACE 256
#define DEMON_FACE  258

#define DISLIKE_ICON 56

static const int difficulty_stars[MAX_STARS + 1] = {
    NA_FACE,
    AUTO_FACE,
    EASY_FACE,
    NORMAL_FACE,
    HARD_FACE,
    HARD_FACE,
    HARDER_FACE,
    HARDER_FACE,
    INSANE_FACE,
    INSANE_FACE,
    DEMON_FACE
};

int external_level_difficulty_face(int stars) {
    return difficulty_stars[stars >= 0 && stars <= MAX_STARS ? stars : 0];
}

#define MAX_DESCRIPTION_WIDTH 300

void external_popup_enter_from_level();

void exit_external_popup(UIElement* e) {
    yes_exit = true;
    if (fullscreen) fade_out_to_black();
}

static void launch_level(void) {
    play_sfx(&play_sound, 1);
    state.custom_level = true;
    state.extras_level = false;
    state.mappack_level = external_mappacks_mode;

    if (fullscreen) {
        screen.disable_element_update = true;
        screen_top.disable_element_update = true;
        fade_out_to_black();
    } else {
        set_fade_status(FADE_STATUS_OUT);
    }
    
    external_start_level = true; 
    external_popup_enter_from_level();
}

// the level viewer: the level without a player (main.c)
static void view_level(UIElement *e) {
    if (external_start_level || launch_pending) return;
    viewer_mode = true;
    viewer_start_at(0, 0);
    launch_level();
}

static void open_level(UIElement *e) {
    if (external_start_level || launch_pending) return;
    if (fullscreen) platform_trace("online: Play pressed");
    launch_pending = true;
}

static void open_info(UIElement *e) {
    in_infobox = true;
    external_level_infobox_init(level_info.level_name, &level_data);
}

static void cancel_delete(UIElement *e) {
    delete_cancelled = true;
}

static void confirm_delete(UIElement *e) {
    if (remove(state.custom_level_path) != 0) {
        UILabel *message = (UILabel *) ui_get_element_by_tag(&delete_dialog, "message");
        ui_label_set_text(message, tr("Could not delete the saved level."));
        return;
    }
    deleted = true;
    yes_exit = true;
}

static void open_delete(UIElement *e) {
    static UIAction delete_actions[] = {
        { "cancel", cancel_delete },
        { "confirm", confirm_delete }
    };
    delete_cancelled = false;
    ui_load_screen(&delete_dialog, delete_actions, 2, "romfs:/menus/delete_saved_level.txt");
    ui_screen_open(&delete_dialog, ANIM_ZOOM_SUBTLE);
}

static void download_song_action(UIElement *e);

static UIAction actions[] = {
    { "exit", exit_external_popup },
    { "play", open_level },
    { "view", view_level },
    { "info", open_info },
    { "delete", open_delete },
    { "song_download", download_song_action }
};

static void set_name_creator(char *gmd) {
    char *name = extract_gmd_key((const char *) gmd, "k2", "s");
    if (name) {
        ui_label_set_text(level_name, name);
        snprintf(level_info.level_name, sizeof(level_info.level_name), "%s", name);
        free(name);
    } else {
        snprintf(level_info.level_name, sizeof(level_info.level_name), "%s", tr(default_name));
    }

    char tmp[512];
    char *creator = extract_gmd_key((const char *) gmd, "k5", "s");
    char *author = online_level_display_author(gmd);
    snprintf(tmp, sizeof(tmp), "%s %s", tr("By"), author ? author : tr(default_name));
    ui_label_set_text(creator_name, tmp);
    free(author);
    if (creator) {
        snprintf(level_info.creator_name, sizeof(level_info.creator_name), "%s", creator);
        free(creator);
    } else {
        snprintf(level_info.creator_name, sizeof(level_info.creator_name), "%s", tr(default_name));
    }

    // Load data (a downloaded level's by its ID: external_level_progress_key)
    char file[516];
    external_level_progress_key(gmd, level_info.level_name, level_info.creator_name, file, sizeof(file));
    load_level_progress(file);
}

static void set_description(char *gmd) {
    char *desc = extract_gmd_key((const char *)gmd, "k3", "s");
    if (!desc)
        return;

    bool double_decode = strncmp(gmd, "<?xml version", 13) != 0;

    fix_base64_url(desc);
    unsigned char *decoded = malloc(strlen(desc) + 1);
    int decoded_len = base64_decode(desc, decoded);

    if (decoded_len > 0) {
        decoded[decoded_len] = '\0';

        // If the gmd doesn't have <?xml version at the start, the description is encoded twice in base 64
        if (double_decode) {
            fix_base64_url((char *)decoded);

            unsigned char *decoded2 = malloc(decoded_len + 1);
            int decoded2_len = base64_decode((char *)decoded, decoded2);

            free(decoded);

            if (decoded2_len > 0) {
                decoded2[decoded2_len] = '\0';

                char *wrapped = wrap_text(&chatFont_fontCharset, description->base.scaleX, (char *)decoded2, MAX_DESCRIPTION_WIDTH);

                ui_label_set_text(description, wrapped);
            }

            free(decoded2);
        // Normal description, as it should be
        } else {
            char *wrapped = wrap_text(&chatFont_fontCharset, description->base.scaleX, (char *)decoded, MAX_DESCRIPTION_WIDTH);

            ui_label_set_text(description, wrapped);

            free(decoded);
        }
    } else {
        free(decoded);
    }

    free(desc);
}

static void set_downloads_likes(char *gmd) {
    char tmp[512];

    char *downloads = extract_gmd_key((const char *) gmd, "k11", "i");
    if (downloads) {
        snprintf(tmp, sizeof(tmp), "%s", downloads);
        free(downloads);

        ui_label_set_text(downloads_label, tmp);
    }

    char *likes = extract_gmd_key((const char *) gmd, "k22", "i");
    if (likes) {
        snprintf(tmp, sizeof(tmp), "%s", likes);

        ui_label_set_text(likes_label, tmp);

        if (atoi(likes) < 0) {
            ui_image_set_image(like_image, DISLIKE_ICON, 0);
        }
        free(likes);
    }
}

static void set_stars(char *gmd) {
    char *stars = extract_gmd_key((const char *) gmd, "k26", "i");
    stars_num = stars ? atoi(stars) : 0;
    if (stars_num < 0 || stars_num > MAX_STARS) stars_num = 0;
    // an unrated level: N/A, as the likes and downloads without a count
    ui_label_set_text(stars_label, stars_num ? stars : "N/A");
    UIElement *star = ui_get_element_by_tag(&screen_top, "rating_star");
    if (star) star->enabled = true;
    if (level_data.stars != stars_num) {
        level_data.stars = stars_num;
        save_level_progress();
    }
    free(stars);
}

static void set_level_id(char *gmd) {
    char tmp[512];

    char *level_id = extract_gmd_key((const char *) gmd, "k1", "i");
    if (level_id) {
        snprintf(tmp, sizeof(tmp), "<#3F2215>ID: %s</>", level_id);
        free(level_id);

        ui_label_set_text(level_id_label, tmp);
    }
}

/*
The song's box (as GD's level page): its name, "By: <artist>", its ID and
size, and a blue Download button while a custom song isn't downloaded. A
downloaded level has the name, artist and size in its .gmd (online.c); the
song itself downloads here, not with the level.
*/
static int popup_song_id;  // the custom song (0: an official song)

static void set_song_id(char *gmd) {
    int custom_song_id = -1;
    int song_id = 0;

    char *gmd_custom_song_id = extract_gmd_key((const char *) gmd, "k45", "i");
    if (gmd_custom_song_id) {
        custom_song_id = atoi(gmd_custom_song_id); // Custom song id
        free(gmd_custom_song_id);
    }
    char *gmd_song_id = extract_gmd_key((const char *) gmd, "k8", "i");
    if (gmd_song_id) {
        song_id = atoi(gmd_song_id); // Official song id
        free(gmd_song_id);
    }

    char name[128], by[128] = "", info[96] = "";
    popup_song_id = custom_song_id > 0 ? custom_song_id : 0;
    if (custom_song_id > 0) {
        char *song_name = extract_gmd_key((const char *) gmd, "kWiiUSongName", "s");
        char *artist = extract_gmd_key((const char *) gmd, "kWiiUSongArtist", "s");
        char *mb = extract_gmd_key((const char *) gmd, "kWiiUSongSize", "s");
        if (song_name && *song_name) snprintf(name, sizeof(name), "%s", song_name);
        else snprintf(name, sizeof(name), "%s %d", tr("Song"), custom_song_id);
        if (artist && *artist) snprintf(by, sizeof(by), "%s %s", tr("By:"), artist);
        if (mb && *mb) snprintf(info, sizeof(info), "SongID: %d   Size: %sMB", custom_song_id, mb);
        else snprintf(info, sizeof(info), "SongID: %d", custom_song_id);
        free(song_name);
        free(artist);
        free(mb);
    } else {
        extern const char *official_song_name(int id);
        const char *official = official_song_name(song_id);
        snprintf(name, sizeof(name), "%s", official ? official : tr("Unknown"));
    }

    ui_label_set_text(song_name_label, name);
    ui_label_set_text(song_artist_label, by);
    ui_label_set_text(song_info_label, info);
    bool missing = custom_song_id > 0 && !check_song(custom_song_id);
    ui_run_func_on_tag(&screen, "songdownload", missing ? ui_enable_element : ui_disable_element);
}

// the blue Download button: the song, with the download screen (B cancels)
static void download_song_action(UIElement *e) {
    (void)e;
    if (popup_song_id <= 0) return;
    char msg[160];
    int result = download_selected_song(popup_song_id, msg, sizeof(msg));
    if (result == ONLINE_OK) {
        ui_run_func_on_tag(&screen, "songdownload", ui_disable_element);
    } else if (result != ONLINE_CANCELLED) {
        ui_label_set_text(song_info_label, msg);
    }
}

static void set_progress() {
    normal_progress->value = level_data.normal_progress;
    practice_progress->value = level_data.practice_progress;

    char normal[32];
    char practice[32];
    snprintf(normal, sizeof(normal), "%d%%", level_data.normal_progress);
    snprintf(practice, sizeof(practice), "%d%%", level_data.practice_progress);

    ui_label_set_text(normal_progress_val, normal);
    ui_label_set_text(practice_progress_val, practice);
}

static void set_difficulty() {
    ui_image_set_image(difficulty_face, external_level_difficulty_face(stars_num), 0);
}

void external_popup_enter_from_level() {
    finish_animation(&screen_top);
    finish_animation(&screen);
}

bool external_level_is_saved(const char *gmd) {
    return strstr(gmd, "<k>kWiiUSaved</k><t/>") ||
           strstr(gmd, "<k>k5</k><s>RobTop servers</s>");
}

void online_level_progress_key(int id, char *out, size_t size) {
    snprintf(out, size, "online_%d", id);
}

void external_level_progress_key(const char *gmd, const char *name, const char *creator,
                                 char *out, size_t size) {
    if (gmd && external_level_is_saved(gmd)) {
        char *id = extract_gmd_key(gmd, "k1", "i");
        int n = id ? atoi(id) : 0;
        free(id);
        if (n > 0) {
            online_level_progress_key(n, out, size);
            return;
        }
    }
    snprintf(out, size, "ext_%.255s_%.255s", name, creator);
}

bool external_popup_fullscreen(void) {
    return fullscreen;
}

bool external_popup_init(void) {
    size_t out_size;
    char *gmd = read_file(state.custom_level_path, &out_size);
    if (!gmd) return false;
    // every level opens in the online level page (a custom .gmd too)
    fullscreen = true;
    ui_load_screen(&screen, actions, sizeof(actions) / sizeof(actions[0]),
        "romfs:/menus/downloaded_level.txt");
    ui_load_screen(&screen_top, actions, sizeof(actions) / sizeof(actions[0]),
        "romfs:/menus/downloaded_level_top.txt");

    UIAnimation animation = fullscreen ? ANIM_NONE : ANIM_ZOOM_SUBTLE;
    ui_screen_open(&screen, animation);
    ui_screen_open(&screen_top, animation);

    level_name      = (UILabel *) ui_get_element_by_tag(&screen_top, "levelname");
    creator_name    = (UILabel *) ui_get_element_by_tag(&screen_top, "creatorname");
    song_name_label   = (UILabel *) ui_get_element_by_tag(&screen, "songname");
    song_artist_label = (UILabel *) ui_get_element_by_tag(&screen, "songartist");
    song_info_label   = (UILabel *) ui_get_element_by_tag(&screen, "songinfo");
    description     = (UILabel *) ui_get_element_by_tag(&screen_top, "description");
    downloads_label = (UILabel *) ui_get_element_by_tag(&screen_top, "downloadcount");
    likes_label     = (UILabel *) ui_get_element_by_tag(&screen_top, "likecount");
    stars_label     = (UILabel *) ui_get_element_by_tag(&screen_top, "stars");
    difficulty_face = (UIImage *) ui_get_element_by_tag(&screen_top, "difficultyface");
    level_id_label  = (UILabel *) ui_get_element_by_tag(&screen_top, "levelid");
    
    like_image = (UIImage *) ui_get_element_by_tag(&screen_top, "likeimage");

    normal_progress = (UIProgressBar *) ui_get_element_by_tag(&screen, "normalprogress");
    normal_progress_val = (UILabel *) ui_get_element_by_tag(&screen, "normalprogressvalue");
    practice_progress = (UIProgressBar *) ui_get_element_by_tag(&screen, "practiceprogress");
    practice_progress_val = (UILabel *) ui_get_element_by_tag(&screen, "practiceprogressvalue");

    ui_progress_bar_set_tint(normal_progress, C2D_Color32(0, 255, 0, 255));
    ui_progress_bar_set_tint(practice_progress, C2D_Color32(0, 255, 255, 255));

    set_name_creator(gmd);
    set_description(gmd);
    set_downloads_likes(gmd);
    set_stars(gmd);
    set_difficulty();
    set_level_id(gmd);
    set_song_id(gmd);
    if (fullscreen) {
        static const char *const lengths[] = { "Tiny", "Short", "Medium", "Long", "XL" };
        char *length = extract_gmd_key(gmd, "kWiiULength", "i");
        int id = length ? atoi(length) : -1;
        UILabel *label = (UILabel *) ui_get_element_by_tag(&screen_top, "length");
        ui_label_set_text(label, id >= 0 && id < 5 ? tr(lengths[id]) : "-");
        free(length);
        fade_in_from_black();
    }
    
    free(gmd);

    yes_exit = false;
    launch_pending = false;
    deleted = false;
    in_infobox = false;
    return true;
}

void external_popup_close(bool keep_progress) {
    if (!keep_progress) free_level_progress();
    ui_unload_screen(&screen);
    ui_unload_screen(&screen_top);
    ui_unload_screen(&delete_dialog);
}

int external_popup_loop() {
    if (yes_exit) {
        if (fullscreen && get_fade_status()) return EXTERNAL_POPUP_OPEN;
        external_popup_close(false);
        if (fullscreen && !deleted) fade_in_from_black();
        return deleted ? EXTERNAL_POPUP_DELETED : EXTERNAL_POPUP_CLOSED;
    }

    set_progress();

    UIInput touch;
    touchPosition touchPos;
    hidTouchRead(&touchPos);
    touch.touchPosition = touchPos;
    touch.did_something = false;
    touch.interacted = false;
    if (delete_dialog.loaded) {
        ui_screen_update(&delete_dialog, &touch);
        if (delete_cancelled) ui_unload_screen(&delete_dialog);
        return EXTERNAL_POPUP_OPEN;
    }
    if (!in_infobox && !get_fade_status()) ui_screen_update(&screen, &touch);
    if (launch_pending) {
        launch_pending = false;
        launch_level();
        if (fullscreen) platform_trace("online: launch accepted, fading out");
        return EXTERNAL_POPUP_OPEN;
    }
    if (!get_fade_status()) ui_screen_update(&screen_top, &touch);
    
    if (in_infobox) {
        int returned = external_level_infobox_loop();
        if (returned) {
            in_infobox = false;
        }
    } 
    return false;
}

void external_popup_draw_top() {
    // the level window stays drawn under the info popup
    ui_screen_draw(&screen_top);
}

void external_popup_draw_bot() {
    ui_screen_draw(&screen);
    if (in_infobox) external_level_infobox_draw();
    if (delete_dialog.loaded) ui_screen_draw(&delete_dialog);
}
