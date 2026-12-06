/* ach_test.c — the achievements' rules, fed made-up games, and the launcher channel's lines.
 * No game files needed: ctest, or build/sb2020_ach_test. */
#include "ach_logic.h"
#include "launcher.h"
#include <stdio.h>
#include <string.h>

static ach_t A;
static int earned[ACH_END], firsts[ACH_END], order[64], norder, failures;

static void on_earn(int id, int first, void *user) {
    (void)user;
    earned[id]++;
    if (first) firsts[id]++;
    if (norder < 64) order[norder++] = id;
}

static void ev(int type, int side, int a, int b, int c, int d) {
    ach_event_t e = { type, side, a, b, c, d };
    ach_feed(&A, &e);
}

static void fresh(void) {
    ach_init(&A, on_earn, NULL);
    memset(earned, 0, sizeof(earned));
    memset(firsts, 0, sizeof(firsts));
    norder = 0;
}

/* Where an achievement was first earned in this test, -1 if not */
static int at(int id) {
    for (int i = 0; i < norder; i++) if (order[i] == id) return i;
    return -1;
}

static void check(int cond, const char *what, int line) {
    if (!cond) { printf("FAIL line %d: %s\n", line, what); failures++; }
}
#define CHECK(c) check((c), #c, __LINE__)

/* The player at side `me` (0 visitors, 1 home); `start`: watched from the first pitch */
static void begin(int me, int team, int start, int ws) { ev(AE_GAME_BEGIN, me, team, start, ws, 0); }

/* One plate appearance of side `bat` in half `h`, with the result `code` */
static void at_bat(int h, int bat, int outs, int code, int slot) {
    ev(AE_BATTER, bat, 0, 0, 0, 0);
    ev(AE_PITCH, 1 - bat, h, outs, 0, 0);
    ev(AE_RESULT, bat, code, 0, slot, 0);
    if (code == 8) ev(AE_WALK, bat, 0, 0, 0, 0);
    if (code == 7) ev(AE_HBP, bat, 0, 0, 0, 0);
    if (code == 1) ev(AE_STRIKEOUT, bat, 0, 0, 0, 0);
    ev(AE_PLAY_END, bat, outs + (code <= 2), 0, 0, 0);
}

/* The opponent's half `h` (they bat): three up, three down unless `code` says otherwise first */
static void their_half(int h, int first_code) {
    int bat = h & 1;
    at_bat(h, bat, 0, first_code, 0);
    int outs = first_code <= 2;
    while (outs < 3) { at_bat(h, bat, outs, 2, 0); outs++; }
    ev(AE_SIDE_RETIRED, 1 - bat, 0, 0, 0, 0);
}

static void our_half(int h) {
    int bat = h & 1;
    for (int o = 0; o < 3; o++) at_bat(h, bat, o, 2, o);
    ev(AE_SIDE_RETIRED, 1 - bat, 0, 0, 0, 0);
}

/* Nine innings, the player visiting: the opponent's halves are odd. Opponent's first batter in
 * the 5th gets `their5` */
static void nine_innings(int their5) {
    for (int h = 0; h < 18; h++) {
        if (h & 1) their_half(h, h == 9 ? their5 : 2);
        else our_half(h);
    }
}

int main(void) {
    /* walks and hit by pitch: only the player's */
    fresh();
    begin(0, 0, 1, 0);
    at_bat(1, 1, 0, 8, 0);
    at_bat(1, 1, 0, 7, 0);
    CHECK(!earned[ACH_TAKE_A_WALK] && !earned[ACH_CALL_AN_AMBULANCE]);
    at_bat(2, 0, 0, 8, 0);
    at_bat(2, 0, 0, 7, 1);
    CHECK(firsts[ACH_TAKE_A_WALK] == 1 && firsts[ACH_CALL_AN_AMBULANCE] == 1);

    /* immaculate inning: 9 pitches, 3 strikeouts, the player fielding (home: odd halves bat... here visitors field in odd) */
    fresh();
    begin(0, 0, 1, 0);
    for (int k = 0; k < 3; k++) {
        ev(AE_BATTER, 1, 0, 0, 0, 0);
        for (int p = 0; p < 3; p++) ev(AE_PITCH, 0, 1, k, 0, 0);
        if (k == 2) ev(AE_SIDE_RETIRED, 0, 0, 0, 0, 0);   /* the game's order on a third-out strikeout */
        ev(AE_STRIKEOUT, 1, 0, 0, 0, 0);
        ev(AE_RESULT, 1, 1, 0, 0, 0);
    }
    CHECK(!earned[ACH_IMMACULATE_INNING]);
    ev(AE_BATTER, 0, 0, 0, 0, 0);
    CHECK(firsts[ACH_IMMACULATE_INNING] == 1 && !earned[ACH_PERFECT_INNING]);

    /* ten pitches (a foul) is not immaculate */
    fresh();
    begin(0, 0, 1, 0);
    for (int k = 0; k < 3; k++) {
        ev(AE_BATTER, 1, 0, 0, 0, 0);
        for (int p = 0; p < 3 + (k == 1); p++) ev(AE_PITCH, 0, 1, k, 0, 0);
        ev(AE_STRIKEOUT, 1, 0, 0, 0, 0);
    }
    ev(AE_SIDE_RETIRED, 0, 0, 0, 0, 0);
    ev(AE_BATTER, 0, 0, 0, 0, 0);
    CHECK(!earned[ACH_IMMACULATE_INNING]);

    /* perfect inning: three pitches; not when the half was joined late */
    fresh();
    begin(1, 5, 1, 0);
    for (int k = 0; k < 3; k++) at_bat(0, 0, k, 2, 0);
    ev(AE_SIDE_RETIRED, 1, 0, 0, 0, 0);
    ev(AE_BATTER, 1, 0, 0, 0, 0);
    CHECK(firsts[ACH_PERFECT_INNING] == 1);
    fresh();
    begin(1, 5, 0, 0);
    for (int k = 1; k < 3; k++) at_bat(0, 0, k, 2, 0);
    ev(AE_SIDE_RETIRED, 1, 0, 0, 0, 0);
    ev(AE_BATTER, 1, 0, 0, 0, 0);
    CHECK(!earned[ACH_PERFECT_INNING]);
    /* nor the player's own side retired on three pitches */
    fresh();
    begin(1, 5, 1, 0);
    for (int k = 0; k < 3; k++) at_bat(1, 1, k, 2, 0);
    ev(AE_SIDE_RETIRED, 0, 0, 0, 0, 0);
    ev(AE_BATTER, 0, 0, 0, 0, 0);
    CHECK(!earned[ACH_PERFECT_INNING]);

    /* a perfect game: perfect, no-hitter and shutout, the implied ones first */
    fresh();
    begin(0, 3, 1, 0);
    nine_innings(2);
    ev(AE_SCORE, -1, 1, 0, 0, 0);
    ev(AE_GAME_END, -1, 1, 0, 0, 0);
    CHECK(firsts[ACH_PERFECT_GAME] == 1 && firsts[ACH_NO_HIT] == 1 && firsts[ACH_SHUTOUT] == 1);
    CHECK(at(ACH_NO_HIT) < at(ACH_PERFECT_GAME) && at(ACH_SHUTOUT) < at(ACH_PERFECT_GAME));
    CHECK(firsts[ACH_PENNY_PINCHER] == 1 && !earned[ACH_EXTRA_INNINGS] && !earned[ACH_COMEBACK]);
    CHECK((A.teams_won & (1 << 3)) && !earned[ACH_WELL_TRAVELLED]);

    /* a walk: a no-hitter, not perfect */
    fresh();
    begin(0, 3, 1, 0);
    nine_innings(8);
    ev(AE_GAME_END, -1, 1, 0, 0, 0);
    CHECK(firsts[ACH_NO_HIT] == 1 && !earned[ACH_PERFECT_GAME] && firsts[ACH_SHUTOUT] == 1);

    /* a hit: neither; a no-hitter lost still is one */
    fresh();
    begin(0, 3, 1, 0);
    nine_innings(3);
    ev(AE_GAME_END, -1, 1, 0, 0, 0);
    CHECK(!earned[ACH_NO_HIT] && !earned[ACH_PERFECT_GAME]);
    fresh();
    begin(0, 3, 1, 0);
    nine_innings(8);
    ev(AE_GAME_END, -1, 0, 1, 0, 0);
    CHECK(firsts[ACH_NO_HIT] == 1 && !earned[ACH_SHUTOUT] && !earned[ACH_PENNY_PINCHER]);

    /* the opponent batted in only seven halves (a game joined late, or the game cut short) */
    fresh();
    begin(0, 3, 1, 0);
    for (int h = 4; h < 18; h++) {
        if (h & 1) their_half(h, 2);
        else our_half(h);
    }
    ev(AE_GAME_END, -1, 1, 0, 0, 0);
    CHECK(!earned[ACH_NO_HIT] && !earned[ACH_PERFECT_GAME] && firsts[ACH_SHUTOUT] == 1);

    /* a game not watched from the start (a saved one) counts for no whole-game achievement */
    fresh();
    begin(0, 3, 1, 0);
    ev(AE_RESUMED, -1, 0, 0, 0, 0);
    begin(0, 3, 0, 0);
    nine_innings(2);
    ev(AE_GAME_END, -1, 1, 0, 0, 0);
    CHECK(!earned[ACH_NO_HIT] && !earned[ACH_PERFECT_GAME] && !earned[ACH_PENNY_PINCHER] && firsts[ACH_SHUTOUT] == 1);

    /* home runs: a grand slam brings Touch 'Em All first; the opponent's count for nothing */
    fresh();
    begin(1, 0, 1, 0);
    ev(AE_ZONE_HR, 0, 4, 0, 0, 0);
    ev(AE_INSIDE_HR, 0, 0, 0, 0, 0);
    CHECK(!earned[ACH_TOUCH_EM_ALL] && !earned[ACH_I_AM_SPEED]);
    ev(AE_ZONE_HR, 1, 4, 0, 0, 0);
    CHECK(firsts[ACH_GRAND_SALAMI] == 1 && firsts[ACH_TOUCH_EM_ALL] == 1 && at(ACH_TOUCH_EM_ALL) < at(ACH_GRAND_SALAMI));
    ev(AE_INSIDE_HR, 1, 0, 0, 0, 0);
    CHECK(firsts[ACH_I_AM_SPEED] == 1);
    ev(AE_ZONE_HR, 1, 1, 0, 0, 0);
    CHECK(earned[ACH_TOUCH_EM_ALL] >= 2 && firsts[ACH_TOUCH_EM_ALL] == 1);

    /* a bunt single; a bunt out isn't one */
    fresh();
    begin(0, 0, 1, 0);
    ev(AE_BATTER, 0, 0, 0, 0, 0);
    ev(AE_RESULT, 0, 2, 1, 0, 0);
    ev(AE_BATTER, 0, 0, 0, 0, 0);
    CHECK(!earned[ACH_SMALL_BALL]);
    ev(AE_RESULT, 0, 3, 1, 1, 0);
    ev(AE_BATTER, 0, 0, 0, 0, 0);
    CHECK(firsts[ACH_SMALL_BALL] == 1);

    /* double and triple plays, fielding; not batting into one */
    fresh();
    begin(0, 0, 1, 0);
    ev(AE_PITCH, 1, 0, 0, 0, 0);            /* the player bats in the top */
    ev(AE_PLAY_END, 0, 2, 0, 0, 0);
    CHECK(!earned[ACH_TURNING_TWO]);
    ev(AE_PITCH, 0, 1, 0, 0, 0);
    ev(AE_PLAY_END, 1, 2, 0, 0, 0);
    CHECK(firsts[ACH_TURNING_TWO] == 1 && !earned[ACH_TURNING_THREE]);
    ev(AE_PITCH, 0, 3, 0, 0, 0);
    ev(AE_SIDE_RETIRED, 0, 0, 0, 0, 0);
    CHECK(firsts[ACH_TURNING_THREE] == 1 && firsts[ACH_TURNING_TWO] == 1 && earned[ACH_TURNING_TWO] >= 2);

    /* stolen base, Robbed, upgrades (between games too, and only the player's) */
    fresh();
    begin(1, 0, 1, 0);
    ev(AE_STEAL, 0, 0, 0, 0, 0);
    ev(AE_JUMP_CATCH, 1, 0, 0, 0, 0);
    ev(AE_PURCHASE, 0, 3, 0, 0, 0);
    CHECK(!earned[ACH_STOLEN_BASE] && !earned[ACH_ROBBED] && !earned[ACH_WHATEVER_IT_TAKES]);
    ev(AE_STEAL, 1, 0, 0, 0, 0);
    ev(AE_JUMP_CATCH, 1, 1, 0, 0, 0);
    CHECK(firsts[ACH_STOLEN_BASE] == 1 && firsts[ACH_ROBBED] == 1);
    ev(AE_PURCHASE, 1, 0, 1, 0, 0);
    CHECK(firsts[ACH_WHATEVER_IT_TAKES] == 1 && !earned[ACH_HEAVY_METAL]);
    ev(AE_GAME_END, -1, 0, 5, 0, 0);
    CHECK(!earned[ACH_PENNY_PINCHER] && firsts[ACH_SHUTOUT] == 1);
    ev(AE_PURCHASE, 1, 3, 1, 0, 0);
    CHECK(firsts[ACH_HEAVY_METAL] == 1);

    /* the cycle: one batter, four kinds of hit, in one game */
    fresh();
    begin(0, 0, 1, 0);
    for (int code = 3; code <= 6; code++) {
        ev(AE_BATTER, 0, 0, 0, 0, 0);
        ev(AE_RESULT, 0, code, 0, code == 5 ? 4 : 2, 0);
    }
    ev(AE_BATTER, 0, 0, 0, 0, 0);
    CHECK(!earned[ACH_CYCLE]);
    ev(AE_RESULT, 0, 5, 0, 2, 0);
    ev(AE_BATTER, 0, 0, 0, 0, 0);
    CHECK(firsts[ACH_CYCLE] == 1);

    /* a comeback from five down, in extra innings */
    fresh();
    begin(1, 7, 1, 0);
    ev(AE_SCORE, -1, 5, 0, 0, 0);
    ev(AE_SCORE, -1, 5, 5, 0, 0);
    ev(AE_PITCH, 0, 19, 2, 0, 0);
    ev(AE_SCORE, -1, 5, 6, 0, 0);
    ev(AE_GAME_END, -1, 5, 6, 0, 0);
    CHECK(firsts[ACH_COMEBACK] == 1 && firsts[ACH_EXTRA_INNINGS] == 1 && !earned[ACH_SHUTOUT]);
    fresh();
    begin(1, 7, 1, 0);
    ev(AE_SCORE, -1, 4, 0, 0, 0);
    ev(AE_PITCH, 0, 17, 2, 0, 0);
    ev(AE_GAME_END, -1, 4, 6, 0, 0);
    CHECK(!earned[ACH_COMEBACK] && !earned[ACH_EXTRA_INNINGS]);

    /* the season: pennant; World Series (brings the pennant); unbeaten (brings both) */
    fresh();
    begin(0, 2, 1, 0);
    ev(AE_GAME_END, -1, 3, 1, 0, 0);
    ev(AE_PENNANT, -1, 0, 0, 0, 0);
    CHECK(firsts[ACH_PENNANT] == 1 && !earned[ACH_WORLD_SERIES]);
    fresh();
    begin(0, 2, 1, 1);
    ev(AE_GAME_END, -1, 3, 1, 0, 1);
    CHECK(firsts[ACH_WORLD_SERIES] == 1 && firsts[ACH_PENNANT] == 1 && !earned[ACH_INVINCIBLES]);
    fresh();
    begin(0, 2, 1, 1);
    ev(AE_GAME_END, -1, 1, 3, 0, 0);
    CHECK(!earned[ACH_WORLD_SERIES]);
    begin(0, 2, 1, 1);
    ev(AE_GAME_END, -1, 3, 1, 0, 0);
    CHECK(firsts[ACH_INVINCIBLES] == 1 && firsts[ACH_WORLD_SERIES] == 1 && firsts[ACH_PENNANT] == 1);
    CHECK(at(ACH_PENNANT) < at(ACH_WORLD_SERIES) && at(ACH_WORLD_SERIES) < at(ACH_INVINCIBLES));

    /* every team */
    fresh();
    for (int t = 0; t < ACH_TEAMS; t++) {
        begin(t & 1, t, 0, 0);
        ev(AE_GAME_END, -1, t & 1 ? 0 : 2, t & 1 ? 2 : 0, 0, 0);
        CHECK(!earned[ACH_WELL_TRAVELLED] == (t < ACH_TEAMS - 1));
    }

    /* not a game against the computer: nothing */
    fresh();
    begin(-1, -1, 1, 1);
    nine_innings(2);
    ev(AE_ZONE_HR, 0, 4, 0, 0, 0);
    ev(AE_GAME_END, -1, 1, 0, 0, 0);
    ev(AE_PENNANT, -1, 0, 0, 0, 0);
    ev(AE_PURCHASE, 0, 3, 0, 0, 0);
    CHECK(ach_count(&A) == 0 && norder == 0);

    /* the list: ids in order, points the spec allows, events unique */
    int total = 0;
    for (int i = 1; i < ACH_END; i++) {
        const ach_def_t *d = &ach_defs[i];
        CHECK(d->id == i && d->title && d->description && d->event);
        CHECK(d->points == 5 || d->points == 10 || d->points == 25 || d->points == 50);
        for (int j = 1; j < i; j++) CHECK(strcmp(ach_defs[j].event, d->event) && strcmp(ach_defs[j].title, d->title));
        total += d->points;
    }

    /* the channel's lines */
    char line[256], t[32];
    launcher_line_hello(line, sizeof(line), "ngcd", "superbaseball2020recomp", NULL);
    CHECK(!strcmp(line, "{\"t\":\"hello\",\"sdk\":1,\"console\":\"ngcd\",\"memory\":false,\"game\":\"superbaseball2020recomp\"}"));
    launcher_line_event(line, sizeof(line), "grand_salami", 1234);
    CHECK(!strcmp(line, "{\"t\":\"event\",\"name\":\"grand_salami\",\"frame\":1234}"));
    launcher_line_event(line, sizeof(line), "a\"b\\c\n", 0);
    CHECK(!strcmp(line, "{\"t\":\"event\",\"name\":\"a\\\"b\\\\c\\n\",\"frame\":0}"));
    static const struct { const char *line, *type; } k_types[] = {
        { "{\"t\":\"quiet\"}", "quiet" },
        { "  { \"t\" : \"quiet\" }", "quiet" },
        { "{\"x\":{\"t\":\"no\"},\"t\":\"quiet\"}", "quiet" },
        { "{\"x\":[\"t\",\"no\"],\"y\":\"t\"}", "" },
        { "{\"x\":{\"t\":\"no\"}}", "" },
        { "[\"t\",\"quiet\"]", "" },
        { "{\"t\":5}", "" },
        { "{\"t\":\"qu", "" },
        { "", "" },
    };
    for (size_t i = 0; i < sizeof(k_types) / sizeof(k_types[0]); i++) {
        launcher_message_type(k_types[i].line, strlen(k_types[i].line), t, sizeof(t));
        if (strcmp(t, k_types[i].type)) { printf("FAIL: type of %s is \"%s\"\n", k_types[i].line, t); failures++; }
    }

    printf("%s: %d achievements, %d points\n", failures ? "FAILED" : "ok", ACH_END - 1, total);
    return failures != 0;
}
