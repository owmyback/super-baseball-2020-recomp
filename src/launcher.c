/* launcher.c — the Recomp Achievements channel to RecompLauncher (see launcher.h).
 *
 * The launcher's end is a local stream socket (Linux) or a named pipe in byte mode (Windows),
 * named by RL_SESSION. The game sends a few short lines over a whole session, so the writes are
 * plain blocking ones, with a one-second limit on Linux: a launcher that stops reading costs one
 * second, once, and the connection is closed. Reads never wait. A connection that breaks is
 * closed and not opened again: the game plays on, and its own list (achievements.txt) still
 * has every unlock. */
#include "launcher.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <errno.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>
#endif

#define CHANNEL_VERSION 1

static int s_open, s_quiet;
static char s_pending[4096];
static size_t s_npending;
static int s_overlong;

/* ---- the lines ---- */

/* A JSON string's contents: quotes, backslashes and control characters escaped */
static size_t escape(char *out, size_t n, const char *s) {
    size_t k = 0;
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        char e[8];
        if (c == '"') strcpy(e, "\\\"");
        else if (c == '\\') strcpy(e, "\\\\");
        else if (c == '\n') strcpy(e, "\\n");
        else if (c < 0x20) snprintf(e, sizeof(e), "\\u%04x", c);
        else { e[0] = (char)c; e[1] = 0; }
        size_t l = strlen(e);
        if (k + l < n) memcpy(out + k, e, l);
        k += l;
    }
    if (n) out[k < n ? k : n - 1] = 0;
    return k;
}

int launcher_line_hello(char *out, size_t n, const char *console, const char *game, const char *version) {
    char c[64], g[96], v[64];
    escape(c, sizeof(c), console);
    escape(g, sizeof(g), game ? game : "");
    escape(v, sizeof(v), version ? version : "");
    return snprintf(out, n, "{\"t\":\"hello\",\"sdk\":%d,\"console\":\"%s\",\"memory\":false%s%s%s%s%s%s}",
                    CHANNEL_VERSION, c, game ? ",\"game\":\"" : "", game ? g : "", game ? "\"" : "",
                    version ? ",\"version\":\"" : "", version ? v : "", version ? "\"" : "");
}

int launcher_line_event(char *out, size_t n, const char *name, long frame) {
    char e[128];
    escape(e, sizeof(e), name);
    return snprintf(out, n, "{\"t\":\"event\",\"name\":\"%s\",\"frame\":%ld}", e, frame);
}

/* The string value of the key "t" in the line's own object (not in one inside it) */
void launcher_message_type(const char *line, size_t len, char *out, size_t n) {
    size_t i = 0;
    int depth = 0;
    char key[16];
    out[0] = 0;
    while (i < len && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) i++;
    if (i >= len || line[i] != '{') return;
    while (i < len) {
        char c = line[i];
        if (c == '"') {
            size_t k = 0;
            for (i++; i < len && line[i] != '"'; i++) {
                if (line[i] == '\\' && ++i >= len) return;
                if (k + 1 < sizeof(key)) key[k++] = line[i];
            }
            if (i >= len) return;
            key[k] = 0;
            i++;
            while (i < len && (line[i] == ' ' || line[i] == '\t')) i++;
            if (depth != 1 || i >= len || line[i] != ':') continue;     /* a value, or a key further in */
            i++;
            while (i < len && (line[i] == ' ' || line[i] == '\t')) i++;
            if (strcmp(key, "t")) continue;
            if (i >= len || line[i] != '"') return;
            size_t m = 0;
            for (i++; i < len && line[i] != '"'; i++) {
                if (line[i] == '\\' && ++i >= len) { out[0] = 0; return; }
                if (m + 1 < n) out[m++] = line[i];
            }
            out[i < len ? m : 0] = 0;
            return;
        }
        if (c == '{' || c == '[') depth++;
        else if (c == '}' || c == ']') depth--;
        i++;
    }
}

/* ---- the connection ---- */

#ifdef _WIN32
static HANDLE s_conn = INVALID_HANDLE_VALUE;

static int open_conn(const char *session, char *why, size_t n) {
    char path[512];
    if (!strncmp(session, "\\\\.\\pipe\\", 9)) snprintf(path, sizeof(path), "%s", session);
    else snprintf(path, sizeof(path), "\\\\.\\pipe\\%s", session);
    /* the launcher keeps a spare instance: while it brings it up, "busy" and a short wait */
    for (int attempt = 0; attempt < 4; attempt++) {
        s_conn = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (s_conn != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_PIPE_BUSY || !WaitNamedPipeA(path, 1000)) break;
    }
    if (s_conn == INVALID_HANDLE_VALUE) { snprintf(why, n, "error %lu", (unsigned long)GetLastError()); return 0; }
    DWORD mode = PIPE_READMODE_BYTE;
    SetNamedPipeHandleState(s_conn, &mode, NULL, NULL);
    return 1;
}

static void close_conn(void) {
    if (s_conn != INVALID_HANDLE_VALUE) CloseHandle(s_conn);
    s_conn = INVALID_HANDLE_VALUE;
}

static int write_all(const char *p, size_t n) {
    while (n) {
        DWORD wrote = 0;
        if (!WriteFile(s_conn, p, (DWORD)(n > 65536 ? 65536 : n), &wrote, NULL) || !wrote) return 0;
        p += wrote; n -= wrote;
    }
    return 1;
}

/* Appends what has arrived, without waiting; 0: the connection is gone */
static int read_some(char *buf, size_t cap, size_t *got) {
    *got = 0;
    DWORD waiting = 0;
    if (!PeekNamedPipe(s_conn, NULL, 0, NULL, &waiting, NULL)) return 0;
    if (!waiting) return 1;
    DWORD r = 0;
    if (!ReadFile(s_conn, buf, waiting < cap ? waiting : (DWORD)cap, &r, NULL) || !r) return 0;
    *got = r;
    return 1;
}
#else
static int s_conn = -1;

static int open_conn(const char *session, char *why, size_t n) {
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    if (strlen(session) >= sizeof(addr.sun_path)) { snprintf(why, n, "the path is too long for a socket"); return 0; }
    s_conn = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s_conn < 0) { snprintf(why, n, "%s", strerror(errno)); return 0; }
    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, session);
    if (connect(s_conn, (struct sockaddr *)&addr, sizeof(addr))) {
        snprintf(why, n, "%s", strerror(errno));
        close(s_conn);
        s_conn = -1;
        return 0;
    }
    struct timeval limit = { 1, 0 };     /* a send waits this long for a launcher that isn't reading */
    setsockopt(s_conn, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));
    return 1;
}

static void close_conn(void) {
    if (s_conn >= 0) close(s_conn);
    s_conn = -1;
}

static int write_all(const char *p, size_t n) {
    while (n) {
        ssize_t w = send(s_conn, p, n, MSG_NOSIGNAL);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return 0;
        p += w; n -= (size_t)w;
    }
    return 1;
}

static int read_some(char *buf, size_t cap, size_t *got) {
    *got = 0;
    for (;;) {
        ssize_t r = recv(s_conn, buf, cap, MSG_DONTWAIT);
        if (r > 0) { *got = (size_t)r; return 1; }
        if (r == 0) return 0;               /* the launcher closed its end */
        if (errno == EINTR) continue;
        return errno == EAGAIN || errno == EWOULDBLOCK;
    }
}
#endif

static void drop(const char *what) {
    if (!s_open) return;
    close_conn();
    s_open = 0;
    s_quiet = 0;                            /* no launcher, no toast of its own: ours again */
    fprintf(stderr, "[launcher] the connection to RecompLauncher ended (%s); achievements are still kept by the game\n", what);
}

static void send_line(const char *line) {
    if (!s_open) return;
    char buf[600];
    int n = snprintf(buf, sizeof(buf), "%s\n", line);
    if (n <= 0 || n >= (int)sizeof(buf) || !write_all(buf, (size_t)n)) drop("a message could not be sent");
}

static void take_line(const char *line, size_t len) {
    char t[32];
    launcher_message_type(line, len, t, sizeof(t));
    if (!strcmp(t, "quiet") && !s_quiet) {
        s_quiet = 1;
        fprintf(stderr, "[launcher] RecompLauncher shows the achievement toasts: the game's own stay away\n");
    }
}

static void read_lines(void) {
    for (;;) {
        char buf[1024];
        size_t got;
        int alive = read_some(buf, sizeof(buf), &got);
        for (size_t i = 0; i < got; i++) {
            if (buf[i] == '\n') {
                if (!s_overlong) take_line(s_pending, s_npending);
                s_npending = 0;
                s_overlong = 0;
            } else if (s_npending < sizeof(s_pending)) {
                s_pending[s_npending++] = buf[i];
            } else {
                s_overlong = 1;             /* a line we have no use for: skipped */
            }
        }
        if (!alive) { drop("the launcher closed it"); return; }
        if (!got) return;
    }
}

int launcher_start(const char *console, const char *game, const char *version) {
    if (s_open) return 1;
    const char *session = getenv("RL_SESSION");
    if (!session || !*session) return 0;    /* not started from RecompLauncher */
    char why[256];
    if (!open_conn(session, why, sizeof(why))) {
        fprintf(stderr, "[launcher] RL_SESSION is set but RecompLauncher's channel did not open (%s): "
                        "achievements are not reported this session\n", why);
        return 0;
    }
    s_open = 1;
    char line[512];
    launcher_line_hello(line, sizeof(line), console, game, version);
    send_line(line);
    read_lines();
    if (s_open) fprintf(stderr, "[launcher] reporting achievements to RecompLauncher\n");
    return s_open;
}

void launcher_event(const char *name, long frame) {
    if (!s_open) return;
    char line[256];
    launcher_line_event(line, sizeof(line), name, frame);
    send_line(line);
}

void launcher_save_loaded(long frame) {
    if (!s_open) return;
    char line[64];
    snprintf(line, sizeof(line), "{\"t\":\"save_loaded\",\"frame\":%ld}", frame);
    send_line(line);
}

void launcher_frame(long frame) {
    (void)frame;
    if (s_open) read_lines();
}

int launcher_connected(void) { return s_open; }
int launcher_quiet(void) { return s_quiet; }

void launcher_stop(void) {
    if (!s_open) return;
    close_conn();
    s_open = 0;
}
