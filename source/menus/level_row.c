#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include "fonts/bigFont.h"
#include "text.h"
#include "menus/components/ui_button.h"
#include "menus/components/ui_image.h"
#include "menus/components/ui_label.h"
#include "menus/components/ui_rectangle.h"
#include "menus/components/ui_window_button.h"
#include "menus/level_row.h"
#include "utils/i18n.h"

static UILabel *row_label(const UIContext *ctx, UIElement *row, const char *text, float x, float y, float scale) {
    UILabel *label = ui_create_label(ctx);
    if (!label) return NULL;
    label->parse_tags = false;
    ui_label_set_text(label, text);
    ui_element_set_position((UIElement *) label, x, y);
    ui_element_set_scale((UIElement *) label, scale);
    ui_element_add_child(row, (UIElement *) label);
    return label;
}

static void row_icon(const UIContext *ctx, UIElement *row, int id, float x, float y, float scale) {
    UIImage *icon = ui_create_image(ctx);
    if (!icon) return;
    ui_image_set_image(icon, id, 0);
    ui_element_set_position((UIElement *) icon, x, y);
    ui_element_set_scale((UIElement *) icon, scale);
    ui_element_add_child(row, (UIElement *) icon);
}

static void compact_count(const char *source, char *text, size_t size) {
    char *end;
    long long value = strtoll(source, &end, 10);
    const char *sign = value < 0 ? "-" : "";
    unsigned long long count = value < 0 ? 0ULL - (unsigned long long)value : (unsigned long long)value;
    if (*end || end == source || count < 1000) snprintf(text, size, "%s", source);
    else if (count >= 999500) snprintf(text, size, "%s%lluM", sign, (count + 500000) / 1000000);
    else snprintf(text, size, "%s%lluK", sign, (count + 500) / 1000);
}

UIElement *create_level_row(const UIContext *ctx, float width, int index, const LevelRow *data,
                            UIActionFn action, void *userdata, void (*destroy)(void *)) {
    UIElement *row = (UIElement *)ui_create_rectangle(ctx);
    if (!row) return NULL;
    ui_rectangle_set_color((UIRectangle *)row, index & 1
        ? C2D_Color32(193, 114, 61, 255) : C2D_Color32(161, 88, 43, 255));
    ui_element_set_size(row, width, 48);

    float left = -width * 0.5f;
    char byline[120], percent[16], stars[16], download_text[24], like_text[24];
    snprintf(byline, sizeof(byline), "%s %s", tr("By"), data->creator);
    snprintf(percent, sizeof(percent), "%d%%", data->progress);
    snprintf(stars, sizeof(stars), "%d", data->stars);
    UILabel *name = row_label(ctx, row, data->name, left + 41, -15, 0.52f);
    float title_width = width - 137;
    if (name) ui_element_set_size((UIElement *)name, title_width, 0);
    UILabel *author = row_label(ctx, row, byline, left + 41, 0, 0.36f);
    if (author) {
        author->font = 2;
        ui_element_set_size((UIElement *)author, width - 105, 0);
    }
    float name_width = get_longest_line_length(&bigFont_fontCharset, 0.52f, data->name);
    if (name_width > title_width) name_width = title_width;
    UILabel *progress = row_label(ctx, row, percent, left + 46 + name_width, -15, 0.35f);
    if (progress) progress->font = 2;
    row_icon(ctx, row, data->face, left + 20, -5, 0.72f);
    if (data->stars > 0) {
        UILabel *rating = row_label(ctx, row, stars, left + 11, 15, 0.33f);
        if (rating) rating->font = 2;
        row_icon(ctx, row, 408, left + 29, 15, 0.45f);
    }

    static const char *const lengths[] = {"Tiny", "Short", "Medium", "Long", "XL", "Platformer"};
    row_icon(ctx, row, 197, left + 46, 15, 0.47f);
    UILabel *length = row_label(ctx, row, data->length >= 0 && data->length < 6
                                ? tr(lengths[data->length]) : "-", left + 54, 15, 0.33f);
    if (length) ui_element_set_size((UIElement *)length, 41, 0);
    row_icon(ctx, row, 163, left + 103, 15, 0.56f);
    compact_count(data->downloads, download_text, sizeof(download_text));
    UILabel *downloads = row_label(ctx, row, download_text, left + 112, 15, 0.33f);
    if (downloads) ui_element_set_size((UIElement *)downloads, 42, 0);
    row_icon(ctx, row, data->likes[0] == '-' && data->likes[1] ? 56 : 166, left + 164, 15, 0.56f);
    compact_count(data->likes, like_text, sizeof(like_text));
    UILabel *likes = row_label(ctx, row, like_text, left + 174, 15, 0.33f);
    if (likes) ui_element_set_size((UIElement *)likes, width - 225, 0);

    UIWindowButton *button = ui_create_window_button(ctx);
    if (!button) {
        ui_destroy_tree(row);
        return NULL;
    }
    UIElement *view = (UIElement *)button;
    view->userdata = userdata;
    view->userdata_destroy = destroy;
    ui_element_set_action(view, action);
    ui_window_button_set_style(button, data->needs_download ? 10 : 5);
    ui_button_set_text((UIButton *)button, tr(data->needs_download ? "Get It" : "View"));
    button->base.textScale = 0.44f;
    ui_element_set_position(view, -left - 32, -5);
    ui_element_set_size(view, 49, 23);
    ui_element_add_child(row, view);
    return row;
}
