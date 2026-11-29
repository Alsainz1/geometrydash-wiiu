/* GD 2.1's objects past 2.0's last (1329) that this port has: the black orb,
   the spider portal, the red pad and orb, 2.1's glowless slopes, the dash
   orbs, the fireballs and blade, a few decorations (rows made by
   tools/mkobjects_v21.py; the ids between them are empty). Their sprites are
   in sprites_v21 (tools/export_v21_frames.py lists them in texture order),
   from texture V21_TEXTURE_START; spider_anim.inc's spider_part_tex points at
   5..13 */
#pragma once
#define GAME_OBJECT_COUNT_V21 1860
#define V21_TEXTURE_START 3000
