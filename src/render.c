/*
 * render.c — the Neo Geo picture from a whole frame's state (see render.h).
 *
 * The rules are the LSPC's, as in neogeorecomp's scanline renderer: 381
 * sprites, later ones over earlier ones, at most 96 on a line (counted
 * before the off-screen test); a sticky sprite continues the previous one
 * (same Y, height and vertical shrink, X advanced by its width); Y and X
 * wrap at 512; heights over 32 repeat the shrunk sprite down the screen.
 * The fix layer goes over the sprites; colour $FFF is the backdrop.
 *
 * Each output row belongs to one game line (row / scale), so the per-line
 * sprite limit applies as on the hardware. The rows are split into bands,
 * one per worker thread, each drawing every sprite clipped to its band.
 *
 * CRT: each game line's rows are lit like a beam crossing it, brightest in
 * the middle, and a bright line's beam is wider (so dark lines show more
 * gap); a 1-2-1 blur along the row softens pixel edges. Done per band, on
 * the same threads.
 */
#include "render.h"
#include <SDL3/SDL.h>
#include <string.h>

#define W 320
#define H 224
#define FIRST_LINE 16
#define MAX_BANDS 16

typedef struct {
    int x, y, rows, zy, zx, n;       /* as in VRAM, chains resolved */
    int moved;                       /* placed by render_geom_t instead: */
    float xf, yf, wf, hf;
} sprite_t;

static struct {
    const ng_video_frame_t *f;
    ng_video_gfx_t gfx;
    sprite_t spr[381];
    int nspr;
    int scale, shrink, crt, pitch;
    /* CRT: [row in the game line][brightness / 16] -> gain * 256 */
    uint16_t beam[RENDER_MAX_SCALE][17];
    int beam_scale;
    uint32_t *out;
    /* true shrink: source pixel for each output column of a strip w = zx + 1 wide */
    uint8_t colmap[16][16 * RENDER_MAX_SCALE];
    int colmap_scale;
    /* a moved sprite: source pixel for each of w output columns, w = 1 .. 16 * scale */
    uint8_t colmap_w[16 * RENDER_MAX_SCALE + 1][16 * RENDER_MAX_SCALE];
    int colmap_w_ready;
} s;

static SDL_Thread *s_threads[8];
static int s_nthreads;
static SDL_Semaphore *s_go, *s_done;
static SDL_AtomicInt s_next_band, s_quit;
static int s_nbands;

/* ---- one band of output rows ---- */

static int on_line(int scanline, int y, int rows) {
    if (rows > 0x20) rows = 0x20;
    int max_y = (y + rows * 16 - 1) & 0x1FF;
    if (max_y >= y) return scanline >= y && scanline <= max_y;
    return scanline >= y || scanline <= max_y;
}

/* The tile (0-31) and row in it for a sprite line, shrunk as the hardware
 * does (sub < 0) or truly scaled (sub: the output row's centre, 0-1). */
static void source_line(const sprite_t *sp, int sprite_line, float sub, int *tile, int *row) {
    int invert = sprite_line & 0x100;
    int zy = sp->zy;
    if (sub < 0) {
        int zl = sprite_line & 0xFF;
        if (invert) zl ^= 0xFF;
        if (sp->rows > 0x20) {
            zl %= (zy + 1) << 1;
            if (zl > zy) { zl = ((zy + 1) << 1) - 1 - zl; invert = !invert; }
        }
        int yt = s.gfx.zoom_rom[(zy << 8) | zl];
        *tile = yt >> 4; *row = yt & 0x0F;
    } else {
        float zf = (float)(sprite_line & 0xFF) + sub;
        if (invert) zf = 256.0f - zf;
        if (sp->rows > 0x20) {
            float period = (float)((zy + 1) << 1);
            zf = SDL_fmodf(zf, period);
            if (zf >= (float)(zy + 1)) { zf = period - zf; invert = !invert; }
        }
        int line = zf < (float)(zy + 1) ? (int)(zf * 256.0f / (float)(zy + 1)) : 255;
        if (line > 255) line = 255;
        *tile = line >> 4; *row = line & 0x0F;
    }
    if (invert) { *row ^= 0x0F; *tile ^= 0x1F; }
}

static void draw_fix_lines(const ng_video_frame_t *f, int g0, int g1);
static void crt_lines(int g0, int g1);

/* The same for a moved sprite: its height step is h (zy + 1, fractional) */
static void source_line_f(const sprite_t *sp, int sprite_line, float sub, int *tile, int *row) {
    if (s.shrink == RENDER_SHRINK_ORIGINAL) { source_line(sp, sprite_line, -1.0f, tile, row); return; }
    int invert = sprite_line & 0x100;
    float h = sp->hf;
    float zf = (float)(sprite_line & 0xFF) + sub;
    if (invert) zf = 256.0f - zf;
    if (sp->rows > 0x20) {
        zf = SDL_fmodf(zf, 2.0f * h);
        if (zf >= h) { zf = 2.0f * h - zf; invert = !invert; }
    }
    int line = zf < h ? (int)(zf * 256.0f / h) : 255;
    if (line > 255) line = 255;
    if (line < 0) line = 0;
    *tile = line >> 4; *row = line & 0x0F;
    if (invert) { *row ^= 0x0F; *tile ^= 0x1F; }
}

/* One output row R of a moved sprite (anywhere on the row: fractional x, y, width). */
static void draw_moved_row(const sprite_t *sp, int R) {
    const ng_video_frame_t *f = s.f;
    const uint16_t *vram = f->vram;
    const int scale = s.scale, ow = W * scale, wrap = 512 * scale;
    float t = ((float)R + 0.5f) / (float)scale + (float)FIRST_LINE - sp->yf;
    t = SDL_fmodf(t, 512.0f);
    if (t < 0) t += 512.0f;
    int sprite_line = (int)t;
    int rows = sp->rows > 0x20 ? 0x20 : sp->rows;
    if (sprite_line >= rows * 16) return;
    int tile, trow;
    source_line_f(sp, sprite_line, t - (float)sprite_line, &tile, &trow);
    uint32_t tm = (uint32_t)(sp->n << 6) | (uint32_t)(tile << 1);
    uint16_t attr = vram[tm + 1];
    uint32_t code = vram[tm] | (((uint32_t)attr << 12) & 0xF0000u);
    if (attr & 0x0008) code = (code & ~7u) | (f->anim & 7);
    else if (attr & 0x0004) code = (code & ~3u) | (f->anim & 3);
    if (attr & 0x0002) trow ^= 0x0F;
    const uint8_t *gfx = s.gfx.spr + ((size_t)(code & s.gfx.spr_mask) << 8) + (trow << 4);
    const uint32_t *pal = f->pens + ((attr >> 8) << 4);
    int hflip = attr & 1;
    uint32_t *d = s.out + (size_t)R * s.pitch;
    int X = (int)SDL_floorf(sp->xf * (float)scale + 0.5f);
    X %= wrap;
    if (X < 0) X += wrap;
    if (s.shrink == RENDER_SHRINK_ORIGINAL) {
        const uint8_t *zx = s.gfx.zoom_x + sp->zx * 16;
        for (int i = 0; i < 16; i++) {
            if (!zx[i]) continue;
            int c = hflip ? gfx[15 - i] : gfx[i];
            for (int k = 0; k < scale; k++, X++) {
                if (X >= wrap) X -= wrap;
                if (c && X < ow) d[X] = pal[c];
            }
        }
        return;
    }
    int X1 = (int)SDL_floorf((sp->xf + sp->wf) * (float)scale + 0.5f);
    int wcols = X1 - (int)SDL_floorf(sp->xf * (float)scale + 0.5f);
    if (wcols < 1) return;
    if (wcols > 16 * scale) wcols = 16 * scale;
    const uint8_t *cm = s.colmap_w[wcols];
    for (int c = 0; c < wcols; c++, X++) {
        if (X >= wrap) X -= wrap;
        if (X >= ow) continue;
        int i = cm[c];
        int v = hflip ? gfx[15 - i] : gfx[i];
        if (v) d[X] = pal[v];
    }
}

/* game lines g0 to g1 - 1 */
static void draw_lines(int g0, int g1) {
    const int scale = s.scale, pitch = s.pitch;
    const ng_video_frame_t *f = s.f;
    const uint16_t *vram = f->vram;
    uint32_t backdrop = f->show_video ? f->pens[0xFFF] : 0xFF000000u;
    const int ow = W * scale;

    for (int r = g0 * scale; r < g1 * scale; r++) {
        uint32_t *row = s.out + (size_t)r * pitch;
        for (int i = 0; i < ow; i++) row[i] = backdrop;
    }
    if (!f->show_video) return;

    if (f->show_sprites) {
        uint8_t count[H];
        memset(count, 0, sizeof(count));
        const uint8_t *zxrom = s.gfx.zoom_x;
        for (int k = 0; k < s.nspr; k++) {
            const sprite_t *sp = &s.spr[k];
            int offscreen = sp->x >= 0x140 && sp->x <= 0x1F0;
            for (int gl = g0; gl < g1; gl++) {
                int scanline = gl + FIRST_LINE;
                if (sp->moved) {
                    /* counted at its nearest whole line; drawn row by row where it is */
                    int counted = on_line(scanline, sp->y, sp->rows);
                    if (counted && count[gl] >= 96) continue;
                    if (counted) count[gl]++;
                    else if (count[gl] >= 96) continue;
                    if (offscreen) continue;
                    for (int sub = 0; sub < scale; sub++) draw_moved_row(sp, gl * scale + sub);
                    continue;
                }
                if (!on_line(scanline, sp->y, sp->rows)) continue;
                if (count[gl] >= 96) continue;
                count[gl]++;
                if (offscreen) continue;
                int sprite_line = (scanline - sp->y) & 0x1FF;
                /* the original shrink draws the game line as blocks; the true one moves through it */
                int subs = s.shrink == RENDER_SHRINK_ORIGINAL ? 1 : scale;
                for (int sub = 0; sub < subs; sub++) {
                    int tile, trow;
                    source_line(sp, sprite_line, s.shrink == RENDER_SHRINK_ORIGINAL ? -1.0f : ((float)sub + 0.5f) / (float)scale,
                                &tile, &trow);
                    uint32_t tm = (uint32_t)(sp->n << 6) | (uint32_t)(tile << 1);
                    uint16_t attr = vram[tm + 1];
                    uint32_t code = vram[tm] | (((uint32_t)attr << 12) & 0xF0000u);
                    if (attr & 0x0008) code = (code & ~7u) | (f->anim & 7);
                    else if (attr & 0x0004) code = (code & ~3u) | (f->anim & 3);
                    if (attr & 0x0002) trow ^= 0x0F;
                    const uint8_t *gfx = s.gfx.spr + ((size_t)(code & s.gfx.spr_mask) << 8) + (trow << 4);
                    const uint32_t *pal = f->pens + ((attr >> 8) << 4);
                    int hflip = attr & 1;

                    if (s.shrink == RENDER_SHRINK_ORIGINAL) {
                        /* each kept pixel as a scale x scale block */
                        const uint8_t *zx = zxrom + sp->zx * 16;
                        int px = sp->x;
                        for (int i = 0; i < 16; i++) {
                            if (!zx[i]) continue;
                            int c = hflip ? gfx[15 - i] : gfx[i];
                            if (c && px < W) {
                                uint32_t col = pal[c];
                                for (int yy = 0; yy < scale; yy++) {
                                    uint32_t *d = s.out + (size_t)(gl * scale + yy) * pitch + px * scale;
                                    for (int xx = 0; xx < scale; xx++) d[xx] = col;
                                }
                            }
                            px = (px + 1) & 0x1FF;
                        }
                    } else {
                        uint32_t *d = s.out + (size_t)(gl * scale + sub) * pitch;
                        const uint8_t *cm = s.colmap[sp->zx];
                        int wcols = (sp->zx + 1) * scale, wrap = 512 * scale;
                        int X = sp->x * scale;
                        for (int c = 0; c < wcols; c++, X++) {
                            if (X >= wrap) X -= wrap;
                            if (X >= ow) continue;
                            int i = cm[c];
                            int v = hflip ? gfx[15 - i] : gfx[i];
                            if (v) d[X] = pal[v];
                        }
                    }
                }
            }
        }
    }

    if (f->show_fix) {
        draw_fix_lines(f, g0, g1);
    }
    if (s.crt) crt_lines(g0, g1);
}

static void draw_fix_lines(const ng_video_frame_t *f, int g0, int g1) {
    const int scale = s.scale, pitch = s.pitch;
    const uint16_t *vram = f->vram;
    {
        const uint8_t *gfx = s.gfx.fix;
        for (int gl = g0; gl < g1; gl++) {
            int scanline = gl + FIRST_LINE, map_row = scanline >> 3, y = scanline & 7;
            for (int col = 0; col < 40; col++) {
                uint16_t e = vram[0x7000 + (col << 5) + map_row];
                uint32_t code = e & 0x0FFF;
                if (code >= s.gfx.fix_tiles) continue;
                const uint8_t *px = gfx + code * 64 + y * 8;
                const uint32_t *pal = f->pens + ((e >> 12) << 4);
                for (int i = 0; i < 8; i++) {
                    if (!px[i]) continue;
                    uint32_t c = pal[px[i]];
                    for (int yy = 0; yy < scale; yy++) {
                        uint32_t *d = s.out + (size_t)(gl * scale + yy) * pitch + (col * 8 + i) * scale;
                        for (int xx = 0; xx < scale; xx++) d[xx] = c;
                    }
                }
            }
        }
    }
}

/* ---- CRT ---- */

static void make_beam(int scale) {
    for (int r = 0; r < scale; r++) {
        float d = ((float)r + 0.5f) / (float)scale - 0.5f;          /* -0.5 .. 0.5 across the line */
        for (int l = 0; l <= 16; l++) {
            float sigma = 0.28f + 0.22f * (float)l / 16.0f;          /* wider when bright */
            float w = SDL_expf(-(d * d) / (2.0f * sigma * sigma));
            s.beam[r][l] = (uint16_t)(w * 1.18f * 256.0f);
        }
    }
    s.beam_scale = scale;
}

static void crt_lines(int g0, int g1) {
    const int scale = s.scale, ow = W * scale;
    uint32_t tmp[W * RENDER_MAX_SCALE + 2];
    for (int r = g0 * scale; r < g1 * scale; r++) {
        uint32_t *row = s.out + (size_t)r * s.pitch;
        const uint16_t *beam = s.beam[r % scale];
        memcpy(tmp + 1, row, (size_t)ow * 4);
        tmp[0] = tmp[1]; tmp[ow + 1] = tmp[ow];
        for (int x = 0; x < ow; x++) {
            uint32_t a = tmp[x], b = tmp[x + 1], c = tmp[x + 2];
            int rr = (int)(((a >> 16) & 255) + 2 * ((b >> 16) & 255) + ((c >> 16) & 255)) >> 2;
            int gg = (int)(((a >> 8) & 255) + 2 * ((b >> 8) & 255) + ((c >> 8) & 255)) >> 2;
            int bb = (int)((a & 255) + 2 * (b & 255) + (c & 255)) >> 2;
            int luma = (rr * 77 + gg * 150 + bb * 29) >> 8;                 /* 0-255 */
            int g = beam[(luma + 8) >> 4];
            rr = (rr * g) >> 8; gg = (gg * g) >> 8; bb = (bb * g) >> 8;
            if (rr > 255) rr = 255;
            if (gg > 255) gg = 255;
            if (bb > 255) bb = 255;
            row[x] = 0xFF000000u | (uint32_t)rr << 16 | (uint32_t)gg << 8 | (uint32_t)bb;
        }
    }
}

/* ---- Scale2x ---- */

void render_scale2x(const uint32_t *src, int w, int h, int sp, uint32_t *dst, int dp) {
    for (int y = 0; y < h; y++) {
        const uint32_t *up = src + (size_t)(y > 0 ? y - 1 : y) * sp;
        const uint32_t *mid = src + (size_t)y * sp;
        const uint32_t *dn = src + (size_t)(y < h - 1 ? y + 1 : y) * sp;
        uint32_t *o0 = dst + (size_t)(2 * y) * dp, *o1 = o0 + dp;
        for (int x = 0; x < w; x++) {
            uint32_t b = up[x], d = mid[x > 0 ? x - 1 : x], e = mid[x], f = mid[x < w - 1 ? x + 1 : x], hh = dn[x];
            if (b != hh && d != f) {
                o0[2 * x]     = d == b ? d : e;
                o0[2 * x + 1] = b == f ? f : e;
                o1[2 * x]     = d == hh ? d : e;
                o1[2 * x + 1] = hh == f ? f : e;
            } else {
                o0[2 * x] = o0[2 * x + 1] = o1[2 * x] = o1[2 * x + 1] = e;
            }
        }
    }
}

/* ---- the frame ---- */

static void fb_lines(int g0, int g1);
static void (*s_job)(int g0, int g1);

static void work(void) {
    for (;;) {
        int b = SDL_AddAtomicInt(&s_next_band, 1);
        if (b >= s_nbands) return;
        s_job(b * H / s_nbands, (b + 1) * H / s_nbands);
    }
}

static int SDLCALL worker(void *unused) {
    (void)unused;
    for (;;) {
        SDL_WaitSemaphore(s_go);
        if (SDL_GetAtomicInt(&s_quit)) return 0;
        work();
        SDL_SignalSemaphore(s_done);
    }
}

void render_init(int threads) {
    if (threads <= 0) threads = SDL_GetNumLogicalCPUCores();
    if (threads > 8) threads = 8;
    s_go = SDL_CreateSemaphore(0);
    s_done = SDL_CreateSemaphore(0);
    s_nthreads = 0;
    for (int i = 0; i < threads - 1; i++) {           /* the caller is one of them */
        s_threads[i] = SDL_CreateThread(worker, "render", NULL);
        if (s_threads[i]) s_nthreads++;
    }
}

void render_shutdown(void) {
    SDL_SetAtomicInt(&s_quit, 1);
    for (int i = 0; i < s_nthreads; i++) SDL_SignalSemaphore(s_go);
    for (int i = 0; i < s_nthreads; i++) SDL_WaitThread(s_threads[i], NULL);
    s_nthreads = 0;
    SDL_DestroySemaphore(s_go);
    SDL_DestroySemaphore(s_done);
}

static void make_colmap(int scale) {
    for (int zx = 0; zx < 16; zx++) {
        int w = (zx + 1) * scale;
        for (int c = 0; c < w; c++) s.colmap[zx][c] = (uint8_t)(((2 * c + 1) * 16) / (2 * w));
    }
    s.colmap_scale = scale;
}

static void make_colmap_w(int scale) {
    for (int w = 1; w <= 16 * scale; w++)
        for (int c = 0; c < w; c++) s.colmap_w[w][c] = (uint8_t)(((2 * c + 1) * 16) / (2 * w));
    s.colmap_w_ready = scale;
}

static void prepare(const ng_video_frame_t *f, const render_geom_t *geom, const render_opts_t *o, uint32_t *out, int pitch) {
    int scale = o->scale < 1 ? 1 : o->scale > RENDER_MAX_SCALE ? RENDER_MAX_SCALE : o->scale;
    s.f = f; s.scale = scale; s.shrink = o->shrink; s.crt = o->crt; s.out = out; s.pitch = pitch;
    ng_video_gfx(&s.gfx);
    if (s.colmap_scale != scale) make_colmap(scale);
    if (s.crt && s.beam_scale != scale) make_beam(scale);

    /* the sprite list, chains resolved */
    int x = 0, y = 0, rows = 0, zy = 0, zx = 0;
    s.nspr = 0;
    for (int n = 0; n < 381; n++) {
        uint16_t ctl = f->vram[0x8200 + n];
        uint16_t zoom = f->vram[0x8000 + n];
        if (ctl & 0x40) {
            x = (x + zx + 1) & 0x1FF;
            zx = (zoom >> 8) & 0x0F;
        } else {
            y = 0x200 - (ctl >> 7);
            x = f->vram[0x8400 + n] >> 7;
            zy = zoom & 0xFF;
            zx = (zoom >> 8) & 0x0F;
            rows = ctl & 0x3F;
        }
        if (rows == 0) continue;
        sprite_t *sp = &s.spr[s.nspr++];
        sp->x = x; sp->y = y; sp->rows = rows; sp->zy = zy; sp->zx = zx; sp->n = n;
        sp->moved = 0;
        if (geom) {
            const render_geom_t *g = &geom[n];
            if (g->x != (float)x || g->y != (float)y || g->w != (float)(zx + 1) || g->h != (float)(zy + 1)) {
                sp->moved = 1;
                sp->xf = g->x; sp->yf = g->y; sp->wf = g->w; sp->hf = g->h < 1.0f ? 1.0f : g->h;
                /* where the hardware's rules (line limit, off-screen test) see it */
                sp->x = (int)SDL_floorf(g->x + 0.5f) & 0x1FF;
                sp->y = (int)SDL_floorf(g->y + 0.5f) & 0x1FF;
                if (s.colmap_w_ready != scale) make_colmap_w(scale);
            }
        }
    }
}

static const uint32_t *s_fb;

static void fb_lines(int g0, int g1) {
    const int scale = s.scale;
    for (int gl = g0; gl < g1; gl++) {
        const uint32_t *src = s_fb + gl * W;
        uint32_t *d0 = s.out + (size_t)(gl * scale) * s.pitch;
        for (int x = 0; x < W; x++)
            for (int k = 0; k < scale; k++) d0[x * scale + k] = src[x];
        for (int yy = 1; yy < scale; yy++) memcpy(d0 + (size_t)yy * s.pitch, d0, (size_t)W * scale * 4);
    }
    if (s.crt) crt_lines(g0, g1);
}

void render_lines(const ng_video_frame_t *f, int first, int count, const render_opts_t *o, uint32_t *out, int pitch) {
    prepare(f, NULL, o, out, pitch);
    draw_lines(first, first + count);
}

static void run_bands(void (*job)(int, int)) {
    s_job = job;
    /* bands of whole game lines, a few per thread so they even out */
    s_nbands = s_nthreads ? (s_nthreads + 1) * 2 : 1;
    if (s_nbands > MAX_BANDS) s_nbands = MAX_BANDS;
    SDL_SetAtomicInt(&s_next_band, 0);
    for (int i = 0; i < s_nthreads; i++) SDL_SignalSemaphore(s_go);
    work();
    for (int i = 0; i < s_nthreads; i++) SDL_WaitSemaphore(s_done);
}

void render_from_fb(const uint32_t *fb, const render_opts_t *o, uint32_t *out, int pitch) {
    s.scale = o->scale < 1 ? 1 : o->scale > RENDER_MAX_SCALE ? RENDER_MAX_SCALE : o->scale;
    s.crt = o->crt; s.out = out; s.pitch = pitch;
    if (s.crt && s.beam_scale != s.scale) make_beam(s.scale);
    s_fb = fb;
    run_bands(fb_lines);
}

void render_frame(const ng_video_frame_t *f, const render_opts_t *o, uint32_t *out, int pitch) {
    prepare(f, NULL, o, out, pitch);
    run_bands(draw_lines);
}

void render_frame_geom(const ng_video_frame_t *f, const render_geom_t *geom, const render_opts_t *o,
                       uint32_t *out, int pitch) {
    prepare(f, geom, o, out, pitch);
    run_bands(draw_lines);
}
