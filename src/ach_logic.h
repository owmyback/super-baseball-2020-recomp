/* ach_logic.h — the achievements and their rules.
 *
 * Pure C, no game memory: achievements.c turns what the game does (its code
 * hooks and RAM, see there) into the events below; the rules here decide the
 * unlocks. tests/ach_test.c feeds them event by event.
 *
 * Only games against the computer count: one team the player's, the other
 * the CPU's (not the attract demo, not two players). "Side" is 0 for the
 * visitors (they bat in the top half) and 1 for the home team. */
#pragma once
#include <stdint.h>

/* Ids are the launcher list's ids: never renumber. */
enum {
    ACH_TAKE_A_WALK = 1, ACH_CALL_AN_AMBULANCE, ACH_IMMACULATE_INNING, ACH_PERFECT_INNING,
    ACH_NO_HIT, ACH_PERFECT_GAME, ACH_TOUCH_EM_ALL, ACH_I_AM_SPEED, ACH_GRAND_SALAMI,
    ACH_SHUTOUT, ACH_SMALL_BALL, ACH_TURNING_TWO, ACH_TURNING_THREE, ACH_PENNANT,
    ACH_WORLD_SERIES, ACH_INVINCIBLES, ACH_WELL_TRAVELLED, ACH_PENNY_PINCHER,
    ACH_WHATEVER_IT_TAKES, ACH_ROBBED,
    ACH_STOLEN_BASE, ACH_CYCLE, ACH_COMEBACK, ACH_EXTRA_INNINGS, ACH_HEAVY_METAL,
    ACH_END
};
#define ACH_TEAMS 12            /* six in each league */

typedef struct {
    int id;
    const char *event;          /* the event the port fires: the list's "event" */
    const char *title, *description;
    int points;                 /* 5, 10, 25 or 50 */
    const char *type;           /* "progression", "win" or NULL */
    int bonus;                  /* counts for points, not for Beaten or Mastered */
    int implies[3];             /* unlocked with it, first, when not yet */
} ach_def_t;

extern const ach_def_t ach_defs[ACH_END];      /* by id; [0] unused */

typedef enum {
    AE_GAME_BEGIN,    /* side: the player's (-1: not a game against the computer); a: the player's team (0-11);
                         b: watched from its first pitch; c: the World Series (one game, after the pennant) */
    AE_RESUMED,       /* a saved game was restored: what follows is not a whole game */
    AE_PITCH,         /* side: fielding; a: half inning (0 = top of the 1st); b: outs */
    AE_BATTER,        /* side: batting: a new plate appearance */
    AE_RESULT,        /* side: batting; a: the at-bat's result as the game records it (1 strikeout, 2 out,
                         3 single, 4 double, 5 triple, 6 home run, 7 hit by pitch, 8 walk; the last one
                         written before the next batter counts); b: 1 = bunt; c: the batter (0-31, one
                         number per player this game) */
    AE_WALK,          /* side: batting */
    AE_HBP,           /* side: batting */
    AE_STRIKEOUT,     /* side: batting */
    AE_ZONE_HR,       /* side: batting; a: runs it scored (4: grand slam) */
    AE_INSIDE_HR,     /* side: batting */
    AE_STEAL,         /* side: batting */
    AE_PLAY_END,      /* a: outs */
    AE_SIDE_RETIRED,  /* side: fielding (the third out's strikeout may come just after) */
    AE_JUMP_CATCH,    /* side: fielding; a: 1 = the ball was going out through the Home Run Zone */
    AE_PURCHASE,      /* a: kind (0 hitting, 1 fielding, 2 pitching armor, 3 robot); b: 1 = the player bought it
                         (in a game against the computer; counts between games too) */
    AE_SCORE,         /* a: visitors' runs, b: home runs */
    AE_GAME_END,      /* a: visitors' runs, b: home runs; d: league games the player lost this season */
    AE_PENNANT,       /* the player's team won its league */
} ach_event_type_t;

typedef struct { int type, side, a, b, c, d; } ach_event_t;

typedef struct {
    /* kept between sessions (achievements.c saves them) */
    uint8_t  unlocked[ACH_END];
    uint16_t teams_won;               /* Well Travelled: bit n = a win with team n */

    /* this game */
    int in_game, human, team, from_start, world_series;
    int half, half_seen, half_pitches, half_strikeouts, half_over;
    int play_open, play_outs;
    int pa_open, pa_side, pa_batter, pa_code, pa_bunt;
    int opp_hits, opp_on_base, opp_halves, purchases, deficit;
    uint8_t cycle[32];                /* the batters: bit n = result n+3 this game */

    /* Each time an achievement is earned, unlocked before or not (first: it wasn't), and
     * before it each one it implies: the launcher may not have heard of the earlier time. */
    void (*on_earn)(int id, int first, void *user);
    void *user;
} ach_t;

void ach_init(ach_t *a, void (*on_earn)(int id, int first, void *user), void *user);
void ach_feed(ach_t *a, const ach_event_t *e);
void ach_earn(ach_t *a, int id);     /* with what it implies */
int  ach_count(const ach_t *a);      /* unlocked */
