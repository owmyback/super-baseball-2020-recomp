/* The coverage rules (mods/coverage_logic.c) on made-up plays: ctest, or build/sb2020_coverage_test. */
#include "coverage_logic.h"
#include <stdio.h>
#include <string.h>

static int s_fail;

/* The fielders where the game stands them for a batter */
static const cov_pt k_places[COV_FIELDERS] = {
    { 0x700, 0xCF0 }, { 0x700, 0xF40 }, { 0x900, 0xCE0 }, { 0x880, 0xB00 }, { 0x580, 0xCC0 },
    { 0x580, 0xB00 }, { 0x400, 0x900 }, { 0x700, 0x700 }, { 0xA00, 0x900 },
};

static const char *job_name(int j) {
    switch (j) {
    case COV_KEEP: return "-";
    case COV_CHASE: return "ball";
    case COV_FIRST: return "1st";
    case COV_SECOND: return "2nd";
    case COV_THIRD: return "3rd";
    case COV_HOME: return "home";
    case COV_STAND: return "stand";
    case COV_CHASE_LATE: return "late";
    default: return "?";
    }
}

/* want: nine names in the order P C 1B 2B 3B SS LF CF RF, or NULL for "left to the game" */
static void play(const char *what, int lx, int ly, int vx, int vy, int vz, int runners, int bunt, const char *want) {
    cov_play_t p;
    memset(&p, 0, sizeof(p));
    p.land.x = lx; p.land.y = ly; p.vx = vx; p.vy = vy; p.vz = vz; p.runners = runners; p.bunt = bunt;
    memcpy(p.at, k_places, sizeof(k_places));
    uint8_t jobs[COV_FIELDERS];
    int did = coverage_assign(&p, jobs);
    char got[128] = "";
    if (did) for (int i = 0; i < COV_FIELDERS; i++) { strcat(got, i ? " " : ""); strcat(got, job_name(jobs[i])); }
    int ok = want ? did && !strcmp(got, want) : !did;
    if (!ok) { s_fail++; printf("FAIL %s\n  want %s\n  got  %s\n", what, want ? want : "(the game's play)", did ? got : "(the game's play)"); }
    if (did) {                          /* whatever the play: nobody has two jobs' worth, first is covered */
        int first = 0, chasers = 0;
        for (int i = 0; i < COV_FIELDERS; i++) { first += jobs[i] == COV_FIRST; chasers += jobs[i] == COV_CHASE; }
        if (first != 1 || !chasers) { s_fail++; printf("FAIL %s: %d on first, %d going for the ball\n", what, first, chasers); }
    }
}

int main(void) {
    /*                                                                        P     C    1B    2B    3B    SS    LF CF   RF */
    play("deep fly to center", 0x772, 0x5F3, 150, -3071, 1842, 0, 0,         "stand home 1st ball 3rd 2nd - ball -");
    play("fly to right", 0x947, 0xA4F, 1184, -2505, 991, 0, 0,               "stand home 1st ball 3rd 2nd - - ball");
    play("single to left", 0x4A0, 0x9C0, -1500, -2600, 900, 0, 0,            "stand home 1st 2nd 3rd ball ball - -");
    play("grounder up the middle", 0x714, 0xD47, 197, -4013, -800, 0, 0,     "ball home 1st ball 3rd 2nd - ball -");
    play("grounder at the first baseman", 0x7C0, 0xE40, 2000, -2000, -500, 0, 0, "1st home ball stand 3rd 2nd - - ball");
    play("grounder to second", 0x780, 0xE00, 1300, -2600, -400, 0, 0,        "stand home 1st ball 3rd 2nd - - ball");
    play("grounder to short", 0x6A0, 0xE00, -1500, -4000, -300, 0, 0,        "stand home 1st 2nd 3rd ball ball - -");
    play("grounder at the third baseman", 0x640, 0xE40, -2657, -2657, -892, 0, 0, "stand home 1st 2nd ball 3rd ball - -");
    play("slow roller to the right", 0x760, 0xE60, 300, -500, -100, 0, 0,    "ball home 1st ball 3rd 2nd - - ball");
    play("pop-up at the mound", 0x720, 0xD10, 20, -400, 3000, 0, 0,          "ball home 1st ball 3rd 2nd - ball -");
    play("bunt, nobody on", 0x710, 0xE4D, 74, -761, 75, 0, 1,                "ball late ball 1st ball 2nd - - -");
    play("bunt, runner on second", 0x710, 0xE4D, 74, -761, 75, COV_ON_SECOND, 1, "ball late ball 1st 3rd 2nd - - -");
    play("bunt, runner on third", 0x6F0, 0xE4D, -74, -761, 75, COV_ON_THIRD, 1,  "ball home ball 1st 3rd 2nd - - -");
    play("in front of the plate", 0x705, 0xEE0, 30, -200, -50, 0, 0,         "ball late 1st ball 3rd 2nd - ball ball");
    play("foul fly down the right side", 0xCA3, 0xD24, 2398, -994, 1387, 0, 0,  "1st home ball stand 3rd 2nd - - ball");
    play("fly down the left line", 0x380, 0xA80, -2400, -2500, 1500, 0, 0,   "stand home 1st 2nd 3rd ball ball - -");
    play("over the wall in center", 0x700, -0x27, 0, -4172, 2500, 0, 0,       "stand home 1st ball 3rd 2nd - ball -");
    play("between left and center", 0x560, 0x800, -900, -3400, 1700, 0, 0,   "stand home 1st 2nd 3rd ball ball ball -");
    play("chopped foul to the right", 0x727, 0xEF9, 2173, -901, -2354, 0, 0, "1st late ball stand 3rd 2nd - - ball");
    play("foul pop behind the plate", 0x6C0, 0xF80, -200, 300, 2500, 0, 0,   NULL);
    /* during the play */
    const cov_pt mound = { 0x700, 0xCF0 }, first = { 0x900, 0xD00 };
#define CHECK(what, got, want) do { if ((got) != (want)) { s_fail++; printf("FAIL %s\n", what); } } while (0)
    CHECK("the pitcher stays on a ball in front of him", coverage_pitcher_back((cov_pt){ 0x710, 0xD80 }, mound), 0);
    CHECK("the pitcher stays on a ball just behind the mound", coverage_pitcher_back((cov_pt){ 0x720, 0xC40 }, mound), 0);
    CHECK("the pitcher gives up a ball past second", coverage_pitcher_back((cov_pt){ 0x720, 0xA40 }, mound), 1);
    CHECK("the pitcher gives up a ball well past him", coverage_pitcher_back((cov_pt){ 0x700, 0xD00 }, (cov_pt){ 0x700, 0xEC0 }), 1);
    CHECK("a slow ball beside first: he goes", coverage_leave_base((cov_pt){ 0x8A0, 0xD30 }, 0x200, first, -1), 1);
    CHECK("a fast ball beside first: he stays", coverage_leave_base((cov_pt){ 0x8A0, 0xD30 }, 0xF00, first, -1), 0);
    CHECK("a fast ball at his feet: he goes", coverage_leave_base((cov_pt){ 0x8F0, 0xD20 }, 0xF00, first, -1), 1);
    CHECK("a slow ball beside first, a chaser nearer: he stays", coverage_leave_base((cov_pt){ 0x8A0, 0xD30 }, 0x200, first, 0x30), 0);
    CHECK("a slow ball beside first, a chaser further: he goes", coverage_leave_base((cov_pt){ 0x8A0, 0xD30 }, 0x200, first, 0x200), 1);
    CHECK("a slow ball beside first, a chaser about as near: he stays", coverage_leave_base((cov_pt){ 0x8A0, 0xD30 }, 0x200, first, 0x90), 0);
    CHECK("a slow ball far from first: he stays", coverage_leave_base((cov_pt){ 0x780, 0xD30 }, 0x200, first, -1), 0);
    if (s_fail) { printf("%d failed\n", s_fail); return 1; }
    printf("coverage: all plays as expected\n");
    return 0;
}
