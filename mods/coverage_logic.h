/* The rules of infield coverage, without the game: a batted ball in, a job for each of the
 * nine fielders out. Tested by tests/coverage_test.c. mods/infield-coverage.md has the why.
 *
 * Coordinates are the game's: x to the right, y down the screen, home plate (0x700, 0xF00),
 * first (0x900, 0xD00), second (0x700, 0xB00), third (0x500, 0xD00); 0x100 a unit, the
 * bases 0x2D4 apart. */
#pragma once
#include <stdint.h>

enum { COV_P, COV_C, COV_1B, COV_2B, COV_3B, COV_SS, COV_LF, COV_CF, COV_RF, COV_FIELDERS };

/* The game's own job numbers (its table at $3336) */
enum {
    COV_KEEP = 0,           /* goes on as he was: waiting at his place */
    COV_CHASE = 1,          /* runs to where the ball comes down, then at the ball */
    COV_FIRST = 2, COV_SECOND = 3, COV_THIRD = 4, COV_HOME = 5,   /* runs to the base and takes throws there */
    COV_STAND = 0x11,
    COV_CHASE_LATE = 0x14,  /* the catcher: a short wait, then chases */
};

enum { COV_ON_FIRST = 1, COV_ON_SECOND = 2, COV_ON_THIRD = 4 };

typedef struct { int x, y; } cov_pt;

typedef struct {
    cov_pt land;                    /* where the ball first comes down */
    int vx, vy, vz;                 /* its speed at the hit, 1/256 unit a frame; vz > 0 is up */
    cov_pt at[COV_FIELDERS];        /* where the fielders stand */
    int runners;                    /* COV_ON_* */
    int outs;
    int bunt;
} cov_play_t;

/* Fills jobs[] and returns 1; returns 0 for a ball that comes down behind the plate, where
 * the game's own plays are left as they are. */
int coverage_assign(const cov_play_t *p, uint8_t jobs[COV_FIELDERS]);

/* ---- during the play, once the batted ball is down and before anyone has it ---- */

long coverage_dist(cov_pt a, cov_pt b);

/* The pitcher, going for the ball, gives it up: it is out of the infield, or well past him. */
int coverage_pitcher_back(cov_pt ball, cov_pt pitcher);

/* A fielder on (or running to) his base leaves it for the ball: it is close, slow enough to get
 * to (speed in 1/256 unit a frame), and nobody going for it is nearer (nearest_chaser: that
 * fielder's distance to the ball, or -1 if nobody is going; one about as near counts as nearer). */
int coverage_leave_base(cov_pt ball, long speed, cov_pt fielder, long nearest_chaser);
