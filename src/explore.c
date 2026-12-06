/*
 * explore.c — tools for mapping the game's RAM (headless runs only).
 *
 *   --ram-trace FROM:FILE   the 64 KB of work RAM ($100000-$10FFFF) after
 *                           every frame from FROM on, appended to FILE
 *   --bot SEED[:FROM]       a test player from frame FROM (default 0): presses
 *                           buttons at random, on top of any --input script
 *   --io-log FROM-TO        each frame's hardware accesses (outside RAM), summed
 *   --fix-dump FRAME        the fix layer's tile numbers on that frame
 *   --poke FRAME:ADDR=VAL   write a byte (hex address and value) after that frame
 *   --snap EVERY:FILE       every EVERY frames: the frame number (4 bytes, big-endian),
 *                           the work RAM (64 KB) and the fix map (40 x 32 words)
 *
 * The bot is not trying to play well: it is there to make things happen
 * (swings, pitches, throws, runners) so the RAM that follows them can be
 * found.
 */
#include "explore.h"
#include <neogeorecomp/bus.h>
#include <neogeorecomp/neogeo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *s_trace;
static long s_trace_from = -1;
static unsigned s_bot_seed;
static long s_bot_from = -1;
static long s_io_from = -1, s_io_to = -1;
static long s_fix_frame = -1;
static FILE *s_snap;
static struct { long frame; uint32_t addr; uint8_t val; } s_pokes[128];
static int s_npokes;
static long s_snap_every;

static unsigned rnd(void) {
    s_bot_seed = s_bot_seed * 1103515245u + 12345u;
    return (s_bot_seed >> 16) & 0x7FFF;
}

static void bot(long frame, ng_input_t *in, void *user) {
    (void)user;
    if (frame >= s_io_from && frame <= s_io_to) bus_log_begin();
    if (s_bot_from < 0 || frame < s_bot_from) return;
    /* a press now and then, held a few frames; a direction with some */
    static long until;
    static ng_input_t held;
    if (frame >= until) {
        memset(&held, 0, sizeof(held));
        unsigned r = rnd() % 100;
        if (r < 30) held.p1 |= NG_A;
        else if (r < 36) held.p1 |= NG_B;
        else if (r < 40) held.p1 |= NG_C;
        if (rnd() % 3 == 0) held.p1 |= (uint8_t[]){ NG_UP, NG_DOWN, NG_LEFT, NG_RIGHT }[rnd() % 4];
        until = frame + 4 + (long)(rnd() % 40);
        if (!held.p1) until = frame + 10 + (long)(rnd() % 50);
    }
    in->p1 |= held.p1;
    if (frame % 600 == 0) in->start1 = 1;      /* through any "press start" */
}

static int is_io(uint32_t a) {
    a &= 0xFFFFFF;
    return !(a < 0x200000) && !(a >= 0x400000 && a < 0x800000) && !(a >= 0x3C0000 && a < 0x3C0010);   /* not RAM, palette or VRAM */
}

static void fix_dump(void) {
    const ng_video_frame_t *f = ng_video_frame();
    for (int row = 2; row < 30; row++) {
        fprintf(stderr, "[fix] %2d ", row);
        for (int col = 0; col < 40; col++) {
            uint16_t t = f->vram[0x7000 + col * 32 + row];
            fprintf(stderr, "%03X%X ", t & 0xFFF, t >> 12);
        }
        fprintf(stderr, "\n");
    }
}

void explore_observe(long frame) {
    if (frame == s_fix_frame) fix_dump();
    for (int i = 0; i < s_npokes; i++)
        if (s_pokes[i].frame == frame) ng_w8(s_pokes[i].addr, s_pokes[i].val);
    if (s_snap && frame % s_snap_every == 0) {
        uint8_t hdr[4] = { (uint8_t)(frame >> 24), (uint8_t)(frame >> 16), (uint8_t)(frame >> 8), (uint8_t)frame };
        fwrite(hdr, 1, 4, s_snap);
        fwrite(bus_wram(), 1, 0x10000, s_snap);
        const ng_video_frame_t *f = ng_video_frame();
        for (int i = 0; i < 40 * 32; i++) {
            uint8_t w[2] = { (uint8_t)(f->vram[0x7000 + i] >> 8), (uint8_t)f->vram[0x7000 + i] };
            fwrite(w, 1, 2, s_snap);
        }
    }
    if (s_trace && frame >= s_trace_from) fwrite(bus_wram(), 1, 0x10000, s_trace);
    if (frame >= s_io_from && frame <= s_io_to) {
        const ng_bus_event_t *ev;
        size_t n = bus_log_end(&ev);
        /* each (address, direction, value) once, with a count */
        static struct { uint32_t addr, value; uint8_t write; int count; } seen[256];
        int ns = 0;
        for (size_t i = 0; i < n; i++) {
            if (!is_io(ev[i].addr)) continue;
            int k;
            for (k = 0; k < ns; k++)
                if (seen[k].addr == ev[i].addr && seen[k].value == ev[i].value && seen[k].write == ev[i].write) break;
            if (k == ns) {
                if (ns == 256) continue;
                seen[ns].addr = ev[i].addr; seen[ns].value = ev[i].value; seen[ns].write = ev[i].write; seen[ns].count = 0;
                ns++;
            }
            seen[k].count++;
        }
        fprintf(stderr, "[io] frame %ld:", frame);
        for (int k = 0; k < ns; k++)
            fprintf(stderr, " %c%06X=%X%s", seen[k].write ? 'W' : 'R', seen[k].addr, seen[k].value,
                    seen[k].count > 1 ? "" : "");
        fprintf(stderr, "\n");
    }
}

int explore_args(int *argc, char **argv) {
    int on = 0, n = 1;
    for (int i = 1; i < *argc; i++) {
        if (!strcmp(argv[i], "--ram-trace") && i + 1 < *argc && strchr(argv[i + 1], ':')) {
            s_trace_from = atol(argv[++i]);
            s_trace = fopen(strchr(argv[i], ':') + 1, "wb");
            if (!s_trace) fprintf(stderr, "error: cannot write %s\n", strchr(argv[i], ':') + 1);
            on = 1;
            continue;
        }
        if (!strcmp(argv[i], "--io-log") && i + 1 < *argc && strchr(argv[i + 1], '-')) {
            s_io_from = atol(argv[++i]);
            s_io_to = atol(strchr(argv[i], '-') + 1);
            ng_set_input_hook(bot, NULL);
            on = 1;
            continue;
        }
        if (!strcmp(argv[i], "--snap") && i + 1 < *argc && strchr(argv[i + 1], ':')) {
            s_snap_every = atol(argv[++i]);
            if (s_snap_every < 1) s_snap_every = 1;
            s_snap = fopen(strchr(argv[i], ':') + 1, "wb");
            on = 1;
            continue;
        }
        if (!strcmp(argv[i], "--poke") && i + 1 < *argc && s_npokes < 128) {
            char *e;
            s_pokes[s_npokes].frame = strtol(argv[++i], &e, 10);
            if (*e == ':') s_pokes[s_npokes].addr = (uint32_t)strtoul(e + 1, &e, 16);
            if (*e == '=') { s_pokes[s_npokes].val = (uint8_t)strtoul(e + 1, &e, 16); s_npokes++; }
            on = 1;
            continue;
        }
        if (!strcmp(argv[i], "--fix-dump") && i + 1 < *argc) {
            s_fix_frame = atol(argv[++i]);
            on = 1;
            continue;
        }
        if (!strcmp(argv[i], "--bot") && i + 1 < *argc) {
            s_bot_seed = (unsigned)atol(argv[++i]);
            const char *from = strchr(argv[i], ':');
            s_bot_from = from ? atol(from + 1) : 0;
            ng_set_input_hook(bot, NULL);
            on = 1;
            continue;
        }
        argv[n++] = argv[i];
    }
    *argc = n;
    return on;
}

void explore_end(void) {
    if (s_trace) fclose(s_trace);
    s_trace = NULL;
    if (s_snap) fclose(s_snap);
    s_snap = NULL;
}
