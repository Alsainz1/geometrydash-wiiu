#include <3ds.h>
#include <citro2d.h>
#include "menus/core/ui_element.h"
#include "menus/core/ui_screen.h"
#include "math_helpers.h"
#include "menus/components/ui_list.h"
#include "menus/components/ui_window.h"
#include "menus/components/ui_textbox.h"
#include "menus/components/ui_image.h"
#include "menus/components/ui_progress_bar.h"
#include "menus/components/ui_label.h"
#include "menus/components/ui_button.h"
#include "fonts/bigFont.h"
#include "main.h"
#include "easing.h"
#include "color_channels.h"
#include "mp3_player.h"
#include "graphics.h"
#include "main_menu.h"
#include "level_select.h"
#include "state.h"

#include "settings.h"
#include "saved_levels.h"
#include "external_levels.h"
#include "external_popup.h"
#include "utils/json_config.h"
#include "search_menu.h"
#include "creator_menu.h"
#include "download_level.h"
#include "info_card.h"
#include "soggy.h"

#include "gameplay.h"

#include "save/config.h"
#include "utils/folders.h"
#include "level_loading.h"

static int new_state = 0;
static bool exit_flag = false;
static bool show_download_result;
static bool download_pending;

static UIImage *bg_gradient;
static UIImage *bg_gradient_top;

static void action_exit(UIElement *e) {
    exit_flag = true;
    set_fade_status(FADE_STATUS_OUT);
}

static void action_open_external_menu(UIElement *e) {
    external_from_extras = false;
    external_mappacks_mode = false;
    external_saved_mode = false;
    new_state = STATE_EXTERNAL_LEVELS;
    set_fade_status(FADE_STATUS_OUT);
}

static void action_open_saved_menu(UIElement *e) {
    action_open_external_menu(e);
    external_saved_mode = true;
}

static void action_open_search_menu(UIElement *e) {
    (void)e;
#ifdef WIIU_ONLINE_SEARCH
    new_state = STATE_SEARCH_MENU;
    set_fade_status(FADE_STATUS_OUT);
#else
    download_pending = true;
#endif
}

// Extras contains the Meltdown levels and map packs.
static void action_open_extras_menu(UIElement *e) {
    new_state = STATE_EXTRAS_MENU;
    set_fade_status(FADE_STATUS_OUT);
}

static void action_open_soggy_menu(UIElement *e) {
    new_state = STATE_SOGGY;
    set_fade_status(FADE_STATUS_OUT);
    playing_menu_loop = false;
}

static UIAction actions[] = {
    {"exit", action_exit },
    {"external", action_open_external_menu},
    {"saved", action_open_saved_menu},
    {"search", action_open_search_menu},
    {"extras", action_open_extras_menu},
    {"create", action_open_soggy_menu},
};

void creator_menu_loop() {
    exit_flag = false;
    show_download_result = false;
    download_pending = false;
    external_start_level = false;
    bool show_downloaded_level = false;
    new_state = STATE_CREATOR_MENU;

    ui_load_screen(&default_screen, actions, sizeof(actions) / sizeof(actions[0]), "romfs:/menus/creator_menu.txt");
    bg_gradient = (UIImage *) ui_get_element_by_tag(&default_screen, "gradient");
    ui_load_screen(&default_screen_top, actions, sizeof(actions) / sizeof(actions[0]), "romfs:/menus/creator_menu_top.txt");
    bg_gradient_top = (UIImage *) ui_get_element_by_tag(&default_screen_top, "gradient_top");

    ui_image_set_tint(bg_gradient, C2D_Color32(50, 110, 255, 255));
    ui_image_set_tint(bg_gradient_top, C2D_Color32(50, 110, 255, 255));

    if (gotSogged) ui_button_set_image((UIButton *) ui_get_element_by_tag(&default_screen, "create_button"), 20, 1);

    set_fade_status(FADE_STATUS_IN);

    if (!playing_menu_loop) {
        play_mp3("romfs:/songs/menuLoop.mp3", true, 0);
        playing_menu_loop = true;
    }

    while (aptMainLoop()) {
        hidScanInput();

        UIInput touch;
        touchPosition touchPos;
        hidTouchRead(&touchPos);
        touch.touchPosition = touchPos;
        touch.did_something = false;
        touch.interacted = false;
        if (!show_download_result && !show_downloaded_level) {
            ui_screen_update(&default_screen, &touch);
        }
        if (download_pending) {
            char result[256];
            int saved_id;
            download_pending = false;
            if (download_by_id(result, sizeof(result), &saved_id)) {
                if (saved_id) {
                    snprintf(state.custom_level_path, sizeof(state.custom_level_path),
                             USER_LEVELS_DIR "/%d.gmd", saved_id);
                    external_mappacks_mode = false;
                    external_from_extras = false;
                    show_downloaded_level = external_popup_init();
                }
                if (!show_downloaded_level) {
                    info_card_init();
                    set_info_content(result);
                    show_download_result = true;
                }
            }
        }
        if (show_downloaded_level && external_popup_loop()) {
            show_downloaded_level = false;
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

            if (show_downloaded_level) external_popup_draw_bot();
            else ui_screen_draw(&default_screen);

            if (show_download_result && info_card_loop()) {
                show_download_result = false;
            }

            change_blending(true);
            draw_touch_effect();
            change_blending(false);

            // Top screen, drawn once per eye when 3D is on
            for (int eye = 0; begin_top_eye(eye); eye++) {
                draw_fade();

                begin_eye_layer(DEPTH_UI);
                if (!show_downloaded_level) ui_screen_draw(&default_screen_top);
                end_eye_layer();
                if (show_downloaded_level) {
                    begin_eye_layer(DEPTH_POPUP);
                    external_popup_draw_top();
                    end_eye_layer();
                }
            }
            C2D_ViewReset();
            C3D_FrameEnd(0);
        } while (handle_fading());

        if (external_start_level) {
            external_saved_mode = true;
            stop_mp3();
            playing_menu_loop = false;
            game_state = STATE_GAME;
            break;
        }
        if (exit_flag) {
            game_state = STATE_MAIN_MENU;
            break;
        }

        if (new_state != STATE_CREATOR_MENU) {
            game_state = new_state;
            break;
        }
    }
    C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));

    ui_unload_screen(&default_screen);
    ui_unload_screen(&default_screen_top);
    if (show_downloaded_level) external_popup_close(external_start_level);
}
