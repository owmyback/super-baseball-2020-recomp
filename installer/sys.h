/* What the program needs from the system: files and folders, processes, a lock, and on Windows a
 * console and a message box. Paths are UTF-8 everywhere: on Windows the program's manifest
 * (installer/app.manifest) makes UTF-8 the code page its file and process calls use. */
#pragma once
#include <stddef.h>

#ifdef _WIN32
#define SYS_EXE ".exe"
#else
#define SYS_EXE ""
#endif

/* ---- files and folders ---- */
int        sys_exists(const char *path);                /* a file or a folder */
long long  sys_file_size(const char *path);             /* -1: not a file */
int        sys_mkdirs(const char *path);                /* 0: it's there now */
int        sys_remove(const char *path);                /* a file; 0: gone */
int        sys_remove_tree(const char *path);           /* 0: gone, or never there */
int        sys_rename(const char *from, const char *to);/* replaces to; 0: done */
char      *sys_read(const char *path, size_t *size);    /* malloc'd, NUL after; NULL: can't */
int        sys_write(const char *path, const void *data, size_t n);  /* through path.tmp; 0: done */
/* src to dst: a hard link when both are on one drive, else a copy, with progress(done, total)
 * now and then. 0: done */
int        sys_link_or_copy(const char *src, const char *dst,
                            void (*progress)(long long done, long long total, void *user), void *user);
/* Each name in a folder (not . or ..); 0: read */
int        sys_list(const char *dir, void (*fn)(const char *dir, const char *name, int is_dir, void *user),
                    void *user);
int        sys_absolute(const char *path, char *out, size_t n);       /* 0: done */

/* ---- where things are ---- */
int        sys_self_path(char *out, size_t n);          /* this program; 0: found */
void       sys_data_home(char *out, size_t n);          /* ~/.local/share ($XDG_DATA_HOME), %LOCALAPPDATA% */
int        sys_cpus(void);

/* ---- a lock: a file held open while a build runs ---- */
void      *sys_lock(const char *path, int wait);        /* NULL: someone else has it (or wait failed) */
void       sys_unlock(void *lock);

/* ---- processes ---- */
typedef struct sys_proc sys_proc_t;
/* Starts argv[0] (a path, or a name on PATH) with argv; its output (stdout and stderr) goes to
 * the end of log. NULL: it couldn't start. */
sys_proc_t *sys_start(const char *const *argv, const char *log);
/* Waits for one of the n procs (NULL entries skipped) to end: returns its index and sets it to
 * NULL, with its exit code in *code (-1: it crashed or was killed). -1: none to wait for. */
int         sys_wait_any(sys_proc_t **procs, int n, int *code);
/* Runs the game in this program's place: POSIX execv (returns -1 only if it can't); Windows
 * runs it, waits, and returns its exit code (-1: it couldn't start). */
int         sys_exec(const char *const *argv);

/* ---- talking to the player ---- */
/* Windows: makes stdout/stderr reach a console when they don't go anywhere (started from a
 * terminal: that one; open_new: a new window, for a build). No-op elsewhere. */
void        sys_console(int open_new);
void        sys_console_close(void);                    /* the window sys_console opened, if any */
/* A message the player sees: a message box on Windows, kdialog or zenity on Linux when there's
 * no terminal; stderr too. */
void        sys_message(const char *title, const char *text);
