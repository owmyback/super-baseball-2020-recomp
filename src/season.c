/* season.c — a league game is saved when it ends.
 *
 * The game saves to the memory card at each change of sides, and nowhere else. A save is one
 * game in progress (both teams, the half inning, the score, the lineups, the money) with the
 * league's standings. A game's result goes into the standings only after its GAME SET screen,
 * and the next save is at the next game's first change of sides: quit in between and loading
 * brings back the finished game's last half inning, its result lost to the season.
 *
 * So when a league game ends, the game's own save routine runs once more, before the result is
 * recorded. Restoring a game starts it at its half inning, where the game's own check ($3CA0)
 * ends a game that is decided: the bottom of the 9th with the home side ahead, or the top of
 * an inning after the 9th with the score not tied (a game is never tied). The save gives the
 * half inning that check ends the game at; loading it, the game ends at once and goes on as if
 * the player had never quit: GAME SET, the result recorded once, the next opponent, the next
 * game. A restore clears its flag at the first change of sides, which a game ending at once
 * never reaches, so the flag is cleared here: else the next game would be restored again.
 *
 * What the game keeps (A5 = $108000):
 *   $1000A2  bit 0 the demo, bit 3 a saved game is being restored, bit 4 the World Series,
 *            bit 7 two players
 *   $105BD9  2 = the World Series
 *   $1043C8  the game task: +$43 the half inning (0 = the top of the 1st), +$44 the visitors'
 *            runs, +$45 the home side's
 *   $C1B6    the save: packs the game and writes the card (D0-D6/A0-A7 kept), D7.w 0 or -1
 *   $106A    the game is over, a main state; $1070 is after its first call */
#include "season.h"
#include <neogeorecomp/bus.h>
#include <neogeorecomp/cpu.h>
#include <neogeorecomp/neogeo.h>
#include <stdio.h>

#define MODE       0x1000A2u
#define MODE_DEMO     0x01
#define MODE_RESTORED 0x08
#define MODE_SERIES   0x10
#define MODE_2P       0x80
#define LEAGUE     0x105BD9u
#define GAME_TASK  0x1043C8u
#define SAVE       0x00C1B6u
#define GAME_OVER  0x001070u

static struct {
    int on;                       /* the save is running; it returns to GAME_OVER */
    uint32_t sp, task, d7;
    uint8_t half;
    uint16_t ccr;
} s_save;

/* The half inning a restored game ends at once, for one that ended in `half` with these runs;
 * -1 when it can't be one (a game ends only in the 9th or later). */
static int ending_half(int half, int visitors, int home) {
    if (half == 0x10) half = 0x11;              /* in the top of the 9th: as if after it */
    else if (half > 0x11 && (half & 1)) half++; /* a walk-off after the 9th: the next top */
    if (half == 0x11 && visitors < home) return half;
    if (half >= 0x12 && !(half & 1) && visitors != home) return half;
    return -1;
}

static void hook(uint32_t addr, void *user) {
    (void)addr; (void)user;
    if (s_save.on) {                            /* back from the save */
        s_save.on = 0;
        if (CPU.a[7] == s_save.sp) {
            ng_w8(s_save.task + 0x43, s_save.half);
            fprintf(stderr, "[season] the game's end is saved%s\n", (CPU.d[7] & 0xFFFF) ? ": the card refused it" : "");
            CPU.d[7] = s_save.d7;
            ng_set_ccr(s_save.ccr);
            return;
        }
    }
    uint8_t mode = ng_r8(MODE);
    if (mode & MODE_DEMO) return;
    if (mode & MODE_RESTORED) {                 /* a saved game that had ended: the next one is new */
        ng_w8(MODE, mode & ~MODE_RESTORED);
        return;
    }
    if (mode & (MODE_SERIES | MODE_2P) || ng_r8(LEAGUE) == 2) return;
    uint32_t t = ng_r32(GAME_TASK);
    if (t < 0x100000 || t >= 0x110000) return;
    uint8_t half = ng_r8(t + 0x43);
    int end = ending_half(half, ng_r8(t + 0x44), ng_r8(t + 0x45));
    if (end < 0) return;
    s_save.task = t;
    s_save.half = half;
    s_save.d7 = CPU.d[7];
    s_save.ccr = ng_get_ccr();
    s_save.sp = CPU.a[7];
    s_save.on = 1;
    ng_w8(t + 0x43, (uint8_t)end);
    ng_push32(GAME_OVER);                       /* jsr SAVE, from GAME_OVER */
    CPU.pc = SAVE;
}

void season_init(void) {
    if (!ng_add_code_hook(GAME_OVER, hook, NULL)) fprintf(stderr, "[season] cannot hook $%X\n", (unsigned)GAME_OVER);
}
