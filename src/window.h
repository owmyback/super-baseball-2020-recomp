/* The game's window (SDL3): the picture at any size, sound, input, pacing,
 * full screen, screenshots, and the menu on top (menu.c). */
#pragma once
#include <neogeorecomp/neogeo.h>

enum { ASPECT_TV, ASPECT_SQUARE, ASPECT_STRETCH, ASPECT_COUNT };
enum { FILTER_SHARP, FILTER_SMOOTH, FILTER_PIXELS, FILTER_CRT, FILTER_EDGES, FILTER_COUNT };
enum { RES_AUTO, RES_ORIGINAL, RES_2X, RES_3X, RES_4X, RES_COUNT };
enum { SHRINK_SMOOTH, SHRINK_ORIGINAL, SHRINK_COUNT };
enum { MOTION_SMOOTH, MOTION_OFF, MOTION_COUNT };
enum { PACE_ORIGINAL, PACE_DISPLAY, PACE_COUNT };
enum { SYNC_VSYNC, SYNC_VRR, SYNC_OFF, SYNC_COUNT };

typedef struct {
    int fullscreen, aspect, filter, integer, pacing, sync;
    int resolution, shrink, motion;
    int music, effects;                 /* percent */
} video_config_t;

const ng_window_t *window_get(void);
video_config_t    *window_config(void);
void               window_apply(void);  /* after changing window_config(): takes effect, saved */
void               window_quit(void);   /* from the menu */
void               window_toast(const char *msg);
int                window_motion_active(void);   /* in-between frames being drawn */
double             window_refresh_hz(void);
