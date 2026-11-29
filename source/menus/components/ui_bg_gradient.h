#pragma once
#include "menus/core/ui_element.h"
#include "menus/core/ui_screen.h"

// the top screen's whole width (427 on the Wii U: 3ds.h)
#define BG_GRADIENT_XSCALE (GSP_SCREEN_HEIGHT_TOP / 30.f)
#define BG_GRADIENT_YSCALE (240.f / 320)

UIImage *ui_create_bg_gradient(const UIContext *ctx);
UIElement *ui_create_bg_gradient_from_props(const UIContext *ctx, const UIPropertyList *props);
bool ui_is_bg_gradient(const UIElement *element);
