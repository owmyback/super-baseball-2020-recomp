/* ach_logic.c — the achievements and their rules (see ach_logic.h). */
#include "ach_logic.h"
#include <string.h>

#define D(id, ev, title, desc, pts, type, bonus, ...) [id] = { id, ev, title, desc, pts, type, bonus, { __VA_ARGS__ } }
const ach_def_t ach_defs[ACH_END] = {
    D(ACH_TAKE_A_WALK, "take_a_walk", "Take a Walk", "Reach base on four balls.", 5, NULL, 0, 0),
    D(ACH_CALL_AN_AMBULANCE, "call_an_ambulance", "Call an Ambulance", "Reach base after being hit by a pitch.", 5, NULL, 0, 0),
    D(ACH_IMMACULATE_INNING, "immaculate_inning", "Immaculate Inning", "Strike out the side on nine pitches.", 50, NULL, 0, 0),
    D(ACH_PERFECT_INNING, "perfect_inning", "Perfect Inning", "Retire the side on three pitches.", 25, NULL, 0, 0),
    D(ACH_NO_HIT, "no_hitter", "No-Hit", "Pitch a whole game without allowing a hit.", 25, NULL, 0, 0),
    D(ACH_PERFECT_GAME, "perfect_game", "Baseball Immortality",
      "Pitch a perfect game: win without letting a batter reach base.", 50, NULL, 0, ACH_NO_HIT, ACH_SHUTOUT),
    D(ACH_TOUCH_EM_ALL, "touch_em_all", "Touch 'Em All", "Hit a home run through the Home Run Zone.", 10, NULL, 0, 0),
    D(ACH_I_AM_SPEED, "inside_the_park_hr", "I Am Speed", "Hit an inside-the-park home run.", 25, NULL, 0, 0),
    D(ACH_GRAND_SALAMI, "grand_salami", "Grand Salami", "Hit a grand slam through the Home Run Zone.", 25, NULL, 0,
      ACH_TOUCH_EM_ALL),
    D(ACH_SHUTOUT, "shutout", "Shutout", "Win a game without allowing a run.", 10, NULL, 0, 0),
    D(ACH_SMALL_BALL, "bunt_hit", "Small Ball", "Get a base hit with a bunt.", 10, NULL, 0, 0),
    D(ACH_TURNING_TWO, "double_play", "Turning Two", "Turn a double play.", 10, NULL, 0, 0),
    D(ACH_TURNING_THREE, "triple_play", "Turning Three", "Turn a triple play.", 25, NULL, 0, ACH_TURNING_TWO),
    D(ACH_PENNANT, "pennant", "Pennant Raisers", "Win the pennant.", 25, "progression", 0, 0),
    D(ACH_WORLD_SERIES, "world_series", "Ball Game Over! World Series Over!", "Win the World Series.", 50, "win", 0,
      ACH_PENNANT),
    D(ACH_INVINCIBLES, "unbeaten_season", "Invincibles", "Win the World Series without losing a game all season.", 50,
      NULL, 0, ACH_WORLD_SERIES),
    D(ACH_WELL_TRAVELLED, "every_team", "Well Travelled", "Win a game with every team.", 25, NULL, 0, 0),
    D(ACH_PENNY_PINCHER, "no_upgrades_win", "Penny Pincher", "Win a game without buying any upgrades.", 10, NULL, 0, 0),
    D(ACH_WHATEVER_IT_TAKES, "buy_upgrade", "Whatever It Takes", "Buy an upgrade.", 5, NULL, 0, 0),
    D(ACH_ROBBED, "robbed_home_run", "Robbed", "Take a home run away with a jumping catch at the Home Run Zone.", 25,
      NULL, 0, 0),
    D(ACH_STOLEN_BASE, "stolen_base", "Larceny", "Steal a base.", 5, NULL, 1, 0),
    D(ACH_CYCLE, "cycle", "Hit for the Cycle", "A single, a double, a triple and a home run by one batter in one game.",
      50, NULL, 1, 0),
    D(ACH_COMEBACK, "comeback", "Comeback Kids", "Win a game after trailing by 5 runs or more.", 25, NULL, 1, 0),
    D(ACH_EXTRA_INNINGS, "extra_innings_win", "Free Baseball", "Win a game in extra innings.", 10, NULL, 1, 0),
    D(ACH_HEAVY_METAL, "robot", "Heavy Metal", "Turn one of your players into a robot.", 10, NULL, 1, 0),
};
#undef D

void ach_init(ach_t *a, void (*on_earn)(int, int, void *), void *user) {
    memset(a, 0, sizeof(*a));
    a->human = -1;
    a->on_earn = on_earn;
    a->user = user;
}

void ach_earn(ach_t *a, int id) {
    if (id <= 0 || id >= ACH_END) return;
    for (int i = 0; i < 3 && ach_defs[id].implies[i]; i++) ach_earn(a, ach_defs[id].implies[i]);
    int first = !a->unlocked[id];
    a->unlocked[id] = 1;
    if (a->on_earn) a->on_earn(id, first, a->user);
}

int ach_count(const ach_t *a) {
    int n = 0;
    for (int i = 1; i < ACH_END; i++) n += a->unlocked[i] != 0;
    return n;
}

/* The play that began with the last pitch is over: outs it made. */
static void close_play(ach_t *a, int outs) {
    if (!a->play_open) return;
    a->play_open = 0;
    int made = outs - a->play_outs;
    if ((1 - (a->half & 1)) != a->human) return;          /* the player wasn't fielding */
    if (made >= 2) ach_earn(a, ACH_TURNING_TWO);
    if (made >= 3) ach_earn(a, ACH_TURNING_THREE);
}

/* A half inning ended: judged once its last strikeout is in (the game counts that one after
 * the side is retired), at the next batter, pitch or the end of the game. */
static void finish_half(ach_t *a) {
    if (!a->half_over) return;
    a->half_over = 0;
    if (a->half_seen && a->human == 1 - (a->half & 1)) {
        if (a->half_pitches <= 3) ach_earn(a, ACH_PERFECT_INNING);
        if (a->half_pitches == 9 && a->half_strikeouts == 3) ach_earn(a, ACH_IMMACULATE_INNING);
    }
    a->half_seen = 0;
}

/* The batter's turn is over: what it ended as is the last result the game wrote. */
static void close_at_bat(ach_t *a) {
    if (!a->pa_open) return;
    a->pa_open = 0;
    int code = a->pa_code, hit = code >= 3 && code <= 6;
    if (a->pa_side == a->human) {
        if (hit && a->pa_bunt) ach_earn(a, ACH_SMALL_BALL);
        if (hit && a->pa_batter >= 0 && a->pa_batter < 32) {
            a->cycle[a->pa_batter] |= (uint8_t)(1 << (code - 3));
            if (a->cycle[a->pa_batter] == 0xF) ach_earn(a, ACH_CYCLE);
        }
    } else {
        if (hit) a->opp_hits++;
        if (code >= 3 && code <= 8) a->opp_on_base++;
    }
}

static void game_over(ach_t *a, const ach_event_t *e) {
    finish_half(a);
    close_at_bat(a);
    a->in_game = 0;
    int mine = a->human ? e->b : e->a, theirs = a->human ? e->a : e->b;
    if (theirs - mine > a->deficit) a->deficit = theirs - mine;
    /* nine innings pitched (eight when the home side, ahead, skips the last half) */
    int whole = a->from_start && a->opp_halves >= (mine > theirs ? 9 : 8);
    if (whole && a->opp_hits == 0) ach_earn(a, ACH_NO_HIT);
    if (mine <= theirs) return;
    if (theirs == 0) ach_earn(a, ACH_SHUTOUT);
    if (whole && a->opp_hits == 0 && a->opp_on_base == 0 && theirs == 0) ach_earn(a, ACH_PERFECT_GAME);
    if (a->from_start && a->purchases == 0) ach_earn(a, ACH_PENNY_PINCHER);
    if (a->deficit >= 5) ach_earn(a, ACH_COMEBACK);
    if (a->half >= 18) ach_earn(a, ACH_EXTRA_INNINGS);   /* the last pitch came in the 10th or later */
    if (a->team >= 0 && a->team < ACH_TEAMS) {
        a->teams_won |= (uint16_t)(1 << a->team);
        if (a->teams_won == (1 << ACH_TEAMS) - 1) ach_earn(a, ACH_WELL_TRAVELLED);
    }
    if (a->world_series) {
        ach_earn(a, ACH_WORLD_SERIES);
        if (e->d == 0) ach_earn(a, ACH_INVINCIBLES);
    }
}

void ach_feed(ach_t *a, const ach_event_t *e) {
    switch (e->type) {
    case AE_GAME_BEGIN: {
        ach_t keep = *a;
        memset(a, 0, sizeof(*a));
        memcpy(a->unlocked, keep.unlocked, sizeof(a->unlocked));
        a->teams_won = keep.teams_won; a->on_earn = keep.on_earn; a->user = keep.user;
        a->in_game = 1;
        a->human = e->side;
        a->team = e->a;
        a->from_start = e->b;
        a->world_series = e->c;
        a->half = -1;
        return;
    }
    case AE_RESUMED:
        a->in_game = 0;
        return;
    case AE_PENNANT:                       /* after the game, in the season's last screens */
        if (a->human >= 0) ach_earn(a, ACH_PENNANT);
        return;
    case AE_PURCHASE:                      /* the shop opens between games too */
        if (!e->b) return;
        if (a->in_game) a->purchases++;
        ach_earn(a, ACH_WHATEVER_IT_TAKES);
        if (e->a == 3) ach_earn(a, ACH_HEAVY_METAL);
        return;
    default:
        break;
    }
    if (!a->in_game || a->human < 0) return;
    int mine = e->side == a->human;
    switch (e->type) {
    case AE_PITCH:
        finish_half(a);
        close_play(a, e->b);
        if (e->a != a->half) {
            a->half = e->a;
            a->half_seen = e->b == 0;
            a->half_pitches = a->half_strikeouts = 0;
        }
        a->half_pitches++;
        a->play_open = 1;
        a->play_outs = e->b;
        break;
    case AE_PLAY_END:
        close_play(a, e->a);
        break;
    case AE_SIDE_RETIRED:
        close_play(a, 3);
        a->half_over = 1;
        if (mine) a->opp_halves++;
        break;
    case AE_BATTER:
        finish_half(a);
        close_at_bat(a);
        a->pa_open = 1;
        a->pa_side = e->side;
        a->pa_batter = -1;
        a->pa_code = a->pa_bunt = 0;
        break;
    case AE_RESULT:
        if (a->pa_open && e->side == a->pa_side) { a->pa_code = e->a; a->pa_bunt = e->b; a->pa_batter = e->c; }
        break;
    case AE_WALK:
        if (mine) ach_earn(a, ACH_TAKE_A_WALK); else a->opp_on_base++;
        break;
    case AE_HBP:
        if (mine) ach_earn(a, ACH_CALL_AN_AMBULANCE); else a->opp_on_base++;
        break;
    case AE_STRIKEOUT:
        if (!mine) a->half_strikeouts++;
        break;
    case AE_ZONE_HR:
        if (!mine) { a->opp_hits++; a->opp_on_base++; break; }
        ach_earn(a, ACH_TOUCH_EM_ALL);
        if (e->a >= 4) ach_earn(a, ACH_GRAND_SALAMI);
        break;
    case AE_INSIDE_HR:
        if (mine) ach_earn(a, ACH_I_AM_SPEED);
        break;
    case AE_STEAL:
        if (mine) ach_earn(a, ACH_STOLEN_BASE);
        break;
    case AE_JUMP_CATCH:
        if (mine && e->a) ach_earn(a, ACH_ROBBED);
        break;
    case AE_SCORE: {
        int d = a->human ? e->a - e->b : e->b - e->a;
        if (d > a->deficit) a->deficit = d;
        break;
    }
    case AE_GAME_END:
        game_over(a, e);
        break;
    default:
        break;
    }
}
