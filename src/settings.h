/* Where the player's files go, and settings.ini.
 *
 * Linux:   settings  $XDG_CONFIG_HOME/super-baseball-2020-recomp/settings.ini
 *          files     $XDG_DATA_HOME/super-baseball-2020-recomp/{saves,screenshots,logs}
 * Windows: both in   %LOCALAPPDATA%\super-baseball-2020-recomp
 * --user-dir DIR puts everything, settings.ini included, in DIR; so does RECOMPLAUNCHER_DATA
 * (RecompLauncher's data folder for the game) when there's no --user-dir.
 *
 * settings.ini is flat "key = value" lines, which RecompLauncher edits too:
 * lines this program doesn't know are kept as they are. */
#pragma once

void        paths_init(const char *user_dir);       /* NULL: the defaults above */
const char *paths_user(void);
const char *paths_saves(void);
const char *paths_screenshots(void);
const char *paths_logs(void);
const char *paths_settings(void);

void        settings_load(void);                    /* from paths_settings() */
const char *settings_get(const char *key, const char *def);
int         settings_get_int(const char *key, int def, int lo, int hi);
void        settings_set(const char *key, const char *value);
void        settings_set_int(const char *key, int value);
int         settings_save(void);                    /* 0 = written */
