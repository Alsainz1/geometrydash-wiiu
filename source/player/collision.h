#pragma once

#include "player.h"

enum JumpType {
    JUMP_YELLOW_PAD,
    JUMP_YELLOW_ORB,
    JUMP_BLUE_PAD,
    JUMP_BLUE_ORB,
    JUMP_PINK_PAD,
    JUMP_PINK_ORB,
    JUMP_TYPES_COUNT
};

extern int number_of_collisions;
extern int number_of_collisions_checks;

#define GET_ACTIVATED(obj) \
    ((objects.activated[(obj)] >> state.current_player) & 1)

#define SET_ACTIVATED(obj, val) \
    (objects.activated[(obj)] = \
        (objects.activated[(obj)] & ~(1 << state.current_player)) | \
        (((val) & 1) << state.current_player))

#define GET_COLLIDED(obj) \
    ((objects.collided[(obj)] >> state.current_player) & 1)

#define SET_COLLIDED(obj, val) \
    (objects.collided[(obj)] = \
        (objects.collided[(obj)] & ~(1 << state.current_player)) | \
        (((val) & 1) << state.current_player))

#define GET_HITBOX_COUNTER(obj) \
    ((objects.hitbox_counter[(obj)] >> (state.current_player * 8)) & 0xff)

#define SET_HITBOX_COUNTER(obj, val) \
    (objects.hitbox_counter[(obj)] = \
        (objects.hitbox_counter[(obj)] & ~(0xff << (state.current_player * 8))) | \
        (((val) & 0xff) << (state.current_player * 8)))
        
#define YELLOW_PAD 35
#define PINK_PAD 140
#define BLUE_PAD 67

#define YELLOW_ORB 36
#define PINK_ORB 141
#define BLUE_ORB 84
#define GREEN_ORB 1022 // GD 2.0: flips gravity and jumps

#define CUBE_PORTAL 12
#define SHIP_PORTAL 13
#define BALL_PORTAL 47
#define UFO_PORTAL 111
#define WAVE_PORTAL 660
#define ROBOT_PORTAL 745
#define BLACK_ORB 1330     // GD 2.1: throws the player down
#define SPIDER_PORTAL 1331 // GD 2.1
#define RED_PAD 1332       // GD 2.1: the strongest pad...
#define RED_ORB 1333       // ... and orb
#define DASH_ORB 1704      // a dash along the orb's angle while held...
#define PINK_DASH_ORB 1751 // ... and with gravity flipped first
#define D_BLOCK 1755       // GD 2.1's D block: the wave slides on blocks instead of dying
#define J_BLOCK 1813       // J block: holding jump doesn't jump again
#define CUSTOM_ORB 1594    // GD 2.1's custom orb: tapped, toggles its group
#define S_BLOCK 1829       // S block: ends a dash orb's dash
#define H_BLOCK 1859       // H block: cube/robot/spider don't die hitting their head
#define PARTICLE_OBJ_A 1586 // 2.1's particle objects (fire from them)
#define PARTICLE_OBJ_B 1700
#define BLUE_TP_PORTAL 747   // GD 2.0 teleport: in...
#define ORANGE_TP_PORTAL 749 // ... and out (made at load, 54 above the in one)
// player.c, after a step's collisions: the teleport touched in them, if any
void apply_pending_teleport(Player *player);

#define BLUE_GRAVITY_PORTAL 10
#define YELLOW_GRAVITY_PORTAL 11

#define ORANGE_MIRROR_PORTAL 45
#define BLUE_MIRROR_PORTAL 46

#define BIG_PORTAL 99
#define MINI_PORTAL 101

#define SECRET_COIN 142
#define KEY_OBJ 1275

#define SLOW_SPEED_PORTAL 200
#define NORMAL_SPEED_PORTAL 201
#define FAST_SPEED_PORTAL 202
#define FASTER_SPEED_PORTAL 203
#define FASTEST_SPEED_PORTAL 1334

#define DUAL_PORTAL 286
#define DIVORCE_PORTAL 287

#define BREAKABLE_BLOCK 143

#define ENABLE_TRAIL 32
#define DISABLE_TRAIL 33

#define MAX_COLLIDED_OBJECTS 512

extern int potential_slopes_buffer[2][MAX_COLLIDED_OBJECTS];
extern int potential_slopes[2];

void setup_dual();
void set_dual_bounds();
void do_ball_reflection();

void collide_with_objects(Player *player);
bool intersect(float x1, float y1, float w1, float h1, float angle1,
               float x2, float y2, float w2, float h2, float angle2);

bool intersect_rect_circle(float rx, float ry, float rw, float rh, float rangle,
                          float cx, float cy, float cradius);

bool circle_rect_collision(float cx, float cy, float radius,
                           float x1, float y1, float x2, float y2);

// GD 2.1's red pad and orb (stronger than the yellow ones) and black orb
// (down instead of up): estimates of GD's pushes, as multiples of the
// yellow pad's and orb's
#define RED_PAD_MULT 1.25f
#define RED_ORB_MULT 1.375f
#define RED_ORB_MULT_SPIDER 1.25f
#define BLACK_ORB_MULT -1.34f
// the spider's jump: to the nearest surface over it (collision.c)
#define SPIDER_STREAK_TIME (8.f / 30.f)  // GD's spiderDash: 8 frames at 30 a second
void spider_teleport(Player *player);

// a dash's steepest angle up or down, in degrees (as GD's)
#define DASH_MAX_ANGLE 70.f

// the jump table's column for a player: the spider's pads and orbs are the
// ball's, as in GD (it is a cube here, a GAMEMODE_PLAYER with spider set)
static inline int jump_mode(const Player *player) {
    return player->spider ? GAMEMODE_PLAYER_BALL : player->gamemode;
}
