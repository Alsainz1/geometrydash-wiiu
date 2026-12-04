#pragma once

#include <stddef.h>

typedef struct {
 int texture;
 float x,y;
 float scale_x, scale_y;
 int flip_x, flip_y;
 int z;
 float rot;
 int color_type;
 float opacity;
} IconPart;

typedef struct {;
 int part_count;
 const IconPart* parts;
} Icon;

typedef enum {
 GAMEMODE_PLAYER,
 GAMEMODE_SHIP,
 GAMEMODE_PLAYER_BALL,
 GAMEMODE_BIRD,
 GAMEMODE_DART,
 GAMEMODE_COUNT
} IconGamemode;

#define TRAIL 5
// the icon kit's robot page (after the trails': the robot isn't a gamemode of
// its own, it's the cube's in robot portals)
#define ROBOT 6
// (GD has 68: the first ones only, to keep their sheet small; with
// psp/tools/mkrobots.py's ROBOTS)
#define ROBOT_COUNT 25
#define ICON_COUNT_ROBOT (ROBOT_COUNT + 1)
// the spider page (GD 2.1's 17 spiders, tools/export_spiders.py)
#define SPIDER 7
#define SPIDER_COUNT 17
#define ICON_COUNT_SPIDER (SPIDER_COUNT + 1)
#define ICON_KIT_PAGES 8

#define ICON_COUNT_PLAYER 145
#define ICON_COUNT_SHIP 51
#define ICON_COUNT_PLAYER_BALL 43
#define ICON_COUNT_BIRD 35
#define ICON_COUNT_DART 35
#define TRAIL_COUNT 7

extern const Icon* icons[GAMEMODE_COUNT];
