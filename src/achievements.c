/* achievements.c — the game's side of our achievements (see achievements.h).
 *
 * What the game keeps (A5 = $108000):
 *   $1043C8  the game task: +$40 strikes, +$41 balls, +$42 outs, +$43 half inning (0 = top of
 *            the 1st), +$44 visitors' runs, +$45 home runs
 *   $1043C0, $1043C4  the visitors' and home team: +$35 bit 7 the computer plays it, +$48.w the
 *            team (0-11), +$4E its plate appearances
 *   $1043A0  the batter: +$35 bit 4 his result is in
 *   $1000A2  bit 0 demo, bit 3 a saved game is being restored, bit 4 World Series, bit 7 two players
 *   $10009B  bit 2 a bunt
 *   $1000B2  the bases: bits 2, 4, 6 a runner on first, second, third; bits 1, 3, 5, 7 one running
 *            from home (the batter), first, second, third
 *   $105BCC  wins and losses (BCD), two bytes per team of the league; $105BD9 2 = World Series;
 *            $105BDB the player's team in the league
 *   $106D23  who is in the shop: 0 visitors, 1 home
 *   $68C40, $7B260  the field's tiles and each tile's kind: $12 is the Home Run Zone
 *
 * Where the game's code says what happened: each address below is where control arrives (a
 * routine, or the instruction after a call), so the registers are the game's at that point. */
#include "achievements.h"
#include "launcher.h"
#include <neogeorecomp/bus.h>
#include <neogeorecomp/cpu.h>
#include <neogeorecomp/neogeo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define GAME_TASK  0x1043C8u
#define TEAM_A     0x1043C0u
#define TEAM_B     0x1043C4u
#define BATTER     0x1043A0u
#define MODE       0x1000A2u          /* the game's (-$7F5E,A5) and so on, A5 = $108000 */
#define PLAY       0x10009Bu
#define BASES      0x1000B2u
#define BATTER_RUNS 0x02                /* in BASES */
#define LEAGUE     0x105BD9u
#define LEAGUE_ME  0x105BDBu
#define WON_LOST   0x105BCCu
#define SHOPPER    0x106D23u
#define ZONE_MAP   0x68C40u
#define ZONE_KIND  0x7B260u
#define ZONE_HR    0x12

static ach_t s_ach;
static int s_log, s_force = -1;
static const char *s_store;
static char s_store_arg[1024];
static void (*s_toast)(const char *);
static long s_frame;
static long long s_when[ACH_END];
static uint8_t s_sent[ACH_END];               /* told the launcher this session */
static int s_new_game, s_score_a, s_score_b;
static int s_batter_ran;                      /* since the pitch: the ball was put in play */
static uint32_t s_batters[32];
static struct { int valid; int32_t x, y, z, dx, dy, dz; int16_t gravity, drag; uint16_t lift; } s_flight;

/* ---- memory ---- */

static uint8_t rd8(uint32_t a) { uint16_t w = bus_peek16(a & ~1u); return (uint8_t)(a & 1 ? w : w >> 8); }
static uint16_t rd16(uint32_t a) { return bus_peek16(a); }
static uint32_t rd32(uint32_t a) { return (uint32_t)bus_peek16(a) << 16 | bus_peek16(a + 2); }
static int bcd(uint8_t v) { return (v >> 4) * 10 + (v & 15); }
static uint32_t ret_addr(void) { return rd32(CPU.a[7]); }   /* at a routine's first instruction */

static uint32_t task(void) { return rd32(GAME_TASK); }
static int half(void) { return rd8(task() + 0x43); }
static int batting(void) { return half() & 1; }
static int fielding(void) { return 1 - (half() & 1); }

/* The player's side in a game against the computer, now; -1 when it isn't one */
static int human_side(void) {
    uint32_t a = rd32(TEAM_A), b = rd32(TEAM_B);
    if (!a || !b) return -1;
    if (s_force >= 0) return s_force;
    if (rd8(MODE) & 0x81) return -1;
    int cpu_a = rd8(a + 0x35) >> 7, cpu_b = rd8(b + 0x35) >> 7;
    return cpu_a == cpu_b ? -1 : cpu_a;
}

/* ---- the list on disk ---- */

static void save(void) {
    if (!s_store) return;
    char tmp[1100];
    snprintf(tmp, sizeof(tmp), "%s.tmp", s_store);
    FILE *f = fopen(tmp, "w");
    if (!f) { fprintf(stderr, "[achievements] cannot write %s\n", tmp); return; }
    fprintf(f, "# 2020 Super Baseball (recompiled): achievements earned. Each line: id, when (Unix time), # title\n");
    for (int i = 1; i < ACH_END; i++)
        if (s_ach.unlocked[i]) fprintf(f, "%d %lld # %s\n", i, s_when[i], ach_defs[i].title);
    fprintf(f, "teams %03x # Well Travelled: teams that won a game (bits 0-11)\n", s_ach.teams_won);
    int bad = ferror(f);
    if (fclose(f) || bad) { fprintf(stderr, "[achievements] cannot write %s\n", tmp); remove(tmp); return; }
#ifdef _WIN32
    remove(s_store);
#endif
    if (rename(tmp, s_store)) { fprintf(stderr, "[achievements] cannot replace %s\n", s_store); remove(tmp); }
}

static void load(void) {
    FILE *f = s_store ? fopen(s_store, "r") : NULL;
    if (!f) return;
    char line[512];
    int n = 0;
    while (fgets(line, sizeof(line), f)) {
        int id; long long when; unsigned teams;
        if (sscanf(line, "teams %x", &teams) == 1) s_ach.teams_won = (uint16_t)(teams & 0xFFF);
        else if (sscanf(line, "%d %lld", &id, &when) == 2 && id > 0 && id < ACH_END) {
            s_ach.unlocked[id] = 1;
            s_when[id] = when;
            n++;
        }
    }
    fclose(f);
    fprintf(stderr, "[achievements] %d of %d earned before (%s)\n", n, ACH_END - 1, s_store);
}

/* ---- earning ---- */

static void earned(int id, int first, void *user) {
    (void)user;
    const ach_def_t *d = &ach_defs[id];
    if (!s_sent[id]) {                       /* earned again: the launcher may not have it yet */
        s_sent[id] = 1;
        launcher_event(d->event, s_frame);
    }
    if (!first) return;
    s_when[id] = (long long)time(NULL);
    fprintf(stderr, "[achievements] frame %ld: unlocked \"%s\" (%s)\n", s_frame, d->title, d->event);
    save();
    if (s_toast && !launcher_quiet()) {
        char msg[160];
        snprintf(msg, sizeof(msg), "Achievement: %s", d->title);
        s_toast(msg);
    }
}

static const char *const k_names[] = {
    "game_begin", "resumed", "pitch", "batter", "result", "walk", "hbp", "strikeout", "zone_hr", "inside_hr",
    "steal", "play_end", "side_retired", "jump_catch", "purchase", "score", "game_end", "pennant",
};

static void feed(int type, int side, int a, int b, int c, int d) {
    ach_event_t e = { type, side, a, b, c, d };
    if (s_log && (type != AE_PITCH || s_log > 1))
        fprintf(stderr, "[ach] f%ld %s side=%d %d %d %d %d\n", s_frame, k_names[type], side, a, b, c, d);
    uint16_t teams = s_ach.teams_won;
    ach_feed(&s_ach, &e);
    if (s_ach.teams_won != teams) save();
}

/* The first thing to happen in a new game says what kind of game it is. A game is watched from
 * its start when nothing has happened in it yet: no count, outs, runs or runners, nobody has
 * batted. (A restored save in that state is the same game: saves are made between games.) */
static void ensure_game(void) {
    if (!s_new_game) return;
    uint32_t t = task(), a = rd32(TEAM_A), b = rd32(TEAM_B);
    if (!t || !a || !b) return;
    s_new_game = 0;
    int side = human_side();
    int team = side >= 0 ? rd16((side ? b : a) + 0x48) : -1;
    int start = rd8(t + 0x40) == 0 && rd8(t + 0x41) == 0 && rd8(t + 0x42) == 0 && rd8(t + 0x43) == 0 &&
                rd8(t + 0x44) == 0 && rd8(t + 0x45) == 0 && !(rd8(BASES) & 0x54) &&
                rd8(a + 0x4E) == 0 && rd8(b + 0x4E) == 0;
    int world_series = rd8(LEAGUE) == 2 || (rd8(MODE) & 0x10);
    memset(s_batters, 0, sizeof(s_batters));
    s_score_a = s_score_b = 0;
    feed(AE_GAME_BEGIN, side, team, start, world_series, 0);
}

static int batter_slot(uint32_t p) {
    for (int i = 0; i < 32; i++) {
        if (s_batters[i] == p) return i;
        if (!s_batters[i]) { s_batters[i] = p; return i; }
    }
    return -1;
}

/* ---- Robbed: would the ball have left through the Home Run Zone? ---- */

/* The kind of field tile under (x, y), as the game's $BEFC reads it */
static int zone_kind(int x, int y) {
    uint16_t col = (uint16_t)((uint32_t)(((unsigned)x & 0xFFF0) >> 3) * 0x90);
    uint16_t row = (uint16_t)((((unsigned)y >> 1) & 0xFFF0) >> 3);
    uint16_t tile = rd16(ZONE_MAP + (uint16_t)(col + row)) & 0x3FFF;
    return rd8(ZONE_KIND + tile);
}

/* The ball's flight as $5B8E moves it, from where it was last free, until it lands, hits the
 * wall or is over the Home Run Zone at 256 or higher (the game's home run, at $5F4A). */
static int was_going_out(void) {
    if (!s_flight.valid) return 0;
    int32_t x = s_flight.x, y = s_flight.y, z = s_flight.z, dx = s_flight.dx, dy = s_flight.dy, dz = s_flight.dz;
    for (int step = 0; step < 900; step++) {
        dz = (int32_t)((uint32_t)dz - (uint32_t)(int32_t)s_flight.gravity);
        dx = (int32_t)((uint32_t)dx - (uint32_t)((((int32_t)(int16_t)(dx >> 8)) * s_flight.drag) >> 8));
        dy = (int32_t)((uint32_t)dy - (uint32_t)((((int32_t)(int16_t)(dy >> 8)) * s_flight.drag) >> 8));
        dy = (int32_t)((uint32_t)dy + s_flight.lift);
        z = (int32_t)((uint32_t)z + (uint32_t)dz);
        x = (int32_t)((uint32_t)x + (uint32_t)dx);
        y = (int32_t)((uint32_t)y + (uint32_t)dy);
        int zi = (int16_t)(z >> 16), xi = (int16_t)(x >> 16), yi = (int16_t)(y >> 16);
        if (zi < 0 || xi < 0 || yi < 0) return 0;
        if ((unsigned)yi >= 0x1200) continue;
        int kind = zone_kind(xi, yi);
        if (!(kind & 0x10)) continue;
        if (zi >= 0x100 && kind == ZONE_HR) return 1;
        if (zi < 0x100) return 0;
    }
    return 0;
}

/* ---- the hooks ---- */

enum {
    H_NEW_GAME = 0x3946, H_RESTORED = 0x3BE2, H_GAME_OVER = 0x106A, H_PITCH = 0x41F6, H_SIDE_OUT = 0x51EA,
    H_BATTER = 0x2A86, H_WALK = 0x2AC8, H_STRIKEOUT = 0x2B52, H_PLAY_END = 0x2C1E, H_HBP = 0x2CC0,
    H_RESULT_ONCE = 0xA9D6, H_RESULT = 0xA9FC, H_RUNS = 0xEFA8, H_FIELD_MONEY = 0xE7C2, H_BAT_MONEY = 0xE7D8,
    H_BOUGHT = 0x1764A, H_PENNANT = 0x18F28, H_FLIGHT = 0x5B8E,
};

static void hook(uint32_t addr, void *user) {
    (void)user;
    switch (addr) {
    case H_NEW_GAME:                  /* the game task starts: a new game, or a saved one */
        s_new_game = 1;
        s_flight.valid = 0;
        return;
    case H_RESTORED:                  /* ... after the saved game is restored (the demo's scenes are too) */
        if (!(rd8(MODE) & 1)) launcher_save_loaded(s_frame);
        feed(AE_RESUMED, -1, 0, 0, 0, 0);
        return;
    case H_BOUGHT: {                  /* after the shop takes the money: A4 the shop, +$7E what */
        int side = human_side(), buyer = rd8(SHOPPER) ? 1 : 0;
        feed(AE_PURCHASE, buyer, rd8(CPU.a[4] + 0x7E), side >= 0 && buyer == side, 0, 0);
        return;
    }
    case H_PENNANT:
        feed(AE_PENNANT, -1, 0, 0, 0, 0);
        return;
    case H_FLIGHT: {                  /* a batted ball in the air, A4: as it is before this frame's move */
        uint32_t b = CPU.a[4];
        s_flight.valid = 1;
        s_flight.x = (int32_t)rd32(b + 0x10); s_flight.y = (int32_t)rd32(b + 0x14); s_flight.z = (int32_t)rd32(b + 0x18);
        s_flight.dx = (int32_t)rd32(b + 0x24); s_flight.dy = (int32_t)rd32(b + 0x28); s_flight.dz = (int32_t)rd32(b + 0x2C);
        s_flight.gravity = (int16_t)rd16(b + 0x40); s_flight.lift = rd16(b + 0x42); s_flight.drag = (int16_t)rd16(b + 0x44);
        if (s_log > 2) fprintf(stderr, "[ach] f%ld ball x=%d y=%d z=%d kind=%02X\n", s_frame, s_flight.x >> 16,
                               s_flight.y >> 16, s_flight.z >> 16, zone_kind(s_flight.x >> 16, s_flight.y >> 16));
        if (s_log > 1) {                /* the prediction as the ball flies, when it changes */
            static int last = -1;
            int out = was_going_out();
            if (out != last) fprintf(stderr, "[ach] f%ld flight x=%d y=%d z=%d: going out %d\n", s_frame,
                                     s_flight.x >> 16, s_flight.y >> 16, s_flight.z >> 16, out);
            last = out;
        }
        return;
    }
    default:
        break;
    }
    if (!task()) return;
    ensure_game();
    if (s_new_game) return;
    uint32_t t = task();
    switch (addr) {
    case H_PITCH:
        s_flight.valid = 0;
        s_batter_ran = 0;
        feed(AE_PITCH, fielding(), half(), rd8(t + 0x42), 0, 0);
        break;
    case H_SIDE_OUT: feed(AE_SIDE_RETIRED, fielding(), 0, 0, 0, 0); break;
    case H_BATTER: feed(AE_BATTER, batting(), 0, 0, 0, 0); break;
    case H_WALK: feed(AE_WALK, batting(), 0, 0, 0, 0); break;
    case H_HBP: feed(AE_HBP, batting(), 0, 0, 0, 0); break;
    case H_STRIKEOUT: feed(AE_STRIKEOUT, batting(), 0, 0, 0, 0); break;
    case H_PLAY_END: feed(AE_PLAY_END, batting(), rd8(t + 0x42), 0, 0, 0); break;
    case H_RESULT_ONCE: case H_RESULT: {   /* D0: the result; written unless $A9D6 finds one in */
        uint32_t p = rd32(BATTER);
        if (!p || (addr == H_RESULT_ONCE && (rd8(p + 0x35) & 0x10))) break;
        int code = CPU.d[0] & 0xFF;
        feed(AE_RESULT, batting(), code, (rd8(PLAY) >> 2) & 1, batter_slot(p), 0);
        /* from $79CE: the batter-runner reached a base, here home */
        if (addr == H_RESULT && code == 6 && ret_addr() == 0x79D2) feed(AE_INSIDE_HR, batting(), 0, 0, 0, 0);
        break;
    }
    case H_RUNS:                      /* D0 runs; from $49B2, a home run through the zone */
        if (ret_addr() == 0x49B8) feed(AE_ZONE_HR, batting(), CPU.d[0] & 0xFF, 0, 0, 0);
        break;
    case H_FIELD_MONEY:               /* D0 the fielders' reward (BCD), from $4608 for a catch: $800, $1000
                                         a jumping one ($1000A7 bit 6), $1500 a diving one (bit 7) */
        if (s_log > 2) fprintf(stderr, "[ach] f%ld fielders get $%X (from $%X)\n", s_frame, (unsigned)(CPU.d[0] & 0xFFFF), (unsigned)ret_addr());
        if (ret_addr() == 0x460E && (CPU.d[0] & 0xFFFF) == 0x1000)
            feed(AE_JUMP_CATCH, fielding(), was_going_out(), 0, 0, 0);
        break;
    case H_BAT_MONEY: {               /* D0 the batters' reward, from $7990 for a runner safe at a base */
        /* A runner (not the batter) safe at the next base with the ball not put in play is a
         * stolen base: $200 when he goes on the pitch; the reward for the base ($300 second, $500
         * third, $800 home) when the play goes live with him running (a ball he goes on, a throw
         * to the base). The ball is in play once the batter runs: the game's own flags for a live
         * ball are the same for both. */
        unsigned money = CPU.d[0] & 0xFFFF;
        if (rd8(BASES) & BATTER_RUNS) s_batter_ran = 1;
        if (s_log > 2 && ret_addr() == 0x7996)
            fprintf(stderr, "[ach] f%ld a runner gets $%X (%s, the batter %s)\n", s_frame, money,
                    CPU.a[4] == rd32(BATTER) ? "the batter" : "not the batter", s_batter_ran ? "ran" : "didn't run");
        if (ret_addr() == 0x7996 && money &&
            (money == 0x200 || (!s_batter_ran && CPU.a[4] != rd32(BATTER))))
            feed(AE_STEAL, batting(), 0, 0, 0, 0);
        break;
    }
    case H_GAME_OVER: {               /* the season's losses: a league loss stays in the table; a World
                                         Series loss is game over, and the next game starts a new season */
        int me = rd8(LEAGUE_ME) % 6;
        feed(AE_GAME_END, -1, rd8(t + 0x44), rd8(t + 0x45), 0, bcd(rd8(WON_LOST + me * 2 + 1)));
        break;
    }
    default:
        break;
    }
}

/* ---- the rest ---- */

int achievements_args(int *argc, char **argv) {
    int on = 0, n = 1;
    for (int i = 1; i < *argc; i++) {
        if (!strcmp(argv[i], "--ach-log")) { s_log = 1; on = 1; continue; }
        if (!strcmp(argv[i], "--ach-log-pitches")) { s_log = 2; on = 1; continue; }
        if (!strcmp(argv[i], "--ach-log-flight")) { s_log = 3; on = 1; continue; }
        if (!strcmp(argv[i], "--ach-human") && i + 1 < *argc) { s_force = atoi(argv[++i]) ? 1 : 0; on = 1; continue; }
        if (!strcmp(argv[i], "--ach-store") && i + 1 < *argc) {
            snprintf(s_store_arg, sizeof(s_store_arg), "%s", argv[++i]);
            on = 1;
            continue;
        }
        argv[n++] = argv[i];
    }
    *argc = n;
    return on;
}

void achievements_init(const char *store, void (*toast)(const char *)) {
    static const uint32_t addrs[] = {
        H_NEW_GAME, H_RESTORED, H_GAME_OVER, H_PITCH, H_SIDE_OUT, H_BATTER, H_WALK, H_STRIKEOUT, H_PLAY_END,
        H_HBP, H_RESULT_ONCE, H_RESULT, H_RUNS, H_FIELD_MONEY, H_BAT_MONEY, H_BOUGHT, H_PENNANT, H_FLIGHT,
    };
    ach_init(&s_ach, earned, NULL);
    s_store = s_store_arg[0] ? s_store_arg : store;
    s_toast = toast;
    load();
    for (size_t i = 0; i < sizeof(addrs) / sizeof(addrs[0]); i++)
        if (!ng_add_code_hook(addrs[i], hook, NULL)) fprintf(stderr, "[achievements] cannot hook $%X\n", (unsigned)addrs[i]);
    launcher_start(ACH_CONSOLE, ACH_GAME, NULL);
}

void achievements_frame(long frame) {
    s_frame = frame;
    launcher_frame(frame);
    if (!s_ach.in_game) return;
    uint32_t t = task();
    if (!t) return;
    if (rd8(BASES) & BATTER_RUNS) s_batter_ran = 1;
    int a = rd8(t + 0x44), b = rd8(t + 0x45);
    if (a != s_score_a || b != s_score_b) {
        s_score_a = a; s_score_b = b;
        feed(AE_SCORE, -1, a, b, 0, 0);
    }
}

void achievements_end(void) { launcher_stop(); }

int achievements_unlocked(int id, long long *when) {
    if (id <= 0 || id >= ACH_END) return 0;
    if (when) *when = s_when[id];
    return s_ach.unlocked[id];
}

int achievements_count(void) { return ach_count(&s_ach); }

int achievements_points(int *total) {
    int got = 0, all = 0;
    for (int i = 1; i < ACH_END; i++) {
        all += ach_defs[i].points;
        if (s_ach.unlocked[i]) got += ach_defs[i].points;
    }
    if (total) *total = all;
    return got;
}

static void json_string(const char *s) {
    putchar('"');
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') putchar('\\');
        putchar(*s);
    }
    putchar('"');
}

void achievements_print_list(void) {
    printf("{\n  \"format\": 1,\n  \"game\": \"%s\",\n  \"source\": \"events\",\n  \"console\": \"%s\",\n"
           "  \"achievements\": [\n", ACH_GAME, ACH_CONSOLE);
    for (int i = 1; i < ACH_END; i++) {
        const ach_def_t *d = &ach_defs[i];
        printf("    {\"id\": %d, \"title\": ", d->id);
        json_string(d->title);
        printf(", \"description\": ");
        json_string(d->description);
        printf(", \"points\": %d", d->points);
        if (d->type) printf(", \"type\": \"%s\"", d->type);
        printf(", \"event\": \"%s\"", d->event);
        if (d->bonus) printf(", \"bonus\": true");
        printf("}%s\n", i + 1 < ACH_END ? "," : "");
    }
    printf("  ]\n}\n");
}
