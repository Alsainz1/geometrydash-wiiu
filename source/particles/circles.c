#include "circles.h"
#include "easing.h"
#include "utils/gfx.h"
#include "state.h"
#include "main.h"
#include <stdlib.h>

// GD 2.1's own (GeometryDash.exe: CCCircleWave::create(start, end, time,
// fadeIn, easeOut) where each is made). fadeIn: the radius goes straight
// there while the opacity goes 0 -> 255 -> 0 (trifading here); without it
// the opacity goes 255 -> 0, and easeOut is cocos2d's CCEaseOut rate 2 on
// both (EASE_OUT, 2). Filled unless it says otherwise
// the pad (10 -> 40 in 0.3 s, eased out)
const UseEffectDefinition pad_use_effect = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 0,
    .duration = 0.3f,
    .start_opacity = 1,
    .end_opacity = 0,
    .start_rad = 10,
    .end_rad = 40,
    .hollow = false,
    .trifading = false,
    .start_opacity_ease = EASE_OUT,
    .end_opacity_ease = EASE_OUT,
    .start_rad_ease = EASE_OUT,
    .end_rad_ease = EASE_OUT,
};
// an orb used (PlayerObject's ring jump: 35 -> 5 in 0.35 s, fading in and out)
const UseEffectDefinition orb_use_effect = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 0,
    .duration = 0.35f,
    .start_opacity = 0,
    .end_opacity = 1,
    .start_rad = 35,
    .end_rad = 5,
    .hollow = false,
    .trifading = true,
    .start_opacity_ease = EASE_LINEAR,
    .end_opacity_ease = EASE_LINEAR,
    .start_rad_ease = EASE_LINEAR,
    .end_rad_ease = EASE_LINEAR,
};
// a portal gone through (50 -> 2 in 0.25 s, fading in and out)
const UseEffectDefinition portal_use_effect = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 0,
    .duration = 0.25f,
    .start_opacity = 0,
    .end_opacity = 1,
    .start_rad = 50,
    .end_rad = 2,
    .hollow = false,
    .trifading = true,
    .start_opacity_ease = EASE_LINEAR,
    .end_opacity_ease = EASE_LINEAR,
    .start_rad_ease = EASE_LINEAR,
    .end_rad_ease = EASE_LINEAR,
};
// an orb touched (RingObject): two at once, a filled circle closing in
// (25 -> 5 in 0.3 s) and a 4 px outline going out (5 -> 60, eased out).
// It was one outline going out to 65: twice GD's size
const UseEffectDefinition orb_collide_effect = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 1,
    .duration = 0.3f,
    .start_opacity = 1,
    .end_opacity = 0,
    .start_rad = 25,
    .end_rad = 5,
    .hollow = false,
    .trifading = false,
    .start_opacity_ease = EASE_LINEAR,
    .end_opacity_ease = EASE_LINEAR,
    .start_rad_ease = EASE_LINEAR,
    .end_rad_ease = EASE_LINEAR,
};
const UseEffectDefinition orb_collide_ring_effect = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 1,
    .duration = 0.3f,
    .start_opacity = 1,
    .end_opacity = 0,
    .start_rad = 5,
    .end_rad = 60,
    .hollow = true,
    .trifading = false,
    .start_opacity_ease = EASE_OUT,
    .end_opacity_ease = EASE_OUT,
    .start_rad_ease = EASE_OUT,
    .end_rad_ease = EASE_OUT,
    .line_thickness = 2.f   // GD's 4 px at its 2x art
};

// both of an orb's touch circles, in the color the orb gives them
void add_orb_touch_effect(float x, float y, int obj, UseEffectPool *pool, float r, float g, float b) {
    UseEffect *e = add_use_effect(x, y, obj, &orb_collide_effect, pool);
    if (e) { e->def.colorR = r; e->def.colorG = g; e->def.colorB = b; }
    e = add_use_effect(x, y, obj, &orb_collide_ring_effect, pool);
    if (e) { e->def.colorR = r; e->def.colorG = g; e->def.colorB = b; }
}
const UseEffectDefinition speed_collide_effect = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 1,
    .duration = 0.4f,
    .start_opacity = .7f,
    .end_opacity = 0,
    .start_rad = 5,
    .end_rad = 75,
    .hollow = true,
    .trifading = false,
    .start_opacity_ease = EASE_IN,
    .end_opacity_ease = EASE_OUT,
    .start_rad_ease = EASE_OUT,
    .end_rad_ease = EASE_OUT,
    .line_thickness = 2.0f
};
const UseEffectDefinition death_effect = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 1,
    .duration = 0.5f,
    .start_opacity = 0.9f,
    .end_opacity = 0,
    .start_rad = 8,
    .end_rad = 80,
    .hollow = false,
    .trifading = false,
    .start_opacity_ease = EASE_IN,
    .end_opacity_ease = EASE_LINEAR,
    .start_rad_ease = QUAD_OUT,
    .end_rad_ease = QUAD_OUT,
};
const UseEffectDefinition tap_effect = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 0,
    .duration = 0.25f,
    .start_opacity = 1,
    .end_opacity = 0,
    .start_rad = 1,
    .end_rad = 40,
    .hollow = false,
    .trifading = false,
    .start_opacity_ease = EASE_IN,
    .end_opacity_ease = EASE_LINEAR,
    .start_rad_ease = QUAD_OUT,
    .end_rad_ease = QUAD_OUT,
};
const UseEffectDefinition coin_use_effect = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 0,
    .duration = 0.4f,
    .start_opacity = 0.03f,
    .end_opacity = 0.90f,
    .start_rad = 30,
    .end_rad = 4,
    .hollow = false,
    .trifading = true,
    .start_opacity_ease = CUBIC_OUT,
    .end_opacity_ease = EASE_LINEAR,
    .start_rad_ease = EASE_LINEAR,
    .end_rad_ease = EASE_LINEAR,
};
const UseEffectDefinition coin_radius_effect = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 0,
    .duration = 0.35f,
    .start_opacity = .7f,
    .end_opacity = 0,
    .start_rad = 0,
    .end_rad = 65,
    .hollow = true,
    .trifading = false,
    .start_opacity_ease = EASE_IN,
    .end_opacity_ease = EASE_OUT,
    .start_rad_ease = QUAD_OUT,
    .end_rad_ease = QUAD_OUT,
    .line_thickness = 2.5f
};
const UseEffectDefinition wave_radius_effect = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 1,
    .duration = 0.44f,
    .start_opacity = .7f,
    .end_opacity = 0,
    .start_rad = 5,
    .end_rad = 80,
    .hollow = true,
    .trifading = false,
    .start_opacity_ease = EASE_IN,
    .end_opacity_ease = EASE_OUT,
    .start_rad_ease = QUAD_OUT,
    .end_rad_ease = QUAD_OUT,
    .line_thickness = 2.0f
};
const UseEffectDefinition size_change_big_effect = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 0,
    .duration = 0.4f,
    .start_opacity = 0.95f,
    .end_opacity = 0,
    .start_rad = 5,
    .end_rad = 40,
    .hollow = false,
    .trifading = false,
    .start_opacity_ease = EASE_IN,
    .end_opacity_ease = EASE_LINEAR,
    .start_rad_ease = EASE_OUT,
    .end_rad_ease = EASE_OUT,
}; 

const UseEffectDefinition end_wall_filled_first = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 0,
    .duration = 0.5f,
    .start_opacity = 1.f,
    .end_opacity = 0,
    .start_rad = 2.5f,
    .end_rad = 250,
    .hollow = false,
    .trifading = false,
    .start_opacity_ease = EASE_IN,
    .end_opacity_ease = EASE_OUT,
    .start_rad_ease = QUAD_OUT,
    .end_rad_ease = QUAD_OUT,
}; 

const UseEffectDefinition end_wall_filled_second = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 0,
    .duration = 0.8f,
    .start_opacity = 1.f,
    .end_opacity = 0,
    .start_rad = 2.5f,
    .end_rad = SCREEN_WIDTH_AREA,
    .hollow = false,
    .trifading = false,
    .start_opacity_ease = EASE_IN,
    .end_opacity_ease = EASE_LINEAR,
    .start_rad_ease = QUAD_OUT,
    .end_rad_ease = QUAD_OUT,
}; 

const UseEffectDefinition end_wall_filled_title = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 0,
    .duration = 1.f,
    .start_opacity = 0.9f,
    .end_opacity = 0,
    .start_rad = 25.f,
    .end_rad = 250.f,
    .hollow = false,
    .trifading = false,
    .start_opacity_ease = EASE_IN,
    .end_opacity_ease = EASE_LINEAR,
    .start_rad_ease = QUAD_OUT,
    .end_rad_ease = QUAD_OUT,
}; 

const UseEffectDefinition end_wall_firework_circle = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 0,
    .duration = 0.5f,
    .start_opacity = 0.f,
    .end_opacity = 1.f,
    .start_rad = 10.f,
    .end_rad = 42.5f,
    .hollow = false,
    .trifading = true,
    .start_opacity_ease = CUBIC_OUT,
    .end_opacity_ease = EASE_LINEAR,
    .start_rad_ease = EASE_LINEAR,
    .end_rad_ease = EASE_LINEAR,
}; 

const UseEffectDefinition end_wall_circunference = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 0,
    .duration = 0.5f,
    .start_opacity = 0.f,
    .end_opacity = 1.f,
    .start_rad = 2.5f,
    .end_rad = SCREEN_WIDTH_AREA,
    .line_thickness = 1.8f,
    .hollow = true,
    .trifading = true,
    .start_opacity_ease = EASE_LINEAR,
    .end_opacity_ease = EASE_LINEAR,
    .start_rad_ease = EASE_LINEAR,
    .end_rad_ease = EASE_LINEAR,
}; 

const UseEffectDefinition respawn_effect = {
    .colorR = 1, 
    .colorG = 1,
    .colorB = 1,
    .duration = 0.3f,
    .start_opacity = 0.1f,
    .end_opacity = 0.95f,
    .start_rad = 67.f,
    .end_rad = 3.f,
    .hollow = true,
    .trifading = true,
    .start_opacity_ease = CUBIC_OUT,
    .end_opacity_ease = EASE_LINEAR,
    .start_rad_ease = EASE_LINEAR,
    .end_rad_ease = EASE_LINEAR,
    .line_thickness = 1.f
}; 

UseEffectPool use_effects_top = {
    .stationary = false
};
UseEffectPool use_effects_top_above_level = {
    .stationary = false
};
UseEffectPool use_effects_bot = {
    .stationary = true
};

void init_default_use_effect_pools() {
    init_use_effect_pool(&use_effects_top, MAX_USE_EFFECTS);
    init_use_effect_pool(&use_effects_top_above_level, MAX_USE_EFFECTS);
    init_use_effect_pool(&use_effects_bot, MAX_USE_EFFECTS);
}

UseEffectPool *get_use_effect_array_ptr(int screen) {
    switch (screen) {
        case GFX_TOP:
            return &use_effects_top;
            
        case GFX_BOTTOM:
            return &use_effects_bot;
        
        case GFX_TOP_BUT_ABOVE_LEVEL:
            return &use_effects_top_above_level;
    }
    return &use_effects_top;
}

void init_use_effect_pool(UseEffectPool *pool, int capacity) {
    pool->pool = (UseEffect *) malloc(sizeof(UseEffect) * capacity);
    if (pool->pool) {
        memset(pool->pool, 0, sizeof(UseEffect) * capacity);
    }
    pool->capacity = capacity;
}

UseEffect *add_use_effect(float x, float y, int obj, const UseEffectDefinition *def, UseEffectPool *pool) {
    UseEffect *ptr = pool->pool;
    if (!ptr) return NULL;

    for (size_t i = 0; i < pool->capacity; i++) {
        UseEffect *effect = &ptr[i];
        if (!effect->active) {
            effect->active = true;

            effect->x = x;
            effect->y = y;
            
            // Struct copy
            effect->def = *def;

            effect->obj = obj;

            effect->mid_rad = (effect->def.end_rad + effect->def.start_rad) / 2;
            effect->mid_opacity = (effect->def.end_opacity + effect->def.start_opacity) / 2;

            effect->elapsed = 0;

            effect->index = i;
            return effect;
        }
    }
    return NULL;
}

void update_use_effects(float delta, UseEffectPool *pool) {
    UseEffect *ptr = pool->pool;
    if (!ptr) return;

    for (size_t i = 0; i < pool->capacity; i++) {
        UseEffect *effect = &ptr[i];
        if (effect->active) {
            float progress = (effect->elapsed / effect->def.duration);
            float duration_halved = effect->def.duration / 2;

            float opacity;
            if (effect->def.trifading) {
                if (progress < 0.5f) {
                    opacity = easeValue(effect->def.start_opacity_ease, effect->def.start_opacity, effect->def.end_opacity, effect->elapsed, duration_halved, 2.f);
                } else {
                    opacity = easeValue(effect->def.end_opacity_ease, effect->def.end_opacity, effect->def.start_opacity, effect->elapsed - duration_halved, duration_halved, 2.f);
                }
            } else {
                // Merge both easings if both are the same
                if (effect->def.start_opacity_ease == effect->def.end_opacity_ease) {
                    opacity = easeValue(effect->def.start_opacity_ease, effect->def.start_opacity, effect->def.end_opacity, effect->elapsed, effect->def.duration, 2.f);
                } else {
                    if (progress < 0.5f) {
                        opacity = easeValue(effect->def.start_opacity_ease, effect->def.start_opacity, effect->mid_opacity, effect->elapsed, duration_halved, 2.f);
                    } else {
                        opacity = easeValue(effect->def.end_opacity_ease, effect->mid_opacity, effect->def.end_opacity, effect->elapsed - duration_halved, duration_halved, 2.f);
                    }
                }
            }

            effect->opacity = opacity;

            float rad;

            // Merge both easings if both are the same
            if (effect->def.start_rad_ease == effect->def.end_rad_ease) {
                rad = easeValue(effect->def.start_rad_ease, effect->def.start_rad, effect->def.end_rad, effect->elapsed, effect->def.duration, 2.f);
            } else {
                if (progress < 0.5f) {
                    rad = easeValue(effect->def.start_rad_ease, effect->def.start_rad, effect->mid_rad, effect->elapsed, duration_halved, 2.f);
                } else {
                    rad = easeValue(effect->def.end_rad_ease, effect->mid_rad, effect->def.end_rad, effect->elapsed - duration_halved, duration_halved, 2.f);
                }
            }

            effect->rad = rad;

            effect->elapsed += delta;
            if (effect->elapsed >= effect->def.duration) {
                effect->active = false;
            }
        }
    }
}

void clear_use_effects(UseEffectPool *pool) {
    UseEffect *ptr = pool->pool;
    if (!ptr) return;

    for (size_t i = 0; i < pool->capacity; i++) {
        ptr[i].active = false;
    }
}

void draw_use_effects(UseEffectPool *pool) {
    UseEffect *ptr = pool->pool;
    if (!ptr) return;

    for (size_t i = 0; i < pool->capacity; i++) {
        UseEffect *effect = &ptr[i];
        if (effect->active) {
            float x = effect->x;
            float y = effect->y;
            float size = effect->rad;

            float r = effect->def.colorR;
            float g = effect->def.colorG;
            float b = effect->def.colorB;
            float a = effect->opacity;

            int fade_x = 0;
            int fade_y = 0;

            float fade_scale = 1.f;
            float opacity = 1.f;

            // If stationary, dont convert to screen space
            if (!pool->stationary) {
                // If obj is positive, it is an object, else it is a player
                if (effect->obj >= 0) { // Obj
                    float tmp_x = (x - state.camera_x);
                    float fade_scale = 1.f;
                    get_fade_vars(effect->obj, tmp_x, &fade_x, &fade_y, &fade_scale);

                    opacity = obj_edge_fade(tmp_x, SCREEN_WIDTH / SCALE) / 255.f;

                    x = get_mirror_x(tmp_x + fade_x, state.mirror_factor);
                    y = GSP_SCREEN_WIDTH - ((y - state.camera_y));  
                } else if (effect->obj == USE_EFFECT_OBJ_NOTHING) { // No objects
                    x = get_mirror_x((x - state.camera_x), state.mirror_factor);
                    y = GSP_SCREEN_WIDTH - ((y - state.camera_y));  
                } else { // Player
                    float tmp_x;
                    float tmp_y;
                    if (effect->obj == USE_EFFECT_OBJ_P1) {
                        tmp_x = state.player.x;
                        tmp_y = state.player.y;
                    } else { // P2
                        tmp_x = state.player2.x;
                        tmp_y = state.player2.y;
                    }
                    
                    x = get_mirror_x(tmp_x - state.camera_x, state.mirror_factor);
                    y = GSP_SCREEN_WIDTH - ((tmp_y - state.camera_y));
                }
            }

            u32 color = C2D_Color32f(r, g, b, a * opacity);

            if (effect->def.hollow) {
                custom_circunference(x, y + fade_y, size * fade_scale, color, effect->def.line_thickness);
            } else {
                custom_circle(x, y + fade_y, size * fade_scale, color);
            }
        }
    }
}