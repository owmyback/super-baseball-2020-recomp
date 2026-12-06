/* achievements.h — our achievements: watching the game, the player's list, the launcher.
 *
 * The rules are in ach_logic.c. This side hooks the game's code (ng_add_code_hook) where it
 * records what happens on the field, reads its RAM once a frame, and turns both into the
 * rules' events; it keeps the unlocks in achievements.txt, reports them to RecompLauncher
 * (launcher.c) and shows the game's own pop-up when the launcher doesn't.
 *
 * Headless test options (taken out of argv by achievements_args):
 *   --ach-log          every event and unlock on stderr
 *   --ach-human SIDE   treat side 0 (visitors) or 1 (home) as the player's: demo games count
 *   --ach-store FILE   keep the unlocks in FILE (headless runs keep none otherwise)
 */
#pragma once
#include "ach_logic.h"

#define ACH_CONSOLE "ngcd"                       /* hello's "console" (the spec has no Neo Geo yet) */
#define ACH_GAME    "superbaseball2020recomp"    /* hello's "game" */

int  achievements_args(int *argc, char **argv);
/* Hooks the game; store: achievements.txt (NULL: none); toast: shows a message (NULL: none). */
void achievements_init(const char *store, void (*toast)(const char *msg));
void achievements_frame(long frame);              /* after each game frame */
void achievements_end(void);

int  achievements_unlocked(int id, long long *when);   /* when: Unix seconds, 0 if unknown */
int  achievements_count(void);
int  achievements_points(int *total);             /* earned; total of the list */
void achievements_print_list(void);               /* the launcher's list (achievements/sb2020.json) */
