/* In-between frames: the previous game frame's picture with each sprite
 * chain moved part of the way to where it is in the newest frame (see
 * motion.c). */
#pragma once
#include <neogeorecomp/neogeo.h>
#include "render.h"

typedef struct {
    long chains;                                  /* on screen in the previous frame, each frame */
    long moved, still;                            /* matched */
    long snapped_jump, snapped_changed, snapped_gone;   /* not: its slot moved too far, holds another shape, is free */
} motion_stats_t;

void motion_reset(void);                          /* forget both frames (after a pause or a jump) */
void motion_push(const ng_video_frame_t *f);      /* a new game frame: the newest becomes the previous */
int  motion_ready(void);                          /* two frames held */
int  motion_moving(void);                         /* and something moves between them */
/* The previous frame's state, and each sprite's place at `alpha` (0: the
 * previous frame, 1: the newest) for render_frame_geom(). */
const ng_video_frame_t *motion_frame(float alpha, render_geom_t *geom);
void motion_stats(motion_stats_t *out);           /* counts since motion_reset */
