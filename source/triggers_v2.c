/*
triggers_v2.c - the triggers GD 2.0 added, for the PSP build

Groups: an object can be in a few of them (its key 57, "1.2.3"); the 2.0
triggers act on a group (their key 51):

  move   (901)   moves the group by (28, 29) over a time (10), eased (30, 85);
                 or follows the player's x/y for that time (58, 59)
  alpha  (1007)  fades the group to an opacity (35) over a time (10)
  toggle (1049)  turns the group off or back on (56): off, it isn't drawn,
                 doesn't collide, and its triggers don't run
  spawn  (1268)  after a delay (63), runs the group's triggers that only a
                 spawn starts (62)
  pulse  (1006)  a color over a channel or a group (52): in (45), held (46),
                 out (47); a color (7, 8, 9) or an HSV change (48, 49) of a
                 channel's color (50)
  rotate (1346)  GD 2.1: turns the group by degrees (68, plus 69 whole turns)
                 around the center group's object (71) over a time (10),
                 eased (30, 85); each object turns with it unless locked (70)

A group's movement is kept as its total offset: an object is where the
level put it plus its groups' offsets, so going back (a death, a practice
checkpoint) puts everything where it was. A rotation is kept the same way:
each object's displacement by rotations so far and its own extra turn. How these behave follows OpenGD
(github.com/Open-GD/OpenGD) and the decompiled GD 2.113.
*/
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "triggers_v2.h"
#include <stdio.h>
#include "color.h"
#include "level_loading.h"
#include "main.h"
#include "objects.h"
#include "state.h"
#include "player/collision.h"
#include "graphics.h" // TEXT_OBJECT

#define MAX_GROUP   1000
#define MAX_MOVES   128
#define MAX_SPAWNS  64
#define MAX_PULSES  64
#define MAX_ROTS    128

#define TRIG_MOVE   901
#define TRIG_PULSE  1006
#define TRIG_ALPHA  1007
#define TRIG_TOGGLE 1049
#define TRIG_SPAWN  1268
#define TRIG_ROTATE 1346
#define TRIG_SHAKE  1520
#define TRIG_ANIMATE 1585 // GD 2.1: plays one of a monster's animations
// GD 2.1's items: pickups add to an item's count, count triggers watch it,
// instant counts compare it when passed, the counter shows it
#define TRIG_COUNT 1611
#define TRIG_INSTANT_COUNT 1811
#define TRIG_STOP 1616      // stops a group's moves and rotations
#define COUNTER_DISPLAY 1615
#define ITEM_MAX 1100
#define MAX_COUNTS 64
static bool is_pickup(int id) {
    return id == 1614 || id == 1587 || id == 1589 || id == 1598;  // (1275 is the key: KEY_OBJ)
}

void run_trigger(int obj);                          // color_channels.c
void move_object_section(int obj, float old_x, float old_y); // level_loading.c

typedef struct {
    u16 target;          // 51
    u8 easing;           // 30
    u8 pulse_mode;       // 48: 0 a color, 1 an HSV change
    u8 pulse_target;     // 52: 0 a color channel, 1 a group
    bool lock_x, lock_y; // 58, 59
    bool main_only, detail_only; // 65, 66
    bool activate;       // 56
    bool spawn_only;     // 62
    bool s_add, v_add;   // 49's 4th and 5th
    float dx, dy;        // 28, 29
    float rate;          // 85
    float opacity;       // 35
    float fade_in, hold, fade_out; // 45, 46, 47
    float spawn_delay;   // 63
    float h, s, v;       // 49
    int copied;          // 50
    u16 center;          // 71: the rotation's center group
    float degrees;       // 68, plus 360 for each of 69
    bool lock_rot;       // 70: the objects keep their own turn
    float shake;         // 75: how hard a shake trigger shakes
    float shake_every;   // 84: seconds between its jolts (0: every frame)
    int anim;            // 76: an animate trigger's animation
    int item;            // 80: the item ID (pickups, counts, the counter)
    int count;           // 77: a count trigger's number
    int compare;         // 88: an instant count's test (0 equal, 1 larger, 2 smaller)
    bool subtract;       // 78: a pickup takes one away
} Trig;

typedef struct {
    float dx, dy;        // the group's offset so far
    float prev_dy, vy;   // last frame's dy, and its speed up (units a second)
    float fdy;           // how far it went up this frame
    // this frame's moves that were over within it (an instant move): GD runs
    // moves every physics step (1/240 s), so one of those is its whole
    // distance in a step, not spread over the frame (fast_v: that speed)
    float fast_dy, fast_v;
    // moves run on each physics step (trig2_step), as GD's: this step's speed
    // up and rise (GD's ground speed: what a block carrying the player gives
    // it), what the steps moved it this frame, and the rest (moves started
    // after the steps, instant ones, the lock's remainder: carry_v over the
    // next frame, rest_dy on its first step), and the player-follow's last step
    float step_v, step_rise, stepped_dy, carry_v, rest_dy, follow_dy;
    float alpha, a_from, a_to, a_t, a_dur;
    bool a_active;
    bool off;
    unsigned char anim1; // an animate trigger's animation + 1 (0: none yet)
    float anim_t0;       // when it started (st.clock)
} Group;

typedef struct {
    bool active;
    u8 easing;
    bool lock_x, lock_y;
    u16 group;
    float dx, dy, dur, t, done_x, done_y, rate;
    bool fresh;          // started after this frame's steps: trig2_update catches it up
} Move;

typedef struct {
    bool active;
    u16 group;
    float left;
} Spawn;

typedef struct {
    bool active;
    u8 easing;
    bool lock_rot;
    u16 group, center;
    float degrees, dur, t, done, rate;
} Rot;

typedef struct {
    bool active;
    u8 target_type;
    bool hsv, s_add, v_add, main_only, detail_only;
    u16 target;
    int copied;
    Color color;
    float h, s, v;
    float fade_in, hold, fade_out, t;
} Pulse;

typedef struct {
    int max_group;      // the level's highest
    Group groups[MAX_GROUP];
    Move moves[MAX_MOVES];
    Spawn spawns[MAX_SPAWNS];
    Pulse pulses[MAX_PULSES];
    Rot rots[MAX_ROTS];
    float player_x, player_y; // last frame's, for the moves that follow it
    bool player_hidden;       // GD 2.1's hide player trigger (1612), until a show (1613)
    // a shake: its strength, time left, time to the next jolt, the jolt
    float shake, shake_left, shake_every, shake_next, shake_x, shake_y;
    float clock;         // seconds since the level (re)started: the animations' clock
    short items[ITEM_MAX];  // the items' counts
    struct { u16 item, group; int count; bool activate, live; } counts[MAX_COUNTS];
} State;

static State st;

float *trig2_obj_scale;

static Trig *trigs;
static int ntrigs, trigs_cap;
static int *trig_of;            // object -> trigs[] or -1
static int nobjs;

// the groups each object is in, and the objects of each group
static int *og_start;
static u8 *og_count;
static u16 *og_data;
static int og_len, og_cap;
static int gm_start[MAX_GROUP + 1];
static int *gm_data;
static float *orig_x, *orig_y;  // where the level put them (grouped objects)
static float *orig_rot;         // and how it turned them
// what rotate triggers did to each object so far: moved it, turned it
static float *rot_dx, *rot_dy, *rot_ang;
static bool has_rotations;      // the level has rotate triggers

// channels a pulse changed this frame, and their own colors
static int pulsed[MAX_PULSES];
static Color pulsed_base[MAX_PULSES];
static int npulsed;
// active pulses that target a group (the ones trig2_object_color looks for)
static int group_pulses;

/* ---- loading -------------------------------------------------------- */

static void ensure_arrays(void) {
    if (trig_of && nobjs == objects.count) return;
    trig2_free();
    nobjs = objects.count;
    trig_of = malloc(sizeof(int) * nobjs);
    og_start = calloc(nobjs, sizeof(int));
    og_count = calloc(nobjs, sizeof(u8));
    trig2_obj_scale = malloc(sizeof(float) * nobjs);
    for (int i = 0; trig_of && i < nobjs; i++) trig_of[i] = -1;
    for (int i = 0; trig2_obj_scale && i < nobjs; i++) trig2_obj_scale[i] = 1.f;
}

static bool is_v2_trigger(int id) {
    return id == TRIG_MOVE || id == TRIG_PULSE || id == TRIG_ALPHA || id == TRIG_TOGGLE || id == TRIG_SPAWN
        || id == TRIG_ROTATE || id == TRIG_SHAKE || id == TRIG_ANIMATE
        || id == TRIG_COUNT || id == TRIG_INSTANT_COUNT || id == TRIG_STOP;
}

// color triggers: run by color_channels.c, their 2.0 opacity and copy from here
static bool is_color_trigger(int id) {
    switch (id) {
        case BG_TRIGGER: case GROUND_TRIGGER: case LINE_TRIGGER: case V2_0_LINE_TRIGGER:
        case OBJ_TRIGGER: case OBJ_2_TRIGGER: case COL2_TRIGGER: case COL3_TRIGGER:
        case COL4_TRIGGER: case THREEDL_TRIGGER: case COL_TRIGGER: case 900:
            return true;
    }
    return false;
}

static bool has_params(int id) {
    return is_v2_trigger(id) || is_color_trigger(id) || is_pickup(id) || id == COUNTER_DISPLAY
        || id == 1594;  // the custom orb (its group, 51, and 56)
}

// the pickups taken this attempt (hidden, not taken again)
static bool *picked;

static Trig *new_trig(int obj) {
    if (ntrigs == trigs_cap) {
        trigs_cap = trigs_cap ? trigs_cap * 2 : 256;
        trigs = realloc(trigs, sizeof(Trig) * trigs_cap);
    }
    Trig *t = &trigs[ntrigs];
    memset(t, 0, sizeof(*t));
    t->rate = 2.f;
    t->opacity = 1.f;
    t->copied = -1;
    t->s = t->v = 1.f;
    trig_of[obj] = ntrigs++;
    return t;
}

void trig2_parse_object(int obj, char **tokens, int count) {
    ensure_arrays();
    if (!trig_of || !og_start || !og_count) return;

    int id = objects.id[obj];
    Trig *t = NULL;
    bool spawn_only = false;

    for (int i = 0; i + 1 < count; i += 2) {
        int key = atoi(tokens[i]);
        const char *v = tokens[i + 1];

        if (key == 57) {
            // its groups
            og_start[obj] = og_len;
            const char *p = v;
            while (*p && og_count[obj] < MAX_GROUPS_PER_OBJECT) {
                int g = atoi(p);
                if (g > 0 && g < MAX_GROUP) {
                    if (og_len == og_cap) {
                        og_cap = og_cap ? og_cap * 2 : 4096;
                        og_data = realloc(og_data, sizeof(u16) * og_cap);
                    }
                    og_data[og_len++] = g;
                    og_count[obj]++;
                    if (g > st.max_group) st.max_group = g;
                }
                while (*p && *p != '.') p++;
                if (*p == '.') p++;
            }
            continue;
        }
        if (key == 62) spawn_only = atoi(v) != 0;
        if (key == 32 && trig2_obj_scale) {
            // its size: drawn and collides that big
            float sc = atof(v);
            if (sc > 0 && sc != 1.f) {
                trig2_obj_scale[obj] = sc;
                objects.width[obj] *= sc;
                objects.height[obj] *= sc;
            }
        }
        if ((key == 128 || key == 129) && trig2_obj_scale) {
            // GD 2.0's object scale (x, y). High Life's blocks and pits use
            // 1.2, 2, 0.5...; without them the sprite and its children stayed
            // at 1x and the level looked broken. This port keeps one scale:
            // the levels use the same x and y here
            float sc = atof(v);
            if (sc > 0 && sc != 1.f && trig2_obj_scale[obj] == 1.f) {
                trig2_obj_scale[obj] = sc;
                objects.width[obj] *= sc;
                objects.height[obj] *= sc;
            }
        }
    }

    // any trigger can be spawn-only (color ones too): keep that
    if (!has_params(id) && !spawn_only) return;
    t = new_trig(obj);
    t->spawn_only = spawn_only;
    if (!has_params(id)) return;
    if (id == TRIG_ROTATE) has_rotations = true;

    for (int i = 0; i + 1 < count; i += 2) {
        int key = atoi(tokens[i]);
        const char *v = tokens[i + 1];
        switch (key) {
            case 51: t->target = (u16)atoi(v); col_note_used(t->target); break;
            case 28: t->dx = atof(v); break;
            case 29: t->dy = atof(v); break;
            case 30: t->easing = (u8)atoi(v); break;
            case 85: t->rate = atof(v); break;
            case 58: t->lock_x = atoi(v) != 0; break;
            case 59: t->lock_y = atoi(v) != 0; break;
            case 35: t->opacity = atof(v); break;
            case 45: t->fade_in = atof(v); break;
            case 46: t->hold = atof(v); break;
            case 47: t->fade_out = atof(v); break;
            case 48: t->pulse_mode = (u8)atoi(v); break;
            case 52: t->pulse_target = (u8)atoi(v); break;
            case 50: t->copied = atoi(v); break;
            case 56: t->activate = atoi(v) != 0; break;
            case 63: t->spawn_delay = atof(v); break;
            case 65: t->main_only = atoi(v) != 0; break;
            case 66: t->detail_only = atoi(v) != 0; break;
            case 68: t->degrees += atof(v); break;
            case 69: t->degrees += 360.f * atoi(v); break;
            case 70: t->lock_rot = atoi(v) != 0; break;
            case 71: t->center = (u16)atoi(v); break;
            case 75: t->shake = atof(v); break;
            case 84: t->shake_every = atof(v); break;
            case 76: t->anim = atoi(v); break;
            case 77: t->count = atoi(v); break;
            case 78: t->subtract = atoi(v) != 0; break;
            case 80: t->item = atoi(v); break;
            case 88: t->compare = atoi(v); break;
            case 49: {
                // "hue a saturation a value a s_add a v_add"
                float f[5] = { 0, 1, 1, 0, 0 };
                const char *p = v;
                for (int k = 0; k < 5 && *p; k++) {
                    f[k] = atof(p);
                    while (*p && *p != 'a') p++;
                    if (*p == 'a') p++;
                }
                t->h = f[0]; t->s = f[1]; t->v = f[2];
                t->s_add = f[3] != 0; t->v_add = f[4] != 0;
                break;
            }
        }
    }
}

void trig2_level_loaded(void) {
    if (!og_count) return;

    // the objects of each group
    memset(gm_start, 0, sizeof(gm_start));
    for (int o = 0; o < nobjs; o++)
        for (int k = 0; k < og_count[o]; k++)
            gm_start[og_data[og_start[o] + k] + 1]++;
    for (int g = 0; g < MAX_GROUP; g++)
        gm_start[g + 1] += gm_start[g];
    free(gm_data);
    gm_data = malloc(sizeof(int) * (gm_start[MAX_GROUP] + 1));
    int fill[MAX_GROUP];
    memcpy(fill, gm_start, sizeof(fill));
    for (int o = 0; o < nobjs; o++)
        for (int k = 0; k < og_count[o]; k++)
            gm_data[fill[og_data[og_start[o] + k]]++] = o;

    free(orig_x);
    free(orig_y);
    orig_x = malloc(sizeof(float) * nobjs);
    orig_y = malloc(sizeof(float) * nobjs);
    if (orig_x && orig_y) {
        memcpy(orig_x, objects.x, sizeof(float) * nobjs);
        memcpy(orig_y, objects.y, sizeof(float) * nobjs);
    }
    free(orig_rot); free(rot_dx); free(rot_dy); free(rot_ang);
    orig_rot = rot_dx = rot_dy = rot_ang = NULL;
    if (has_rotations) {
        orig_rot = malloc(sizeof(float) * nobjs);
        rot_dx = calloc(nobjs, sizeof(float));
        rot_dy = calloc(nobjs, sizeof(float));
        rot_ang = calloc(nobjs, sizeof(float));
        if (orig_rot) memcpy(orig_rot, objects.rotation, sizeof(float) * nobjs);
        if (!orig_rot || !rot_dx || !rot_dy || !rot_ang) has_rotations = false;
    }

    trig2_reset();
}

void trig2_free(void) {
    free(trigs); trigs = NULL; ntrigs = trigs_cap = 0;
    free(trig_of); trig_of = NULL;
    free(og_start); og_start = NULL;
    free(og_count); og_count = NULL;
    free(og_data); og_data = NULL; og_len = og_cap = 0;
    free(gm_data); gm_data = NULL;
    free(orig_x); orig_x = NULL;
    free(orig_y); orig_y = NULL;
    free(orig_rot); orig_rot = NULL;
    free(rot_dx); rot_dx = NULL;
    free(rot_dy); rot_dy = NULL;
    free(rot_ang); rot_ang = NULL;
    has_rotations = false;
    free(trig2_obj_scale); trig2_obj_scale = NULL;
    memset(gm_start, 0, sizeof(gm_start));
    nobjs = 0;
    st.max_group = 0;
}

/* ---- group state ---------------------------------------------------- */

static bool is_trigger_obj(int obj) {
    int id = objects.id[obj];
    // (a text has no sprite either, but it moves: graphics.c draws it)
    if (id == TEXT_OBJECT || id == COUNTER_DISPLAY) return false;  // (the counter is drawn as a text)
    // (2.1's gradient slopes: only a child sprite, objects_v21_rows.inc)
    if (id == 1758 || id == 1759) return false;
    // nor do 2.1's particle objects (their fire rides on rotated groups)
    if (id == PARTICLE_OBJ_A || id == PARTICLE_OBJ_B) return false;
    if (id <= 0 || id >= GAME_OBJECT_COUNT) return false;
    // nor are the sprite-less ones that collide (2.1's D, J, S and H blocks:
    // moved with their groups, Sunshine carries an H block along with the
    // player) or are drawn from children only (2.1's rings 1839..1842)
    const GameObject *g = &game_objects[id];
    return g->texture < 0 && !g->hitbox && g->child_count == 0;
}

// every grouped object where its groups' offsets put it, and off when one
// of its groups is
static void place_objects(void) {
    if (!og_count || !orig_x) return;
    for (int o = 0; o < nobjs; o++) {
        if (!og_count[o]) continue;
        float dx = 0, dy = 0;
        bool off = false;
        for (int k = 0; k < og_count[o]; k++) {
            Group *g = &st.groups[og_data[og_start[o] + k]];
            dx += g->dx;
            dy += g->dy;
            off |= g->off;
        }
        objects.toggled[o] = off;
        if (is_trigger_obj(o)) continue;
        float x = orig_x[o] + dx, y = orig_y[o] + dy;
        if (has_rotations) {
            x += rot_dx[o];
            y += rot_dy[o];
            objects.rotation[o] = orig_rot[o] + rot_ang[o];
        }
        if (x != objects.x[o] || y != objects.y[o]) {
            float ox = objects.x[o], oy = objects.y[o];
            objects.x[o] = x;
            objects.y[o] = y;
            move_object_section(o, ox, oy);
        }
    }
}

float trig2_original_y(int obj) {
    return orig_x && orig_y ? orig_y[obj] : objects.y[obj];
}

void trig2_reset(void) {
    int max_group = st.max_group;
    memset(&st, 0, sizeof(st));
    if (picked) memset(picked, 0, sizeof(bool) * nobjs);
    st.max_group = max_group;
    for (int g = 0; g < MAX_GROUP; g++) st.groups[g].alpha = 1.f;
    if (has_rotations) {
        memset(rot_dx, 0, sizeof(float) * nobjs);
        memset(rot_dy, 0, sizeof(float) * nobjs);
        memset(rot_ang, 0, sizeof(float) * nobjs);
    }
    st.player_x = state.player.x;
    st.player_y = state.player.y;
    npulsed = 0;
    group_pulses = 0;
    place_objects();
}

static void move_group(int g, float dx, float dy) {
    if ((!dx && !dy) || g <= 0 || g >= MAX_GROUP || !gm_data) return;
    st.groups[g].dx += dx;
    st.groups[g].dy += dy;
    for (int i = gm_start[g]; i < gm_start[g + 1]; i++) {
        int o = gm_data[i];
        if (is_trigger_obj(o)) continue;
        float ox = objects.x[o], oy = objects.y[o];
        objects.x[o] += dx;
        objects.y[o] += dy;
        move_object_section(o, ox, oy);
    }
}

// turns group g by deg degrees (clockwise, as GD's) around the center group's
// object; without one (or with the target group as center) each object only
// turns where it is
static void rotate_group(int g, int center, float deg, bool lock_rot) {
    if (!deg || g <= 0 || g >= MAX_GROUP || !gm_data || !has_rotations) return;
    bool has_center = false;
    float cx = 0, cy = 0;
    // GD: a center group that is the target group itself turns each object
    // around its own center (no shared pivot)
    if (center > 0 && center < MAX_GROUP && center != g) {
        for (int i = gm_start[center]; i < gm_start[center + 1]; i++) {
            int o = gm_data[i];
            if (is_trigger_obj(o)) continue;
            cx = objects.x[o];
            cy = objects.y[o];
            has_center = true;
            break;
        }
    }
    // clockwise with y up: (x, y) -> (x c + y s, -x s + y c)
    float r = deg * (float)M_PI / 180.f;
    float c = cosf(r), sn = sinf(r);
    for (int i = gm_start[g]; i < gm_start[g + 1]; i++) {
        int o = gm_data[i];
        if (is_trigger_obj(o)) continue;
        if (has_center) {
            float ox = objects.x[o], oy = objects.y[o];
            float rx = ox - cx, ry = oy - cy;
            float nx = cx + rx * c + ry * sn;
            float ny = cy - rx * sn + ry * c;
            rot_dx[o] += nx - ox;
            rot_dy[o] += ny - oy;
            objects.x[o] = nx;
            objects.y[o] = ny;
            move_object_section(o, ox, oy);
        }
        if (!lock_rot) {
            objects.rotation[o] += deg;
            rot_ang[o] += deg;
        }
    }
}

static void toggle_group(int g, bool on) {
    if (g <= 0 || g >= MAX_GROUP || !gm_data) return;
    st.groups[g].off = !on;
    for (int i = gm_start[g]; i < gm_start[g + 1]; i++) {
        int o = gm_data[i];
        bool off = false;
        for (int k = 0; k < og_count[o]; k++)
            off |= st.groups[og_data[og_start[o] + k]].off;
        objects.toggled[o] = off;
    }
}

/* ---- easing (cocos2d's, which GD uses) ------------------------------ */

static float bounce_out(float t) {
    if (t < 1 / 2.75f) return 7.5625f * t * t;
    if (t < 2 / 2.75f) { t -= 1.5f / 2.75f; return 7.5625f * t * t + 0.75f; }
    if (t < 2.5f / 2.75f) { t -= 2.25f / 2.75f; return 7.5625f * t * t + 0.9375f; }
    t -= 2.625f / 2.75f;
    return 7.5625f * t * t + 0.984375f;
}

static float ease(int type, float rate, float t) {
    const float pi = 3.14159265f;
    float p;
    switch (type) {
        case 1: // ease in out
            t *= 2;
            return t < 1 ? 0.5f * powf(t, rate) : 1.f - 0.5f * powf(2 - t, rate);
        case 2: return powf(t, rate);           // ease in
        case 3: return powf(t, 1.f / rate);     // ease out
        case 4: // elastic in out
            if (t == 0 || t == 1) return t;
            p = rate > 0 ? rate : 0.3f * 1.5f;
            t = t * 2 - 1;
            if (t < 0) return -0.5f * powf(2, 10 * t) * sinf((t - p / 4) * 2 * pi / p);
            return powf(2, -10 * t) * sinf((t - p / 4) * 2 * pi / p) * 0.5f + 1;
        case 5: // elastic in
            if (t == 0 || t == 1) return t;
            p = rate > 0 ? rate : 0.3f;
            t -= 1;
            return -powf(2, 10 * t) * sinf((t - p / 4) * 2 * pi / p);
        case 6: // elastic out
            if (t == 0 || t == 1) return t;
            p = rate > 0 ? rate : 0.3f;
            return powf(2, -10 * t) * sinf((t - p / 4) * 2 * pi / p) + 1;
        case 7: // bounce in out
            return t < 0.5f ? (1 - bounce_out(1 - t * 2)) * 0.5f : bounce_out(t * 2 - 1) * 0.5f + 0.5f;
        case 8: return 1 - bounce_out(1 - t);  // bounce in
        case 9: return bounce_out(t);          // bounce out
        case 10: // exponential in out
            if (t == 0 || t == 1) return t;
            t *= 2;
            return t < 1 ? 0.5f * powf(2, 10 * (t - 1)) : 0.5f * (-powf(2, -10 * (t - 1)) + 2);
        case 11: return t == 0 ? 0 : powf(2, 10 * (t - 1)) - 0.001f; // exponential in
        case 12: return t == 1 ? 1 : -powf(2, -10 * t) + 1;           // exponential out
        case 13: return -0.5f * (cosf(pi * t) - 1);                    // sine in out
        case 14: return -cosf(t * pi / 2) + 1;                         // sine in
        case 15: return sinf(t * pi / 2);                              // sine out
        case 16: { // back in out
            float o = 1.70158f * 1.525f;
            t *= 2;
            if (t < 1) return (t * t * ((o + 1) * t - o)) / 2;
            t -= 2;
            return (t * t * ((o + 1) * t + o)) / 2 + 1;
        }
        case 17: { float o = 1.70158f; return t * t * ((o + 1) * t - o); } // back in
        case 18: { float o = 1.70158f; t -= 1; return t * t * ((o + 1) * t + o) + 1; } // back out
    }
    return t;
}

/* ---- running triggers ----------------------------------------------- */

bool trig2_color_info(int obj, float *opacity, int *copied, float *h, float *s, float *v, bool *s_add, bool *v_add) {
    if (!trig_of || obj < 0 || obj >= nobjs || trig_of[obj] < 0) return false;
    const Trig *t = &trigs[trig_of[obj]];
    *opacity = t->opacity;
    *copied = t->copied;
    *h = t->h; *s = t->s; *v = t->v;
    *s_add = t->s_add; *v_add = t->v_add;
    return true;
}

// has_params covers the color triggers too, which run_trigger handles before
// it ever gets here: their trig is made at load either way
bool trig2_is_trigger(int obj) {
    if (!trig_of || obj < 0 || obj >= nobjs) return false;
    return trig_of[obj] >= 0 || has_params(objects.id[obj]);
}

const char *trig2_viewer_label(int obj, char value[32]) {
    value[0] = '\0';
    if (!trig_of || obj < 0 || obj >= nobjs || trig_of[obj] < 0) return NULL;

    const Trig *t = &trigs[trig_of[obj]];
    const char *name;
    switch (objects.id[obj]) {
        case TRIG_MOVE: name = "MOVE"; break;
        case TRIG_PULSE: name = "PULSE"; break;
        case TRIG_ALPHA: name = "ALPHA"; break;
        case TRIG_TOGGLE: name = "TOGGLE"; break;
        case TRIG_SPAWN: name = "SPAWN"; break;
        case TRIG_ROTATE: name = "ROTATE"; break;
        case TRIG_ANIMATE: name = "ANIMATE"; break;
        case TRIG_STOP: name = "STOP"; break;
        case TRIG_SHAKE:
            snprintf(value, 32, "%.2g", (double)t->shake);
            return "SHAKE";
        case TRIG_COUNT:
        case TRIG_INSTANT_COUNT:
            snprintf(value, 32, "%d", t->item);
            return objects.id[obj] == TRIG_COUNT ? "COUNT" : "I. COUNT";
        default: return NULL;
    }
    snprintf(value, 32, "%u", (unsigned)t->target);
    return name;
}

bool trig2_spawn_only(int obj) {
    return trig_of && trig_of[obj] >= 0 && trigs[trig_of[obj]].spawn_only;
}

/*
How long ago, within this frame, the player went past this trigger. GD runs
a trigger on the physics step (1/240 s) the player passes it, and its move
starts there; here triggers run once a frame, after the frame's steps, and a
move started then ran the whole frame at once: a wall chasing the player got
up to a frame (5 units) ahead of where GD has it, and in a chase with less
than a unit to spare (level 25210297, "Run") it caught the player. A move,
turn or fade starts this long into its time instead, as WiiDash's (which runs
them on each step). Spawned and touched triggers (not passed by x) start as
before: their lag comes out as the whole frame
*/
static float trig_lag(int obj) {
    float speed = player_speeds[state.speed];
    float since = speed > 0 ? (state.player.x - objects.x[obj]) / speed : delta;
    if (since < 0) since = 0;
    if (since > delta) since = delta;
    // trig2_update adds this frame's delta next: it then stands at "since"
    return since - delta;
}

bool trig2_run(int obj) {
    if (!trig_of || trig_of[obj] < 0) return false;
    Trig *t = &trigs[trig_of[obj]];
    int i;

    switch (objects.id[obj]) {
        case TRIG_MOVE:
            for (i = 0; i < MAX_MOVES && st.moves[i].active; i++);
            if (i == MAX_MOVES) return true;
            if (objects.trig_duration[obj] <= 0 && !t->lock_x && !t->lock_y) {
                move_group(t->target, t->dx, t->dy);
                return true;
            }
            st.moves[i] = (Move){ .active = true, .easing = t->easing, .lock_x = t->lock_x, .lock_y = t->lock_y,
                                  .group = t->target, .dx = t->dx, .dy = t->dy,
                                  .dur = objects.trig_duration[obj], .rate = t->rate,
                                  .t = trig_lag(obj), .fresh = true };
            return true;

        case TRIG_ALPHA:
            if (t->target > 0 && t->target < MAX_GROUP) {
                Group *g = &st.groups[t->target];
                g->a_from = g->alpha;
                g->a_to = t->opacity;
                g->a_t = trig_lag(obj);
                g->a_dur = objects.trig_duration[obj];
                g->a_active = g->a_dur > 0;
                if (!g->a_active) g->alpha = t->opacity;
            }
            return true;

        case TRIG_TOGGLE:
            toggle_group(t->target, t->activate);
            return true;

        case TRIG_COUNT:
            // watches the item: its group toggles when the count gets there
            for (i = 0; i < MAX_COUNTS && st.counts[i].live; i++);
            if (i < MAX_COUNTS && t->item >= 0 && t->item < ITEM_MAX) {
                st.counts[i].item = (u16)t->item;
                st.counts[i].count = t->count;
                st.counts[i].group = t->target;
                st.counts[i].activate = t->activate;
                st.counts[i].live = true;
                if (st.items[t->item] == t->count) {
                    st.counts[i].live = false;
                    toggle_group(t->target, t->activate);
                }
            }
            return true;

        case TRIG_INSTANT_COUNT:
            if (t->item >= 0 && t->item < ITEM_MAX) {
                int n = st.items[t->item];
                bool ok = t->compare == 1 ? n > t->count : t->compare == 2 ? n < t->count : n == t->count;
                if (ok) toggle_group(t->target, t->activate);
            }
            return true;

        case TRIG_STOP:
            for (int k = 0; k < MAX_MOVES; k++)
                if (st.moves[k].active && st.moves[k].group == t->target) st.moves[k].active = false;
            for (int k = 0; k < MAX_ROTS; k++)
                if (st.rots[k].active && st.rots[k].group == t->target) st.rots[k].active = false;
            return true;

        case TRIG_ANIMATE:
            // the group's monsters play this animation from now on
            if (t->target > 0 && t->target < MAX_GROUP) {
                st.groups[t->target].anim1 = (unsigned char)(t->anim + 1);
                st.groups[t->target].anim_t0 = st.clock;
            }
            return true;

        case TRIG_SHAKE:
            st.shake = t->shake;
            st.shake_left = objects.trig_duration[obj];
            st.shake_every = t->shake_every;
            st.shake_next = 0;
            return true;

        case TRIG_ROTATE:
            if (objects.trig_duration[obj] <= 0) {
                rotate_group(t->target, t->center, t->degrees, t->lock_rot);
                return true;
            }
            for (i = 0; i < MAX_ROTS && st.rots[i].active; i++);
            if (i == MAX_ROTS) return true;
            st.rots[i] = (Rot){ .active = true, .easing = t->easing, .lock_rot = t->lock_rot,
                                .group = t->target, .center = t->center, .degrees = t->degrees,
                                .dur = objects.trig_duration[obj], .rate = t->rate,
                                .t = trig_lag(obj) };
            return true;

        case TRIG_SPAWN:
            for (i = 0; i < MAX_SPAWNS && st.spawns[i].active; i++);
            // (its delay counted from when the player passed it: trig_lag)
            if (i < MAX_SPAWNS) st.spawns[i] = (Spawn){ true, t->target, t->spawn_delay - trig_lag(obj) };
            return true;

        case TRIG_PULSE:
            for (i = 0; i < MAX_PULSES && st.pulses[i].active; i++);
            if (i == MAX_PULSES) return true;
            st.pulses[i] = (Pulse){
                .active = true, .target_type = t->pulse_target, .hsv = t->pulse_mode == 1,
                .s_add = t->s_add, .v_add = t->v_add, .main_only = t->main_only, .detail_only = t->detail_only,
                .target = t->target, .copied = t->copied,
                .color = { objects.trig_colorR[obj], objects.trig_colorG[obj], objects.trig_colorB[obj] },
                .h = t->h, .s = t->s, .v = t->v,
                .fade_in = t->fade_in, .hold = t->hold, .fade_out = t->fade_out,
            };
            if (t->pulse_target == 1) group_pulses++;
            return true;
    }
    return false;
}

static void run_spawn(int g) {
    if (g <= 0 || g >= MAX_GROUP || !gm_data) return;
    for (int i = gm_start[g]; i < gm_start[g + 1]; i++) {
        int o = gm_data[i];
        if (trig_of[o] >= 0 && trigs[trig_of[o]].spawn_only && !objects.toggled[o])
            run_trigger(o);
    }
}

// a teleport moves the player without moving him through the level: the moves
// that follow the player must not take the jump (High Life's monster followed
// him down the map). They go on following him from where he lands, as GD's
// (stopping them here broke the levels that teleport the player at their start,
// next to their lock moves: 54986135's walls stayed behind)
// GD 2.1's hide / show player triggers (1612 / 1613): the players, their
// trails and their particles (color_channels.c runs them, graphics.c and
// player.c draw nothing while hidden)
void trig2_set_player_hidden(bool hidden) { st.player_hidden = hidden; }
bool trig2_player_hidden(void) { return st.player_hidden; }

void trig2_player_teleported(void) {
    st.player_x = state.player.x;
    st.player_y = state.player.y;
}

// after each physics step: the groups locked to the player (move triggers
// with 58/59) go with it at once. Once a frame (in trig2_update) they lagged
// the player by four steps and caught up in a jump: a block carrying the
// player along shook. trig2_update then moves them only by what is left
void trig2_follow_player(void) {
    float pdx = state.player.x - st.player_x;
    float pdy = state.player.y - st.player_y;
    if (!gm_data || (!pdx && !pdy)) return;
    bool any = false;
    for (int i = 0; i < MAX_MOVES; i++) {
        Move *m = &st.moves[i];
        if (!m->active || (!m->lock_x && !m->lock_y)) continue;
        move_group(m->group, m->lock_x ? pdx : 0, m->lock_y ? pdy : 0);
        if (m->lock_y && m->group > 0 && m->group < MAX_GROUP) {
            st.groups[m->group].follow_dy += pdy;
            st.groups[m->group].stepped_dy += pdy;
        }
        any = true;
    }
    if (!any) return;
    st.player_x = state.player.x;
    st.player_y = state.player.y;
}

// one move's place at its time m->t: the group goes there (lock_x/lock_y's
// following is trig2_follow_player's); returns how far it went up
static float place_move(Move *m) {
    float p = m->dur > 0 ? m->t / m->dur : 1;
    if (p > 1) p = 1;
    if (p < 0) p = 0;
    float e = ease(m->easing, m->rate, p);
    float tx = m->dx * e, ty = m->dy * e;
    float ddx = tx - m->done_x, ddy = ty - m->done_y;
    m->done_x = tx;
    m->done_y = ty;
    move_group(m->group, ddx, ddy);
    if (m->t >= m->dur) m->active = false;
    return ddy;
}

/*
main.c, before each physics step: the moves go on by the step (GD moves its
objects every step, before the player's). Once a frame, after the steps, a
spike sliding down was checked where it had been at the end of the last frame,
up to 1/60 s behind GD's: a spike that GD has just below the cube was at its
feet ("Youve been trolled", 39%)
*/
void trig2_step(float dt) {
    if (!gm_data) return;
    for (int g = 1; g <= st.max_group && g < MAX_GROUP; g++) {
        Group *gr = &st.groups[g];
        gr->step_v = gr->carry_v + (dt > 0 ? gr->follow_dy / dt : 0);
        gr->step_rise = gr->rest_dy + gr->follow_dy;
        gr->rest_dy = gr->follow_dy = 0;
    }
    for (int i = 0; i < MAX_MOVES; i++) {
        Move *m = &st.moves[i];
        if (!m->active || m->fresh) continue;
        m->t += dt;
        float ddy = place_move(m);
        if (m->group > 0 && m->group < MAX_GROUP) {
            Group *gr = &st.groups[m->group];
            if (dt > 0) gr->step_v += ddy / dt;
            gr->step_rise += ddy;
            gr->stepped_dy += ddy;
        }
    }
}

void trig2_update(float dt) {
    st.clock += dt;
    float pdx = state.player.x - st.player_x;
    float pdy = state.player.y - st.player_y;
    st.player_x = state.player.x;
    st.player_y = state.player.y;
    if (!gm_data) return;

    for (int i = 0; i < MAX_MOVES; i++) {
        Move *m = &st.moves[i];
        if (!m->active) continue;
        // what the player went that the per-step following didn't take
        if ((m->lock_x && pdx) || (m->lock_y && pdy))
            move_group(m->group, m->lock_x ? pdx : 0, m->lock_y ? pdy : 0);
    }

    // a shake: a new jolt every shake_every seconds while it lasts
    if (st.shake_left > 0) {
        st.shake_left -= dt;
        st.shake_next -= dt;
        if (st.shake_left <= 0) {
            st.shake_x = st.shake_y = 0;
        } else if (st.shake_next <= 0) {
            st.shake_x = st.shake * ((rand() % 2001) / 1000.f - 1.f);
            st.shake_y = st.shake * ((rand() % 2001) / 1000.f - 1.f);
            st.shake_next = st.shake_every;
        }
    }

    for (int i = 0; i < MAX_ROTS; i++) {
        Rot *r = &st.rots[i];
        if (!r->active) continue;
        r->t += dt;
        float p = r->dur > 0 ? r->t / r->dur : 1;
        if (p > 1) p = 1;
        float d = r->degrees * ease(r->easing, r->rate, p);
        rotate_group(r->group, r->center, d - r->done, r->lock_rot);
        r->done = d;
        if (p >= 1) r->active = false;
    }

    for (int g = 1; g <= st.max_group; g++) {
        Group *gr = &st.groups[g];
        if (!gr->a_active) continue;
        gr->a_t += dt;
        float p = gr->a_t / gr->a_dur;
        if (p >= 1) { p = 1; gr->a_active = false; }
        gr->alpha = gr->a_from + (gr->a_to - gr->a_from) * p;
    }

    for (int i = 0; i < MAX_SPAWNS; i++) {
        Spawn *s = &st.spawns[i];
        if (!s->active) continue;
        s->left -= dt;
        if (s->left <= 0) {
            s->active = false;
            run_spawn(s->group);
        }
    }

    for (int i = 0; i < MAX_PULSES; i++) {
        Pulse *p = &st.pulses[i];
        if (!p->active) continue;
        p->t += dt;
        if (p->t >= p->fade_in + p->hold + p->fade_out) {
            p->active = false;
            if (p->target_type == 1 && group_pulses > 0) group_pulses--;
        }
    }

    // the moves started after the steps (their triggers passed this frame, or
    // a spawn just now): to where they are by now, from when the player
    // went past the trigger (trig_lag)
    for (int i = 0; i < MAX_MOVES; i++) {
        Move *m = &st.moves[i];
        if (!m->active || !m->fresh) continue;
        m->fresh = false;
        m->t += dt;
        float ddy = place_move(m);
        if (!m->active && m->t <= dt + 1e-6f && m->group > 0 && m->group < MAX_GROUP) {
            // all of it this frame: as fast as GD's step makes it
            float span = m->dur > (1.f / 240.f) ? m->dur : (1.f / 240.f);
            st.groups[m->group].fast_dy += ddy;
            st.groups[m->group].fast_v += ddy / span;
        }
    }

    // each group's vertical speed this frame (collision.c: a block moving up
    // carries the player, and throws it if it slows faster than gravity)
    if (dt > 0) {
        for (int g = 1; g <= st.max_group && g < MAX_GROUP; g++) {
            Group *gr = &st.groups[g];
            gr->fdy = gr->dy - gr->prev_dy;
            gr->vy = (gr->fdy - gr->fast_dy) / dt + gr->fast_v;
            // what the steps didn't move (started after them, instant
            // moves, the lock's remainder): over the next frame's steps
            float rest = gr->fdy - gr->stepped_dy;
            gr->carry_v = (rest - gr->fast_dy) / dt + gr->fast_v;
            gr->rest_dy = rest;
            gr->stepped_dy = 0;
            gr->prev_dy = gr->dy;
            gr->fast_dy = gr->fast_v = 0;
        }
    }
}

// main.c: the camera's jolt from a shake trigger this frame (0 without one)
void trig2_shake_offset(float *dx, float *dy) {
    *dx = st.shake_left > 0 ? st.shake_x : 0;
    *dy = st.shake_left > 0 ? st.shake_y : 0;
}

/* ---- pulses --------------------------------------------------------- */

static float pulse_strength(const Pulse *p) {
    if (p->t < p->fade_in) return p->fade_in > 0 ? p->t / p->fade_in : 1;
    if (p->t < p->fade_in + p->hold) return 1;
    if (p->fade_out <= 0) return 0;
    float s = 1 - (p->t - p->fade_in - p->hold) / p->fade_out;
    return s < 0 ? 0 : s;
}

static Color apply_hsv(Color c, const Pulse *p) {
    return col_apply_hsv(c, p->h, p->s, p->v, p->s_add, p->v_add);
}

static Color lerp_color(Color a, Color b, float k) {
    Color c;
    c.r = (unsigned char)(a.r + (b.r - a.r) * k);
    c.g = (unsigned char)(a.g + (b.g - a.g) * k);
    c.b = (unsigned char)(a.b + (b.b - a.b) * k);
    return c;
}

// what a pulse turns a color into, at full strength
static Color pulse_target(const Pulse *p, Color own) {
    if (!p->hsv) return p->color;
    Color src = own;
    if (p->copied > 0) src = channels[get_col_channel_index(p->copied)].color;
    return apply_hsv(src, p);
}

void trig2_unpulse_channels(void) {
    for (int i = npulsed - 1; i >= 0; i--)
        channels[pulsed[i]].color = pulsed_base[i];
    npulsed = 0;
}

void trig2_pulse_channels(void) {
    col_apply_copies(); // copied channels first: pulses go on top
    for (int i = 0; i < MAX_PULSES; i++) {
        const Pulse *p = &st.pulses[i];
        if (!p->active || p->target_type != 0) continue;
        int idx = get_col_channel_index(p->target);
        if (npulsed < MAX_PULSES) {
            pulsed[npulsed] = idx;
            pulsed_base[npulsed] = channels[idx].color;
            npulsed++;
        }
        Color own = channels[idx].color;
        channels[idx].color = lerp_color(own, pulse_target(p, own), pulse_strength(p));
    }
}

void trig2_object_color(int obj, int col_type, Color *color, float *opacity) {
    if (!og_count || obj < 0 || obj >= nobjs || !og_count[obj]) return;

    for (int k = 0; k < og_count[obj]; k++) {
        int g = og_data[og_start[obj] + k];
        *opacity *= st.groups[g].alpha;

        // most frames have no group pulses at all; the 64 slots per group
        // and sprite were checked for nothing
        if (!group_pulses) continue;

        for (int i = 0; i < MAX_PULSES; i++) {
            const Pulse *p = &st.pulses[i];
            if (!p->active || p->target_type != 1 || p->target != g) continue;
            bool is_main = col_type == COLOR_TYPE_BASE;
            bool is_detail = col_type == COLOR_TYPE_DETAIL;
            if (p->main_only && !is_main) continue;
            if (p->detail_only && !is_detail) continue;
            if (!p->main_only && !p->detail_only && !is_main && !is_detail) continue;
            *color = lerp_color(*color, pulse_target(p, *color), pulse_strength(p));
        }
    }
}

/* graphics.c: every group the object is in is at alpha 0 (an alpha trigger
faded it out), so it draws nothing this frame: the scan of the objects skips
it instead of making its sprites for the sort and the draw to throw away */
bool trig2_object_hidden(int obj) {
    if (picked && obj >= 0 && obj < nobjs && picked[obj]) return true;
    if (!og_count || obj < 0 || obj >= nobjs || !og_count[obj]) return false;

    for (int k = 0; k < og_count[obj]; k++)
        if (st.groups[og_data[og_start[obj] + k]].alpha > 0.f) return false;

    return true;
}

/* graphics.c: the animation an animate trigger gave the object (through
any of its groups, the latest one), and how long it has played; -1: none */
int trig2_object_anim(int obj, float *since) {
    if (!og_count || obj < 0 || obj >= nobjs || !og_count[obj]) return -1;
    int best = -1;
    float t0 = 0;
    for (int k = 0; k < og_count[obj]; k++) {
        const Group *g = &st.groups[og_data[og_start[obj] + k]];
        if (g->anim1 && (best < 0 || g->anim_t0 >= t0)) {
            best = g->anim1 - 1;
            t0 = g->anim_t0;
        }
    }
    if (best >= 0 && since) *since = st.clock - t0;
    return best;
}

/* collision.c: how fast the object goes up this frame (its groups' moves) */
/* collision.c: the object's speed up on this physics step, GD's ground speed */
float trig2_object_vy(int obj) {
    if (!og_count || obj < 0 || obj >= nobjs || !og_count[obj]) return 0;
    float vy = 0;
    for (int k = 0; k < og_count[obj]; k++)
        vy += st.groups[og_data[og_start[obj] + k]].step_v;
    return vy;
}

/* collision.c: how far the object went up since the player's last step */
float trig2_object_rose(int obj) {
    if (!og_count || obj < 0 || obj >= nobjs || !og_count[obj]) return 0;
    float d = 0;
    for (int k = 0; k < og_count[obj]; k++)
        d += st.groups[og_data[og_start[obj] + k]].step_rise;
    return d;
}

/* collision.c: a pickup touched (GD 2.1's items): gone, its item counted,
the count triggers watching it checked, its own group toggled if it has one */
void trig2_pickup(int obj) {
    if (!trig_of || obj < 0 || obj >= nobjs || trig_of[obj] < 0) return;
    if (!picked) picked = calloc(nobjs, sizeof(bool));
    if (!picked || picked[obj]) return;
    picked[obj] = true;
    const Trig *t = &trigs[trig_of[obj]];
    if (t->item > 0 && t->item < ITEM_MAX) {
        st.items[t->item] += t->subtract ? -1 : 1;
        for (int i = 0; i < MAX_COUNTS; i++) {
            if (st.counts[i].live && st.counts[i].item == t->item && st.items[t->item] == st.counts[i].count) {
                st.counts[i].live = false;
                toggle_group(st.counts[i].group, st.counts[i].activate);
            }
        }
    }
    if (t->target > 0) toggle_group(t->target, t->activate);
}

// collision.c: the custom orb tapped: its group on or off (56)
void trig2_toggle_orb(int obj) {
    if (!trig_of || obj < 0 || obj >= nobjs || trig_of[obj] < 0) return;
    const Trig *t = &trigs[trig_of[obj]];
    if (t->target > 0) toggle_group(t->target, t->activate);
}

bool trig2_picked(int obj) {
    return picked && obj >= 0 && obj < nobjs && picked[obj];
}

// graphics.c: a counter object's number (its item's count)
int trig2_counter_value(int obj) {
    if (!trig_of || obj < 0 || obj >= nobjs || trig_of[obj] < 0) return 0;
    int item = trigs[trig_of[obj]].item;
    return item >= 0 && item < ITEM_MAX ? st.items[item] : 0;
}

/* ---- practice checkpoints ------------------------------------------- */

// only the groups the level uses (up to its highest), not all MAX_GROUP:
// there can be a hundred checkpoints
typedef struct {
    Move moves[MAX_MOVES];
    Spawn spawns[MAX_SPAWNS];
    Pulse pulses[MAX_PULSES];
    Rot rots[MAX_ROTS];
    float *rot;          // rot_dx, rot_dy, rot_ang (a level with rotations)
    bool player_hidden;
    int ngroups;
    Group groups[];
} Snapshot;

void *trig2_save(void) {
    int n = st.max_group + 1;
    Snapshot *s = malloc(sizeof(Snapshot) + sizeof(Group) * n);
    if (!s) return NULL;
    memcpy(s->moves, st.moves, sizeof(st.moves));
    memcpy(s->spawns, st.spawns, sizeof(st.spawns));
    memcpy(s->pulses, st.pulses, sizeof(st.pulses));
    memcpy(s->rots, st.rots, sizeof(st.rots));
    s->rot = NULL;
    if (has_rotations && (s->rot = malloc(sizeof(float) * 3 * nobjs))) {
        memcpy(s->rot, rot_dx, sizeof(float) * nobjs);
        memcpy(s->rot + nobjs, rot_dy, sizeof(float) * nobjs);
        memcpy(s->rot + 2 * nobjs, rot_ang, sizeof(float) * nobjs);
    }
    s->player_hidden = st.player_hidden;
    s->ngroups = n;
    memcpy(s->groups, st.groups, sizeof(Group) * n);
    return s;
}

void trig2_restore(const void *snapshot) {
    if (!snapshot) {
        trig2_reset();
        return;
    }
    const Snapshot *s = snapshot;
    trig2_reset();
    memcpy(st.moves, s->moves, sizeof(st.moves));
    memcpy(st.spawns, s->spawns, sizeof(st.spawns));
    memcpy(st.pulses, s->pulses, sizeof(st.pulses));
    memcpy(st.rots, s->rots, sizeof(st.rots));
    st.player_hidden = s->player_hidden;
    if (has_rotations && s->rot) {
        memcpy(rot_dx, s->rot, sizeof(float) * nobjs);
        memcpy(rot_dy, s->rot + nobjs, sizeof(float) * nobjs);
        memcpy(rot_ang, s->rot + 2 * nobjs, sizeof(float) * nobjs);
    }
    group_pulses = 0;
    for (int i = 0; i < MAX_PULSES; i++)
        if (st.pulses[i].active && st.pulses[i].target_type == 1) group_pulses++;
    memcpy(st.groups, s->groups, sizeof(Group) * (s->ngroups < MAX_GROUP ? s->ngroups : MAX_GROUP));
    // the clock starts over: the monsters' animations from now
    for (int g = 0; g < MAX_GROUP; g++) st.groups[g].anim_t0 = 0;
    st.player_x = state.player.x;
    st.player_y = state.player.y;
    npulsed = 0;
    place_objects();

    // the triggers ahead run again (the colors went back too)
    for (int o = 0; o < nobjs; o++) {
        if (is_trigger_obj(o) && objects.x[o] >= state.player.x)
            objects.activated[o] = 0;
    }
}

void trig2_free_snapshot(void *snapshot) {
    if (snapshot) free(((Snapshot *)snapshot)->rot);
    free(snapshot);
}
