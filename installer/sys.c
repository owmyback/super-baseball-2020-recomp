/* sys.c - the system layer (see sys.h): POSIX, then Windows. */
#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include "sys.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

/* ---- shared ---- */

static int is_sep(char c) {
#ifdef _WIN32
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

int sys_mkdirs(const char *path) {
    char p[4096];
    size_t n = strlen(path);
    if (!n || n >= sizeof(p)) return -1;
    memcpy(p, path, n + 1);
    for (size_t i = 1; i <= n; i++) {
        if (i < n && !is_sep(p[i])) continue;
        char c = p[i];
        p[i] = 0;
#ifdef _WIN32
        if (!(i == 2 && p[1] == ':')) CreateDirectoryA(p, NULL);
#else
        mkdir(p, 0755);
#endif
        p[i] = c;
    }
    return sys_exists(path) ? 0 : -1;
}

char *sys_read(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 1 << 16, n = 0;
    char *buf = (char *)malloc(cap + 1);
    for (;;) {
        if (n == cap) { cap *= 2; buf = (char *)realloc(buf, cap + 1); }
        size_t got = fread(buf + n, 1, cap - n, f);
        if (!got) break;
        n += got;
    }
    int bad = ferror(f);
    fclose(f);
    if (bad) { free(buf); return NULL; }
    buf[n] = 0;
    if (size) *size = n;
    return buf;
}

int sys_write(const char *path, const void *data, size_t n) {
    char tmp[4200];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;
    int bad = fwrite(data, 1, n, f) != n;
    bad |= fclose(f) != 0;
    if (bad) { sys_remove(tmp); return -1; }
    return sys_rename(tmp, path);
}

static int copy_file(const char *src, const char *dst,
                     void (*progress)(long long, long long, void *), void *user) {
    long long total = sys_file_size(src), done = 0, shown = 0;
    FILE *in = fopen(src, "rb");
    if (!in) return -1;
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return -1; }
    static char buf[1 << 20];
    int bad = 0;
    size_t got;
    while ((got = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, got, out) != got) { bad = 1; break; }
        done += (long long)got;
        if (progress && done - shown >= (16 << 20)) { progress(done, total, user); shown = done; }
    }
    bad |= ferror(in);
    fclose(in);
    bad |= fclose(out) != 0;
    if (bad) { sys_remove(dst); return -1; }
    if (progress) progress(done, total, user);
    return 0;
}

int sys_link_or_copy(const char *src, const char *dst,
                     void (*progress)(long long, long long, void *), void *user) {
    sys_remove(dst);
#ifdef _WIN32
    if (CreateHardLinkA(dst, src, NULL)) {
#else
    if (link(src, dst) == 0) {
#endif
        if (progress) { long long s = sys_file_size(dst); progress(s, s, user); }
        return 0;
    }
    return copy_file(src, dst, progress, user);
}

typedef struct { int failed; } tree_t;

static void remove_entry(const char *dir, const char *name, int is_dir, void *user) {
    char p[4200];
    snprintf(p, sizeof(p), "%s/%s", dir, name);
    if (is_dir) { if (sys_remove_tree(p)) ((tree_t *)user)->failed = 1; }
    else if (sys_remove(p)) ((tree_t *)user)->failed = 1;
}

int sys_remove_tree(const char *path) {
    if (!sys_exists(path)) return 0;
    if (sys_file_size(path) >= 0) return sys_remove(path);
    tree_t t = { 0 };
    sys_list(path, remove_entry, &t);
#ifdef _WIN32
    if (!RemoveDirectoryA(path)) t.failed = 1;
#else
    if (rmdir(path)) t.failed = 1;
#endif
    return t.failed ? -1 : 0;
}

#ifndef _WIN32
/* ======================================== POSIX ======================================== */

int sys_exists(const char *path) { struct stat st; return stat(path, &st) == 0; }

long long sys_file_size(const char *path) {
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode)) return -1;
    return (long long)st.st_size;
}

int sys_remove(const char *path) { return unlink(path) == 0 || errno == ENOENT ? 0 : -1; }

int sys_rename(const char *from, const char *to) { return rename(from, to) ? -1 : 0; }

int sys_list(const char *dir, void (*fn)(const char *, const char *, int, void *), void *user) {
    DIR *d = opendir(dir);
    if (!d) return -1;
    /* Names first, then the calls: fn may remove entries */
    char **names = NULL;
    int *dirs = NULL, n = 0, cap = 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[4200];
        snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
        struct stat st;
        if (lstat(p, &st)) continue;
        if (n == cap) {
            cap = cap ? cap * 2 : 64;
            names = (char **)realloc(names, sizeof(*names) * (size_t)cap);
            dirs = (int *)realloc(dirs, sizeof(*dirs) * (size_t)cap);
        }
        names[n] = strdup(e->d_name);
        dirs[n++] = S_ISDIR(st.st_mode);
    }
    closedir(d);
    for (int i = 0; i < n; i++) { fn(dir, names[i], dirs[i], user); free(names[i]); }
    free(names);
    free(dirs);
    return 0;
}

int sys_absolute(const char *path, char *out, size_t n) {
    if (path[0] == '/') { snprintf(out, n, "%s", path); return 0; }
    char cwd[4096];
    if (!getcwd(cwd, sizeof(cwd))) return -1;
    snprintf(out, n, "%s/%s", cwd, path);
    return 0;
}

int sys_self_path(char *out, size_t n) {
    ssize_t got = readlink("/proc/self/exe", out, n - 1);
    if (got <= 0) return -1;
    out[got] = 0;
    return 0;
}

void sys_data_home(char *out, size_t n) {
    const char *x = getenv("XDG_DATA_HOME"), *h = getenv("HOME");
    if (x && x[0] == '/') snprintf(out, n, "%s", x);        /* the spec ignores relative ones */
    else snprintf(out, n, "%s/.local/share", h && *h ? h : ".");
}

int sys_cpus(void) { long c = sysconf(_SC_NPROCESSORS_ONLN); return c > 0 ? (int)c : 1; }

void *sys_lock(const char *path, int wait) {
    int fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0) return NULL;
    if (flock(fd, LOCK_EX | (wait ? 0 : LOCK_NB))) { close(fd); return NULL; }
    return (void *)(intptr_t)(fd + 1);
}

void sys_unlock(void *lock) { if (lock) close((int)(intptr_t)lock - 1); }

struct sys_proc { pid_t pid; };

sys_proc_t *sys_start(const char *const *argv, const char *log) {
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    if (log) {
        posix_spawn_file_actions_addopen(&fa, 1, log, O_WRONLY | O_APPEND | O_CREAT, 0644);
        posix_spawn_file_actions_adddup2(&fa, 1, 2);
    }
    pid_t pid;
    int rc = posix_spawnp(&pid, argv[0], &fa, NULL, (char *const *)argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    if (rc) return NULL;
    sys_proc_t *p = (sys_proc_t *)malloc(sizeof(*p));
    p->pid = pid;
    return p;
}

int sys_wait_any(sys_proc_t **procs, int n, int *code) {
    int any = 0;
    for (int i = 0; i < n; i++) any |= procs[i] != NULL;
    if (!any) return -1;
    for (;;) {
        int st;
        pid_t pid = waitpid(-1, &st, 0);
        if (pid < 0) { if (errno == EINTR) continue; return -1; }
        for (int i = 0; i < n; i++) {
            if (!procs[i] || procs[i]->pid != pid) continue;
            *code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
            free(procs[i]);
            procs[i] = NULL;
            return i;
        }
    }
}

int sys_exec(const char *const *argv) {
    fflush(NULL);
    execv(argv[0], (char *const *)argv);
    return -1;
}

void sys_console(int open_new) { (void)open_new; }
void sys_console_close(void) {}

static int run_quiet(const char *const *argv) {
    sys_proc_t *p = sys_start(argv, "/dev/null");
    int code = -1;
    if (p) sys_wait_any(&p, 1, &code);
    return code;
}

void sys_message(const char *title, const char *text) {
    fprintf(stderr, "%s\n", text);
    if (isatty(2) || getenv("RECOMPLAUNCHER") || (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY"))) return;
    const char *kd[] = { "kdialog", "--title", title, "--msgbox", text, NULL };
    char t[2048];
    snprintf(t, sizeof(t), "--text=%s", text);
    const char *zen[] = { "zenity", "--info", "--no-markup", "--title", title, t, NULL };
    if (run_quiet(kd) != 0) run_quiet(zen);
}

#else
/* ======================================== Windows ======================================== */

int sys_exists(const char *path) { return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES; }

long long sys_file_size(const char *path) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        return -1;
    return (long long)a.nFileSizeHigh << 32 | a.nFileSizeLow;
}

int sys_remove(const char *path) {
    if (DeleteFileA(path)) return 0;
    DWORD e = GetLastError();
    if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return 0;
    if (e == ERROR_ACCESS_DENIED) {                /* read-only */
        SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
        if (DeleteFileA(path)) return 0;
    }
    return -1;
}

int sys_rename(const char *from, const char *to) {
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) ? 0 : -1;
}

int sys_list(const char *dir, void (*fn)(const char *, const char *, int, void *), void *user) {
    char pattern[4200];
    snprintf(pattern, sizeof(pattern), "%s\\*", dir);
    WIN32_FIND_DATAA f;
    HANDLE h = FindFirstFileA(pattern, &f);
    if (h == INVALID_HANDLE_VALUE) return -1;
    char **names = NULL;
    int *dirs = NULL, n = 0, cap = 0;
    do {
        if (!strcmp(f.cFileName, ".") || !strcmp(f.cFileName, "..")) continue;
        if (n == cap) {
            cap = cap ? cap * 2 : 64;
            names = (char **)realloc(names, sizeof(*names) * (size_t)cap);
            dirs = (int *)realloc(dirs, sizeof(*dirs) * (size_t)cap);
        }
        names[n] = _strdup(f.cFileName);
        /* A junction is removed as itself, never followed */
        dirs[n++] = (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT);
    } while (FindNextFileA(h, &f));
    FindClose(h);
    for (int i = 0; i < n; i++) { fn(dir, names[i], dirs[i], user); free(names[i]); }
    free(names);
    free(dirs);
    return 0;
}

int sys_absolute(const char *path, char *out, size_t n) {
    DWORD got = GetFullPathNameA(path, (DWORD)n, out, NULL);
    return got && got < n ? 0 : -1;
}

int sys_self_path(char *out, size_t n) {
    DWORD got = GetModuleFileNameA(NULL, out, (DWORD)n);
    return got && got < n ? 0 : -1;
}

void sys_data_home(char *out, size_t n) {
    const char *v = getenv("LOCALAPPDATA"), *h = getenv("USERPROFILE");
    if (v && *v) snprintf(out, n, "%s", v);
    else snprintf(out, n, "%s\\AppData\\Local", h && *h ? h : ".");
}

int sys_cpus(void) {
    DWORD c = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    return c ? (int)c : 1;
}

void *sys_lock(const char *path, int wait) {
    for (;;) {
        HANDLE h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) return h;
        if (!wait || GetLastError() != ERROR_SHARING_VIOLATION) return NULL;
        Sleep(500);
    }
}

void sys_unlock(void *lock) { if (lock) CloseHandle((HANDLE)lock); }

/* A command line that the program's C runtime splits back into argv exactly */
static char *command_line(const char *const *argv) {
    size_t cap = 1;
    for (int i = 0; argv[i]; i++) cap += 2 * strlen(argv[i]) + 3;
    char *s = (char *)malloc(cap), *o = s;
    for (int i = 0; argv[i]; i++) {
        const char *a = argv[i];
        if (i) *o++ = ' ';
        if (*a && !strpbrk(a, " \t\n\v\"")) { strcpy(o, a); o += strlen(a); continue; }
        *o++ = '"';
        for (;;) {
            size_t slashes = 0;
            while (*a == '\\') { a++; slashes++; }
            if (!*a) { while (slashes--) { *o++ = '\\'; *o++ = '\\'; } break; }
            if (*a == '"') { for (size_t k = 0; k < 2 * slashes + 1; k++) *o++ = '\\'; }
            else { while (slashes--) *o++ = '\\'; }
            *o++ = *a++;
        }
        *o++ = '"';
    }
    *o = 0;
    return s;
}

/* The job every program started here goes in: closed with this program (the launcher stopping
 * it, say), it takes them along */
static HANDLE job(void) {
    static HANDLE j;
    if (!j) {
        j = CreateJobObjectA(NULL, NULL);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
        memset(&li, 0, sizeof(li));
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (j) SetInformationJobObject(j, JobObjectExtendedLimitInformation, &li, sizeof(li));
    }
    return j;
}

static HANDLE start(const char *const *argv, HANDLE in, HANDLE out, HANDLE err, DWORD flags) {
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in;
    si.hStdOutput = out;
    si.hStdError = err;
    char *cl = command_line(argv);
    /* A path to the program, or (no folder in it) a name CreateProcess finds on PATH */
    const char *app = strpbrk(argv[0], "\\/") ? argv[0] : NULL;
    BOOL ok = CreateProcessA(app, cl, NULL, NULL, TRUE, flags | CREATE_SUSPENDED, NULL, NULL, &si, &pi);
    free(cl);
    if (!ok) return NULL;
    if (job()) AssignProcessToJobObject(job(), pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

struct sys_proc { HANDLE process; };

sys_proc_t *sys_start(const char *const *argv, const char *log) {
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE out = INVALID_HANDLE_VALUE;
    if (log) out = CreateFileA(log, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &sa,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    HANDLE nul = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    if (out == INVALID_HANDLE_VALUE) out = nul;
    HANDLE p = start(argv, nul, out, out, CREATE_NO_WINDOW);
    if (out != nul) CloseHandle(out);
    CloseHandle(nul);
    if (!p) return NULL;
    sys_proc_t *r = (sys_proc_t *)malloc(sizeof(*r));
    r->process = p;
    return r;
}

int sys_wait_any(sys_proc_t **procs, int n, int *code) {
    HANDLE h[MAXIMUM_WAIT_OBJECTS];
    int at[MAXIMUM_WAIT_OBJECTS], k = 0;
    for (int i = 0; i < n && k < MAXIMUM_WAIT_OBJECTS; i++)
        if (procs[i]) { h[k] = procs[i]->process; at[k++] = i; }
    if (!k) return -1;
    DWORD w = WaitForMultipleObjects((DWORD)k, h, FALSE, INFINITE);
    if (w >= WAIT_OBJECT_0 + (DWORD)k) return -1;
    int i = at[w - WAIT_OBJECT_0];
    DWORD c = (DWORD)-1;
    GetExitCodeProcess(procs[i]->process, &c);
    /* A crash ends a program with an NTSTATUS such as 0xC0000005 */
    *code = (c & 0xC0000000u) == 0xC0000000u ? -1 : (int)c;
    CloseHandle(procs[i]->process);
    free(procs[i]);
    procs[i] = NULL;
    return i;
}

int sys_exec(const char *const *argv) {
    fflush(NULL);
    HANDLE p = start(argv, GetStdHandle(STD_INPUT_HANDLE), GetStdHandle(STD_OUTPUT_HANDLE),
                     GetStdHandle(STD_ERROR_HANDLE), 0);
    if (!p) return -1;
    WaitForSingleObject(p, INFINITE);
    DWORD c = 1;
    GetExitCodeProcess(p, &c);
    CloseHandle(p);
    return (int)c;
}

static int s_own_console;

static int goes_somewhere(DWORD which) {
    HANDLE h = GetStdHandle(which);
    return h && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN;
}

void sys_console(int open_new) {
    if (goes_somewhere(STD_OUTPUT_HANDLE)) return;          /* a pipe or a file: RecompLauncher's, say */
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        /* nothing */
    } else if (open_new && AllocConsole()) {
        s_own_console = 1;
        SetConsoleTitleA("2020 Super Baseball");
        SetConsoleOutputCP(CP_UTF8);
    } else {
        return;
    }
    freopen("CONOUT$", "w", stdout);
    freopen("CONOUT$", "w", stderr);
}

void sys_console_close(void) {
    if (!s_own_console) return;
    fflush(NULL);
    freopen("NUL", "w", stdout);
    freopen("NUL", "w", stderr);
    FreeConsole();
    s_own_console = 0;
}

void sys_message(const char *title, const char *text) {
    fprintf(stderr, "%s\n", text);
    fflush(stderr);
    if (getenv("RECOMPLAUNCHER")) return;
    MessageBoxA(NULL, text, title, MB_OK | MB_ICONINFORMATION);
}
#endif
