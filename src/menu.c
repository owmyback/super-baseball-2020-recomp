/* menu.c — the menu, messages and the mouse's menu button (see menu.h). */
#include "menu.h"
#include "achievements.h"
#include "input.h"
#include "launcher.h"
#include "settings.h"
#include "window.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

enum { P_MAIN, P_DISPLAY, P_SOUND, P_CONTROLS1, P_CONTROLS2, P_ACHIEVEMENTS };
enum { K_ACTION, K_PAGE, K_CHOICE, K_SLIDER, K_BIND, K_ACH };
#define MAX_ITEMS 40
#define MAX_ROWS 13                             /* shown at once; longer pages scroll */

typedef struct {
    int kind, id;
    const char *label, *help;
    char value[160];
    char help_text[200];                        /* when help is built (achievements) */
    int on;                                     /* K_ACH: earned */
} item_t;

static int s_open, s_page, s_sel, s_top, s_capture, s_axis_x, s_axis_y;
static item_t s_items[MAX_ITEMS];
static int s_nitems;
static struct { char text[160]; uint64_t until; } s_toast[3];
static SDL_FRect s_button, s_rows[MAX_ITEMS], s_panel;
static float s_left_arrow[MAX_ITEMS], s_arrow_w;   /* where each row's "<" is */

/* ---- items ---- */

enum {
    I_RESUME = 1, I_DISPLAY, I_SOUND, I_CTRL1, I_CTRL2, I_QUIT, I_BACK,
    I_WINDOW, I_SHAPE, I_FILTER, I_INTEGER, I_PACING, I_VSYNC, I_MUSIC, I_EFFECTS, I_DEFAULTS,
    I_RESOLUTION, I_SHRINK, I_MOTION, I_LANGUAGE, I_ACHIEVEMENTS, I_POPUPS,
    I_BIND0 = 100, I_ACH0 = 200
};

static item_t *add(int kind, int id, const char *label, const char *help) {
    item_t *it = &s_items[s_nitems++];
    it->kind = kind; it->id = id; it->label = label; it->help = help; it->value[0] = 0; it->on = 0;
    return it;
}

static void build_achievements(void) {
    snprintf(add(K_CHOICE, I_POPUPS, "Pop-ups", launcher_quiet() ?
                 "A message when you earn one. RecompLauncher started the game, so it shows its own instead." :
                 "A message at the bottom of the screen when you earn one.")->value,
             160, "%s", settings_get_int("achievement_popups", 1, 0, 1) ? "On" : "Off");
    for (int id = 1; id < ACH_END; id++) {
        const ach_def_t *d = &ach_defs[id];
        long long when = 0;
        item_t *it = add(K_ACH, I_ACH0 + id, d->title, NULL);
        it->on = achievements_unlocked(id, &when);
        snprintf(it->value, sizeof(it->value), it->on ? "Earned %2d" : "%2d", d->points);
        char date[40] = "";
        if (it->on && when > 0) {
            time_t t = (time_t)when;
            struct tm *tm = localtime(&t);
            if (tm) strftime(date, sizeof(date), " Earned %Y-%m-%d.", tm);
        }
        snprintf(it->help_text, sizeof(it->help_text), "%s%s%s", d->description, d->bonus ? " (Bonus)" : "", date);
        it->help = it->help_text;
    }
    add(K_ACTION, I_BACK, "Back", "");
}

static void build(void) {
    video_config_t *c = window_config();
    static const char *const shape[] = { "4:3, like a TV", "Square pixels", "Stretch" };
    static const char *const filter[] = { "Sharp", "Smooth", "Pixels", "CRT", "Smooth edges" };
    static const char *const resolution[] = { "Auto", "Original", "2x", "3x", "4x" };
    s_nitems = 0;
    switch (s_page) {
    case P_MAIN:
        add(K_ACTION, I_RESUME, "Resume", "Back to the game.");
        add(K_PAGE, I_DISPLAY, "Display", "Window, picture shape and filter, motion, speed.");
        add(K_PAGE, I_SOUND, "Sound", "Music and effects volume.");
        add(K_PAGE, I_CTRL1, "Controls: Player 1", "Keys and pad buttons for player 1.");
        add(K_PAGE, I_CTRL2, "Controls: Player 2", "Pad buttons for player 2 (the second pad).");
        {
            static char help[160];
            int total, got = achievements_points(&total);
            snprintf(help, sizeof(help), "Earned: %d of %d, %d of %d points. Only games against the computer count.",
                     achievements_count(), ACH_END - 1, got, total);
            add(K_PAGE, I_ACHIEVEMENTS, "Achievements", help);
        }
        snprintf(add(K_CHOICE, I_LANGUAGE, "Language",
                     "The game's own text: English, as on overseas consoles, or the original Japanese. From the next screen.")->value,
                 160, "%s", c->language == LANG_JAPANESE ? "Japanese" : "English");
        add(K_ACTION, I_QUIT, "Quit Game", "Saves the settings and the memory card, and quits.");
        break;
    case P_DISPLAY:
        snprintf(add(K_CHOICE, I_WINDOW, "Window", "F11 or Alt+Enter switches while playing.")->value, 160, "%s",
                 c->fullscreen ? "Full screen" : "Windowed");
        snprintf(add(K_CHOICE, I_SHAPE, "Picture shape", "The game was made for 4:3 TVs; square pixels look narrower.")->value,
                 160, "%s", shape[c->aspect]);
        snprintf(add(K_CHOICE, I_RESOLUTION, "Resolution", c->resolution == RES_ORIGINAL ?
                     "The console's own 320x224 picture, drawn line by line as it was." :
                     "The picture drawn at 2x-4x (Auto: as your screen needs), so shrunk sprites keep detail.")->value,
                 160, "%s", resolution[c->resolution]);
        if (c->resolution != RES_ORIGINAL)
            snprintf(add(K_CHOICE, I_SHRINK, "Shrunk sprites", c->shrink == SHRINK_SMOOTH ?
                         "Scaled whole: distant players keep their detail." :
                         "As the hardware shrinks them, dropping lines and pixels.")->value,
                     160, "%s", c->shrink == SHRINK_SMOOTH ? "Smooth" : "Original");
        snprintf(add(K_CHOICE, I_FILTER, "Filter", c->filter == FILTER_CRT ? "Scanlines and soft edges, like a TV." :
                     c->filter == FILTER_EDGES ? "Rounds stair-stepped diagonals (Scale2x twice); draws at 1x first." :
                     "Sharp keeps pixel edges crisp at any size. Smooth blurs them; Pixels can shimmer.")->value,
                 160, "%s", filter[c->filter]);
        snprintf(add(K_CHOICE, I_INTEGER, "Integer scaling", "Only whole-number sizes: perfectly even pixels, smaller picture.")->value,
                 160, "%s", c->integer ? "On" : "Off");
        snprintf(add(K_CHOICE, I_MOTION, "Motion", window_motion_active() ?
                     "In-between frames at your display's rate. The picture is one game frame (17 ms) later." :
                     c->motion == MOTION_SMOOTH ? "Off here: needs Vsync, a 72 Hz+ display, and not Original or Smooth edges." :
                     "Only the game's own 59.19 frames a second.")->value,
                 160, "%s", c->motion == MOTION_SMOOTH ? "Smooth" : "Off");
        snprintf(add(K_CHOICE, I_PACING, "Speed", "Original keeps the Neo Geo's 59.19 Hz. Match display is 1.4% faster on 60 Hz screens, but smoother.")->value,
                 160, "%s", c->pacing ? "Match display" : "Original (59.19 Hz)");
        snprintf(add(K_CHOICE, I_VSYNC, "Sync", c->sync == SYNC_VRR ?
                     "For FreeSync/G-Sync displays: the screen refreshes with the game, at 59.19 Hz." :
                     c->sync == SYNC_OFF ? "Frames are timed, not matched to the screen: may tear." :
                     "Frames are matched to the screen's refresh: no tearing.")->value,
                 160, "%s", c->sync == SYNC_VRR ? "Variable refresh" : c->sync == SYNC_OFF ? "Off" : "Vsync");
        add(K_ACTION, I_BACK, "Back", "");
        break;
    case P_SOUND:
        snprintf(add(K_SLIDER, I_MUSIC, "Music", "The CD soundtrack.")->value, 160, "%d%%", c->music);
        snprintf(add(K_SLIDER, I_EFFECTS, "Effects", "Sound effects and voices.")->value, 160, "%d%%", c->effects);
        add(K_ACTION, I_BACK, "Back", "");
        break;
    case P_ACHIEVEMENTS:
        build_achievements();
        break;
    default: {
        int p = s_page - P_CONTROLS1;
        for (int a = 0; a < ACT_COUNT; a++) {
            item_t *it = add(K_BIND, I_BIND0 + a, input_action_name(a), "Add a key or button for this (up to 4), or clear them.");
            input_binding_text(p, a, it->value, sizeof(it->value));
        }
        add(K_ACTION, I_DEFAULTS, "Reset to defaults", "The original keys and buttons for this player.");
        add(K_ACTION, I_BACK, "Back", "");
        break;
    }
    }
    if (s_sel >= s_nitems) s_sel = s_nitems - 1;
    if (s_sel < 0) s_sel = 0;
}

/* ---- state ---- */

void menu_init(void) { s_open = 0; }
int menu_is_open(void) { return s_open; }

void menu_open(void) {
    s_open = 1; s_page = P_MAIN; s_sel = 0; s_top = 0; s_capture = 0;
    build();
}

static void close_menu(void) {
    s_open = 0; s_capture = 0;
    settings_save();
}

void menu_toast(const char *msg) {
    int i = 0;
    while (i < 3 && s_toast[i].until > SDL_GetTicksNS()) i++;
    if (i == 3) { memmove(&s_toast[0], &s_toast[1], 2 * sizeof(s_toast[0])); i = 2; }
    snprintf(s_toast[i].text, sizeof(s_toast[i].text), "%s", msg);
    s_toast[i].until = SDL_GetTicksNS() + 3000000000ull;
}

int menu_button_hit(float x, float y) {
    return s_button.w > 0 && x >= s_button.x && x < s_button.x + s_button.w && y >= s_button.y && y < s_button.y + s_button.h;
}

static void go(int page) { s_page = page; s_sel = 0; s_top = 0; build(); }

static void back(void) {
    if (s_page == P_MAIN) close_menu();
    else {
        int from = s_page;
        go(P_MAIN);
        s_sel = from == P_DISPLAY ? 1 : from == P_SOUND ? 2 : from == P_CONTROLS1 ? 3 : from == P_CONTROLS2 ? 4 : 5;
    }
}

/* dir: +1 next, -1 previous, 0 activate */
static void change(int dir) {
    if (s_sel < 0 || s_sel >= s_nitems) return;
    item_t *it = &s_items[s_sel];
    video_config_t *c = window_config();
    int step = dir ? dir : 1;
    switch (it->id) {
    case I_RESUME: if (!dir) close_menu(); return;
    case I_QUIT: if (!dir) { close_menu(); window_quit(); } return;
    case I_BACK: if (!dir) back(); return;
    case I_DISPLAY: if (!dir) go(P_DISPLAY); return;
    case I_SOUND: if (!dir) go(P_SOUND); return;
    case I_CTRL1: if (!dir) go(P_CONTROLS1); return;
    case I_CTRL2: if (!dir) go(P_CONTROLS2); return;
    case I_ACHIEVEMENTS: if (!dir) go(P_ACHIEVEMENTS); return;
    case I_POPUPS:
        settings_set_int("achievement_popups", !settings_get_int("achievement_popups", 1, 0, 1));
        settings_save();
        build();
        return;
    case I_DEFAULTS:
        if (!dir) { input_defaults(s_page - P_CONTROLS1); settings_save(); menu_toast("Controls reset"); build(); }
        return;
    case I_WINDOW: c->fullscreen = !c->fullscreen; break;
    case I_SHAPE: c->aspect = (c->aspect + step + ASPECT_COUNT) % ASPECT_COUNT; break;
    case I_FILTER: c->filter = (c->filter + step + FILTER_COUNT) % FILTER_COUNT; break;
    case I_RESOLUTION: c->resolution = (c->resolution + step + RES_COUNT) % RES_COUNT; break;
    case I_SHRINK: c->shrink = (c->shrink + step + SHRINK_COUNT) % SHRINK_COUNT; break;
    case I_MOTION: c->motion = (c->motion + step + MOTION_COUNT) % MOTION_COUNT; break;
    case I_LANGUAGE:
        c->language = (c->language + step + LANG_COUNT) % LANG_COUNT;
        ng_set_country(window_language_country(c->language));   /* the game reads it as it draws text */
        break;
    case I_INTEGER: c->integer = !c->integer; break;
    case I_PACING: c->pacing = (c->pacing + step + PACE_COUNT) % PACE_COUNT; break;
    case I_VSYNC: c->sync = (c->sync + step + SYNC_COUNT) % SYNC_COUNT; break;
    case I_MUSIC: case I_EFFECTS: {
        int *v = it->id == I_MUSIC ? &c->music : &c->effects;
        if (!dir) step = *v >= 100 ? -100 : 10;
        *v += step * (dir ? 10 : 1);
        if (*v < 0) *v = 0;
        if (*v > 100) *v = 100;
        break;
    }
    default:
        if (it->kind == K_BIND && !dir) s_capture = 1;
        return;
    }
    window_apply();
    build();
}

static void clear_binding(void) {
    if (s_page < P_CONTROLS1 || s_items[s_sel].kind != K_BIND) return;
    input_clear(s_page - P_CONTROLS1, s_items[s_sel].id - I_BIND0);
    settings_save();
    build();
}

static void move(int d) {
    if (s_nitems) s_sel = (s_sel + d + s_nitems) % s_nitems;
}

static int row_at(float x, float y) {
    for (int i = 0; i < s_nitems; i++)
        if (x >= s_rows[i].x && x < s_rows[i].x + s_rows[i].w && y >= s_rows[i].y && y < s_rows[i].y + s_rows[i].h) return i;
    return -1;
}

void menu_event(const SDL_Event *e) {
    if (s_capture) {
        char tok[64];
        int p = s_page - P_CONTROLS1;
        if ((e->type == SDL_EVENT_KEY_DOWN && e->key.scancode == SDL_SCANCODE_ESCAPE) ||
            e->type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
            (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e->gbutton.button == SDL_GAMEPAD_BUTTON_GUIDE)) {
            s_capture = 0;
            return;
        }
        if (input_capture(e, tok, sizeof(tok))) {
            input_bind(p, s_items[s_sel].id - I_BIND0, tok);
            settings_save();
            s_capture = 0;
            build();
        }
        return;
    }
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN:
        switch (e->key.scancode) {
        case SDL_SCANCODE_UP: move(-1); break;
        case SDL_SCANCODE_DOWN: move(1); break;
        case SDL_SCANCODE_LEFT: change(-1); break;
        case SDL_SCANCODE_RIGHT: change(1); break;
        case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: change(0); break;
        case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_BACKSPACE: if (!e->key.repeat) back(); break;
        case SDL_SCANCODE_DELETE: clear_binding(); break;
        default: break;
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        switch (e->gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: move(-1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: move(1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: change(-1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: change(1); break;
        case SDL_GAMEPAD_BUTTON_SOUTH: change(0); break;
        case SDL_GAMEPAD_BUTTON_EAST: back(); break;
        case SDL_GAMEPAD_BUTTON_WEST: clear_binding(); break;
        case SDL_GAMEPAD_BUTTON_START: case SDL_GAMEPAD_BUTTON_GUIDE: close_menu(); break;
        default: break;
        }
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
        int v = e->gaxis.value, d = v > 20000 ? 1 : v < -20000 ? -1 : 0;
        if (e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) { if (d && d != s_axis_y) move(d); s_axis_y = d; }
        if (e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) { if (d && d != s_axis_x) change(d); s_axis_x = d; }
        break;
    }
    case SDL_EVENT_MOUSE_MOTION: {
        int r = row_at(e->motion.x, e->motion.y);
        if (r >= 0) s_sel = r;
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        if (e->button.button == SDL_BUTTON_RIGHT) { back(); break; }
        if (e->button.button != SDL_BUTTON_LEFT) break;
        float x = e->button.x, y = e->button.y;
        int r = row_at(x, y);
        if (r < 0) {
            if (x < s_panel.x || x >= s_panel.x + s_panel.w || y < s_panel.y || y >= s_panel.y + s_panel.h) close_menu();
            break;
        }
        s_sel = r;
        item_t *it = &s_items[r];
        if (it->kind == K_CHOICE || it->kind == K_SLIDER) {
            /* "<" and the value's first half go back; the rest forward */
            float right = s_rows[r].x + s_rows[r].w;
            change(x >= s_left_arrow[r] - s_arrow_w && x < (s_left_arrow[r] + right) / 2 ? -1 : 1);
        } else {
            change(0);
        }
        break;
    }
    case SDL_EVENT_MOUSE_WHEEL:
        if (s_items[s_sel].kind == K_CHOICE || s_items[s_sel].kind == K_SLIDER) change(e->wheel.y > 0 ? 1 : -1);
        else move(e->wheel.y > 0 ? -1 : 1);
        break;
    default:
        break;
    }
}

/* ---- drawing (SDL's 8x8 debug font, scaled by whole steps) ---- */

static void fill(SDL_Renderer *r, SDL_FRect f, int cr, int cg, int cb, int ca) {
    SDL_SetRenderDrawColor(r, (Uint8)cr, (Uint8)cg, (Uint8)cb, (Uint8)ca);
    SDL_RenderFillRect(r, &f);
}

static void text(SDL_Renderer *r, float x, float y, float s, const char *t, int cr, int cg, int cb) {
    SDL_SetRenderScale(r, s, s);
    SDL_SetRenderDrawColor(r, (Uint8)cr, (Uint8)cg, (Uint8)cb, 255);
    SDL_RenderDebugText(r, x / s, y / s, t);
    SDL_SetRenderScale(r, 1, 1);
}

static void clip(char *t, int max) { if ((int)strlen(t) > max) { t[max - 3] = 0; strcat(t, "..."); } }

void menu_draw(SDL_Renderer *r, int w, int h, int show_button) {
    float s = (float)(h / 300 < (w - 20) / 440 ? h / 300 : (w - 20) / 440);
    if (s < 1) s = 1;
    float ch = 8 * s, line = 14 * s;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    s_button.w = 0;

    if (!s_open) {
        if (show_button) {
            s_button = (SDL_FRect){ ch, ch, ch * 8, line * 1.4f };
            fill(r, s_button, 20, 24, 60, 220);
            text(r, s_button.x + ch, s_button.y + (s_button.h - ch) / 2, s, "= Menu", 255, 255, 255);
        }
    } else {
        fill(r, (SDL_FRect){ 0, 0, (float)w, (float)h }, 0, 0, 0, 150);
        int cols = 52, pad_line = s_page == P_CONTROLS1 || s_page == P_CONTROLS2;
        /* the rows shown: all, or a window that follows the selection */
        int shown = s_nitems < MAX_ROWS ? s_nitems : MAX_ROWS;
        if (s_sel < s_top) s_top = s_sel;
        if (s_sel >= s_top + shown) s_top = s_sel - shown + 1;
        if (s_top > s_nitems - shown) s_top = s_nitems - shown;
        if (s_top < 0) s_top = 0;
        /* title 2 lines, the pad, the items, a gap, help 2 lines, a gap, the hints */
        float pw = cols * ch + 2 * ch, ph = (2 + pad_line + shown + 0.5f + 2 + 0.5f + 1) * line + ch * 0.5f;
        s_panel = (SDL_FRect){ (w - pw) / 2, (h - ph) / 2, pw, ph };
        fill(r, s_panel, 18, 22, 52, 240);
        fill(r, (SDL_FRect){ s_panel.x, s_panel.y, pw, line * 1.5f }, 40, 60, 140, 255);
        static const char *const titles[] = { "2020 Super Baseball", "Display", "Sound", "Controls: Player 1", "Controls: Player 2",
                                              "Achievements" };
        char title[96];
        if (s_page == P_ACHIEVEMENTS) {
            int total, got = achievements_points(&total);
            snprintf(title, sizeof(title), "Achievements: %d of %d, %d of %d points", achievements_count(), ACH_END - 1, got, total);
        } else {
            snprintf(title, sizeof(title), "%s", titles[s_page]);
        }
        text(r, s_panel.x + ch, s_panel.y + (line * 1.5f - ch) / 2, s, title, 255, 255, 255);
        float y = s_panel.y + line * 2;
        if (pad_line) {
            const char *pad = input_pad_name(s_page - P_CONTROLS1);
            char t[96];
            snprintf(t, sizeof(t), "Pad: %s", pad ? pad : "none connected");
            clip(t, cols);
            text(r, s_panel.x + ch, y, s, t, 160, 170, 200);
            y += line;
        }
        s_arrow_w = ch;
        for (int i = 0; i < s_nitems; i++) {
            s_rows[i] = (SDL_FRect){ 0, 0, 0, 0 };
            if (i < s_top || i >= s_top + shown) continue;
            item_t *it = &s_items[i];
            s_rows[i] = (SDL_FRect){ s_panel.x + ch / 2, y - (line - ch) / 2, pw - ch, line };
            if (i == s_sel) fill(r, s_rows[i], 60, 90, 180, 255);
            int dim = it->kind == K_ACH && !it->on && i != s_sel;
            text(r, s_panel.x + ch, y, s, it->label, dim ? 150 : 255, dim ? 160 : 255, dim ? 190 : 255);
            if ((i == s_top && s_top > 0) || (i == s_top + shown - 1 && i < s_nitems - 1))   /* more above, below */
                text(r, s_panel.x + pw - ch * 1.5f, y, s, i == s_top ? "^" : "v", 170, 180, 210);
            char v[200];
            if (it->kind == K_ACH) {
                snprintf(v, sizeof(v), "%s", it->value);
                float vx = s_panel.x + pw - ch * 3 - (float)strlen(v) * ch;
                text(r, vx, y, s, v, dim ? 150 : 255, dim ? 160 : 220, dim ? 190 : 120);
                s_left_arrow[i] = s_panel.x + pw;
                y += line;
                continue;
            }
            if (it->kind == K_CHOICE || it->kind == K_SLIDER) {
                snprintf(v, sizeof(v), "< %-8.150s >", it->value);
                if (strlen(it->value) > 8) snprintf(v, sizeof(v), "< %.150s >", it->value);
            } else if (it->kind == K_BIND) {
                snprintf(v, sizeof(v), "%s", s_capture && i == s_sel ? "press a key or button..." : it->value);
                clip(v, cols - 10);
            } else {
                v[0] = 0;
            }
            s_left_arrow[i] = s_panel.x + pw;
            if (v[0]) {
                float vx = s_panel.x + pw - ch - (float)strlen(v) * ch;
                text(r, vx, y, s, v, 255, 220, 120);
                s_left_arrow[i] = vx;
            }
            y += line;
        }
        /* help for the selected item, then the controls */
        char help[200];
        snprintf(help, sizeof(help), "%s", s_nitems ? s_items[s_sel].help : "");
        y += line * 0.5f;
        if (strlen(help) > (size_t)cols) {               /* two lines at a space */
            char *cut = help + cols;
            while (cut > help && *cut != ' ') cut--;
            if (cut > help) {
                *cut = 0;
                text(r, s_panel.x + ch, y, s, help, 170, 180, 210);
                y += line;
                char rest[200];
                snprintf(rest, sizeof(rest), "%s", cut + 1);
                clip(rest, cols);
                text(r, s_panel.x + ch, y, s, rest, 170, 180, 210);
            }
        } else {
            text(r, s_panel.x + ch, y, s, help, 170, 180, 210);
        }
        char hint[160];
        int binds = s_nitems && s_items[s_sel].kind == K_BIND, pad = input_last_was_pad();
        if (s_capture)
            snprintf(hint, sizeof(hint), pad ? "%s: cancel" : "Esc: cancel", input_button_label(SDL_GAMEPAD_BUTTON_GUIDE));
        else if (pad && binds)
            snprintf(hint, sizeof(hint), "%s: add   %s: clear   %s: back", input_button_label(SDL_GAMEPAD_BUTTON_SOUTH),
                     input_button_label(SDL_GAMEPAD_BUTTON_WEST), input_button_label(SDL_GAMEPAD_BUTTON_EAST));
        else if (pad)
            snprintf(hint, sizeof(hint), "%s: select   %s: back", input_button_label(SDL_GAMEPAD_BUTTON_SOUTH),
                     input_button_label(SDL_GAMEPAD_BUTTON_EAST));
        else if (binds)
            snprintf(hint, sizeof(hint), "Enter: add   Delete: clear   Esc: back");
        else
            snprintf(hint, sizeof(hint), "Enter: select   Esc: back   Mouse: click");
        text(r, s_panel.x + ch, s_panel.y + ph - line, s, hint, 140, 150, 180);
    }

    /* messages, bottom left */
    float ty = h - ch * 2;
    uint64_t now = SDL_GetTicksNS();
    for (int i = 2; i >= 0; i--) {
        if (s_toast[i].until <= now) continue;
        float tw = (float)strlen(s_toast[i].text) * ch + 2 * ch;
        fill(r, (SDL_FRect){ ch, ty - ch * 0.5f, tw, ch * 2 }, 20, 24, 60, 220);
        text(r, ch * 2, ty, s, s_toast[i].text, 255, 255, 255);
        ty -= ch * 2.5f;
    }
}
