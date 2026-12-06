/*
 * log_file.c — the run's log in <user>/logs/sb2020.log.
 *
 * A run started from a launcher has no terminal, so stderr goes to the file
 * itself (the file is complete even if the program dies straight after),
 * and a thread copies each new line to wherever stderr went before: a
 * terminal or a pipe still sees everything. The two runs before stay as
 * sb2020.1.log and sb2020.2.log.
 */
#include "log_file.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#ifdef _WIN32
#include <io.h>
#define dup _dup
#define dup2 _dup2
#define read _read
#define write _write
#define close _close
#define open _open
#define O_FLAGS (_O_RDONLY | _O_BINARY)
#define STDERR_FD 2
#else
#include <unistd.h>
#define O_FLAGS O_RDONLY
#define STDERR_FD STDERR_FILENO
#endif

static int s_console = -1, s_reader = -1;
static SDL_Thread *s_thread;
static SDL_AtomicInt s_stop;
static SDL_Mutex *s_lock;

static void copy_new(void) {
    char buf[4096];
    SDL_LockMutex(s_lock);
    for (;;) {
        int n = (int)read(s_reader, buf, sizeof(buf));
        if (n <= 0) break;
        if (write(s_console, buf, (unsigned)n) < 0) break;
    }
    SDL_UnlockMutex(s_lock);
}

static int SDLCALL copier(void *unused) {
    (void)unused;
    while (!SDL_GetAtomicInt(&s_stop)) {
        copy_new();
        SDL_Delay(20);
    }
    return 0;
}

static void rotate(const char *dir) {
    char a[1200], b[1200];
    snprintf(a, sizeof(a), "%s/sb2020.2.log", dir);
    SDL_RemovePath(a);
    snprintf(b, sizeof(b), "%s/sb2020.1.log", dir);
    SDL_RenamePath(b, a);
    snprintf(a, sizeof(a), "%s/sb2020.log", dir);
    SDL_RenamePath(a, b);
}

const char *log_file_start(const char *dir) {
    static char path[1200];
    SDL_CreateDirectory(dir);
    rotate(dir);
    snprintf(path, sizeof(path), "%s/sb2020.log", dir);
    fflush(stderr);
    int console = dup(STDERR_FD);
    if (console < 0 || !freopen(path, "w", stderr)) {
        if (console >= 0) { dup2(console, STDERR_FD); close(console); }
        fprintf(stderr, "warning: cannot write the log %s\n", path);
        return NULL;
    }
    setvbuf(stderr, NULL, _IONBF, 0);
    s_reader = open(path, O_FLAGS);
    s_console = console;
    if (s_reader >= 0) {
        s_lock = SDL_CreateMutex();
        s_thread = SDL_CreateThread(copier, "log", NULL);
    }
    return path;
}

void log_file_stop(void) {
    if (s_console < 0) return;
    if (s_thread) {
        SDL_SetAtomicInt(&s_stop, 1);
        SDL_WaitThread(s_thread, NULL);
        s_thread = NULL;
    }
    if (s_reader >= 0) { copy_new(); close(s_reader); s_reader = -1; }
    if (s_lock) { SDL_DestroyMutex(s_lock); s_lock = NULL; }
}
