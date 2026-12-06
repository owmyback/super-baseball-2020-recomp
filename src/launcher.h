/* launcher.h — RecompLauncher's Recomp Achievements channel (spec: RecompAchievements docs/SPEC.md,
 * version 1), the recomp's end, written from that description.
 *
 * The launcher starts the game with RL_SESSION set to a local socket (Linux) or a named pipe
 * (Windows); each side sends one JSON object per line. Started any other way there is no
 * RL_SESSION and nothing here does anything. The game only ever talks to the launcher that
 * started it, never to accounts or servers.
 *
 * Our achievements are an "events" list: the launcher has the titles (achievements/sb2020.json)
 * and the game sends the event names as they happen:
 *   hello        once, on connect; "memory": false (no console memory to run rules on)
 *   event        an achievement was earned: its event name
 *   save_loaded  the game restored a saved game (unlocks just after it aren't Ranked)
 *   quiet        from the launcher: it shows the toast, so the game's own stays away
 *
 * Everything is on the game's thread. */
#pragma once
#include <stddef.h>

int  launcher_start(const char *console, const char *game, const char *version);   /* 1: connected */
void launcher_event(const char *name, long frame);
void launcher_save_loaded(long frame);
void launcher_frame(long frame);         /* reads what the launcher sent; cheap when not connected */
int  launcher_connected(void);
int  launcher_quiet(void);               /* the launcher shows the toasts */
void launcher_stop(void);

/* The lines (without the newline), and the "t" of a line from the launcher ("" when none):
 * for tests. */
int  launcher_line_hello(char *out, size_t n, const char *console, const char *game, const char *version);
int  launcher_line_event(char *out, size_t n, const char *name, long frame);
void launcher_message_type(const char *line, size_t len, char *out, size_t n);
