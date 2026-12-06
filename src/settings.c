/* settings.c — the player's folders and settings.ini (see settings.h). */
#include "settings.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define APP_DIR "super-baseball-2020-recomp"

static char s_user[1024], s_saves[1100], s_shots[1100], s_logs[1100], s_settings[1100];

static void base_dir(char *out, size_t n, const char *xdg, const char *fallback) {
#ifdef _WIN32
    (void)xdg; (void)fallback;
    const char *v = getenv("LOCALAPPDATA");
    if (v && *v) { snprintf(out, n, "%s\\" APP_DIR, v); return; }
    const char *h = getenv("USERPROFILE");
    snprintf(out, n, "%s\\AppData\\Local\\" APP_DIR, h && *h ? h : ".");
#else
    const char *v = getenv(xdg);
    if (v && v[0] == '/') { snprintf(out, n, "%s/" APP_DIR, v); return; }   /* the spec ignores relative ones */
    const char *h = getenv("HOME");
    snprintf(out, n, "%s/%s/" APP_DIR, h && *h ? h : ".", fallback);
#endif
}

void paths_init(const char *user_dir) {
    char config[1024];
    /* RecompLauncher's data folder for the game ({data}): everything goes there, as --user-dir */
    const char *launcher = getenv("RECOMPLAUNCHER_DATA");
    if (!user_dir && launcher && *launcher) user_dir = launcher;
    if (user_dir) {
        snprintf(s_user, sizeof(s_user), "%s", user_dir);
        snprintf(config, sizeof(config), "%s", user_dir);
    } else {
        base_dir(s_user, sizeof(s_user), "XDG_DATA_HOME", ".local/share");
        base_dir(config, sizeof(config), "XDG_CONFIG_HOME", ".config");
    }
    snprintf(s_saves, sizeof(s_saves), "%s/saves", s_user);
    snprintf(s_shots, sizeof(s_shots), "%s/screenshots", s_user);
    snprintf(s_logs, sizeof(s_logs), "%s/logs", s_user);
    snprintf(s_settings, sizeof(s_settings), "%s/settings.ini", config);
    SDL_CreateDirectory(s_saves);
    SDL_CreateDirectory(config);
}

const char *paths_user(void) { return s_user; }
const char *paths_saves(void) { return s_saves; }
const char *paths_screenshots(void) { return s_shots; }
const char *paths_logs(void) { return s_logs; }
const char *paths_settings(void) { return s_settings; }

/* ---- settings.ini ---- */

typedef struct { char *line; char *key; char *value; } entry_t;   /* key NULL: kept as is */
static entry_t *s_e;
static int s_n, s_cap, s_dirty;

static char *dup_range(const char *a, const char *b) {
    while (a < b && (*a == ' ' || *a == '\t')) a++;
    while (b > a && (b[-1] == ' ' || b[-1] == '\t' || b[-1] == '\r' || b[-1] == '\n')) b--;
    char *s = (char *)malloc((size_t)(b - a) + 1);
    memcpy(s, a, (size_t)(b - a));
    s[b - a] = 0;
    return s;
}

static entry_t *add(void) {
    if (s_n == s_cap) {
        s_cap = s_cap ? s_cap * 2 : 64;
        s_e = (entry_t *)realloc(s_e, (size_t)s_cap * sizeof(entry_t));
    }
    entry_t *e = &s_e[s_n++];
    memset(e, 0, sizeof(*e));
    return e;
}

void settings_load(void) {
    FILE *f = fopen(s_settings, "r");
    if (!f) return;
    char buf[2048];
    while (fgets(buf, sizeof(buf), f)) {
        entry_t *e = add();
        char *eq = strchr(buf, '=');
        const char *p = buf;
        while (*p == ' ' || *p == '\t') p++;
        if (eq && *p != '#' && *p != ';' && *p != '[') {
            e->key = dup_range(buf, eq);
            e->value = dup_range(eq + 1, buf + strlen(buf));
        } else {
            e->line = dup_range(buf, buf + strlen(buf));
        }
    }
    fclose(f);
}

static entry_t *find(const char *key) {
    for (int i = 0; i < s_n; i++)
        if (s_e[i].key && !strcmp(s_e[i].key, key)) return &s_e[i];
    return NULL;
}

const char *settings_get(const char *key, const char *def) {
    entry_t *e = find(key);
    return e && e->value[0] ? e->value : def;
}

int settings_get_int(const char *key, int def, int lo, int hi) {
    const char *v = settings_get(key, NULL);
    if (!v) return def;
    char *end;
    long n = strtol(v, &end, 10);
    if (end == v) return def;
    return n < lo ? lo : n > hi ? hi : (int)n;
}

void settings_set(const char *key, const char *value) {
    entry_t *e = find(key);
    if (e && !strcmp(e->value, value)) return;
    if (!e) { e = add(); e->key = dup_range(key, key + strlen(key)); }
    else free(e->value);
    e->value = dup_range(value, value + strlen(value));
    s_dirty = 1;
}

void settings_set_int(const char *key, int value) {
    char b[32];
    snprintf(b, sizeof(b), "%d", value);
    settings_set(key, b);
}

/* Written to a temporary file, then renamed over the old one. */
int settings_save(void) {
    if (!s_dirty) return 0;
    char tmp[1200];
    snprintf(tmp, sizeof(tmp), "%s.new", s_settings);
    FILE *f = fopen(tmp, "w");
    if (!f) { fprintf(stderr, "[settings] cannot write %s\n", tmp); return -1; }
    for (int i = 0; i < s_n; i++) {
        if (s_e[i].key) fprintf(f, "%s = %s\n", s_e[i].key, s_e[i].value);
        else fprintf(f, "%s\n", s_e[i].line);
    }
    if (fclose(f) || !SDL_RenamePath(tmp, s_settings)) {
        fprintf(stderr, "[settings] cannot replace %s\n", s_settings);
        return -1;
    }
    s_dirty = 0;
    return 0;
}
