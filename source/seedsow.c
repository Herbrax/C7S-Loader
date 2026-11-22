#include "seedsow.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <switch.h>

#include "app.h"
#include "seedsow_data.h"

#define SEED_PORT 8080
#define SEED_LOG_CAP 700

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile SeedPhase g_phase = SEED_IDLE;
static volatile bool g_busy = false;
static char g_status[192] = "Idle";
static char g_log[SEED_LOG_CAP];
static size_t g_log_len = 0;
static volatile int g_index = 0;
static volatile unsigned long long g_bytes = 0, g_total = 0;

static void set_status(SeedPhase ph, const char *fmt, ...) {
    char buf[192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&g_lock);
    g_phase = ph;
    snprintf(g_status, sizeof(g_status), "%s", buf);
    pthread_mutex_unlock(&g_lock);
}

static void log_reset(void) {
    pthread_mutex_lock(&g_lock);
    g_log_len = 0;
    g_log[0] = '\0';
    pthread_mutex_unlock(&g_lock);
}

static void log_append(const char *text) {
    if (!text || !*text) return;
    pthread_mutex_lock(&g_lock);
    size_t n = strlen(text);
    if (n >= sizeof(g_log) - 1) {
        text += n - (sizeof(g_log) - 1);
        n = sizeof(g_log) - 1;
        g_log_len = 0;
    } else if (g_log_len + n >= sizeof(g_log)) {
        size_t keep = (sizeof(g_log) - 1) / 2;
        if (keep > g_log_len) keep = g_log_len;
        memmove(g_log, g_log + g_log_len - keep, keep);
        g_log_len = keep;
    }
    memcpy(g_log + g_log_len, text, n);
    g_log_len += n;
    g_log[g_log_len] = '\0';
    pthread_mutex_unlock(&g_lock);
}

static int send_all(int fd, const void *data, size_t size) {
    const char *p = data;
    while (size) {
        ssize_t w = send(fd, p, size, 0);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return -1;
        p += w;
        size -= (size_t)w;
    }
    return 0;
}

static int connect_host(const char *ip, unsigned short port, int timeout_ms) {
    struct in_addr a;
    if (inet_pton(AF_INET, ip, &a) != 1) return -1;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    struct sockaddr_in s = {0};
    s.sin_family = AF_INET;
    s.sin_port = htons(port);
    s.sin_addr = a;
    int rc = connect(fd, (struct sockaddr *)&s, sizeof(s));
    if (rc < 0 && errno != EINPROGRESS) { close(fd); return -1; }
    if (rc < 0) {
        fd_set w; FD_ZERO(&w); FD_SET(fd, &w);
        struct timeval tv = { .tv_sec = timeout_ms / 1000, .tv_usec = (timeout_ms % 1000) * 1000 };
        rc = select(fd + 1, NULL, &w, NULL, &tv);
        if (rc <= 0) { close(fd); return -1; }
        int err = 0; socklen_t el = sizeof(err);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el) != 0 || err) { close(fd); return -1; }
    }
    fcntl(fd, F_SETFL, flags);
    return fd;
}

/* Returns 0 on HTTP 200, -1 otherwise. */
static int http_do(const char *ip, const char *method, const char *path,
                   const unsigned char *body, unsigned len, int timeout_ms,
                   char *resp, size_t respcap, char *err, size_t errlen) {
    int fd = connect_host(ip, SEED_PORT, timeout_ms < 8000 ? timeout_ms : 8000);
    if (fd < 0) { snprintf(err, errlen, "connect %s:%d failed", ip, SEED_PORT); return -1; }
    struct timeval tv = { .tv_sec = timeout_ms / 1000, .tv_usec = (timeout_ms % 1000) * 1000 };
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    char hdr[512];
    int hl = snprintf(hdr, sizeof(hdr),
        "%s %s HTTP/1.1\r\nHost: %s\r\nContent-Type: text/plain\r\n"
        "Content-Length: %u\r\nConnection: close\r\n\r\n",
        method, path, ip, len);
    if (hl <= 0 || send_all(fd, hdr, (size_t)hl) < 0 ||
        (len && send_all(fd, body, len) < 0)) {
        close(fd);
        snprintf(err, errlen, "send failed");
        return -1;
    }
    size_t used = 0;
    char tmp[1024];
    while (respcap > 1 && used + 1 < respcap) {
        ssize_t n = recv(fd, tmp, sizeof(tmp), 0);
        if (n <= 0) break;
        size_t take = (size_t)n;
        if (used + take > respcap - 1) take = respcap - 1 - used;
        memcpy(resp + used, tmp, take);
        used += take;
    }
    close(fd);
    if (respcap) resp[used] = '\0';
    if (used == 0) { snprintf(err, errlen, "no HTTP response"); return -1; }
    if (strncmp(resp, "HTTP/", 5) != 0) { snprintf(err, errlen, "bad HTTP response"); return -1; }
    char *sp = strchr(resp, ' ');
    int code = sp ? atoi(sp + 1) : 0;
    if (code != 200) { snprintf(err, errlen, "HTTP %d", code); return -1; }
    return 0;
}


/* ---- Artemis Payload (.C7S) op parser ---- */
typedef struct { const char *method; char *path; unsigned char *data; unsigned len; } DynOp;
static DynOp *g_dyn = NULL;
static size_t g_dyn_count = 0;

static void dyn_free(void) {
    if (!g_dyn) return;
    for (size_t i = 0; i < g_dyn_count; i++) { free(g_dyn[i].path); free(g_dyn[i].data); }
    free(g_dyn);
    g_dyn = NULL;
    g_dyn_count = 0;
}

static bool dyn_parse(const char *name) {
    char path[1024];
    if (snprintf(path, sizeof(path), "%s/%s", C7S_DIR, name) >= (int)sizeof(path)) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return false; }
    char *buf = malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return false; }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (rd != (size_t)sz) { free(buf); return false; }
    buf[sz] = 0;

    char *p = strstr(buf, "---BEGIN---");
    p = p ? strchr(p, '\n') : buf;
    if (p) p++; else p = buf;

    DynOp *ops = NULL; size_t n = 0, cap = 0;
    while (p && *p) {
        char *eol = strchr(p, '\n');
        char *next = eol ? eol + 1 : p + strlen(p);
        size_t ll = eol ? (size_t)(eol - p) : strlen(p);
        if (ll && p[ll - 1] == '\r') ll--;
        if (ll >= 9 && !strncmp(p, "---END---", 9)) break;
        int is_put = (ll > 7 && !strncmp(p, "---PUT ", 7));
        int is_del = (ll > 10 && !strncmp(p, "---DELETE ", 10));
        int is_eval = (ll >= 6 && !strncmp(p, "---EVAL", 6));
        if (!(is_put || is_del || is_eval)) { p = next; continue; }
        const char *method = is_put ? "PUT" : is_del ? "DELETE" : "POST";
        char pathbuf[340];
        if (is_eval) {
            snprintf(pathbuf, sizeof(pathbuf), "/eval");
        } else {
            char nm[220];
            size_t nl = is_put ? ll - 7 : ll - 10;
            if (nl >= sizeof(nm)) nl = sizeof(nm) - 1;
            memcpy(nm, is_put ? p + 7 : p + 10, nl);
            nm[nl] = 0;
            while (nl && (nm[nl - 1] == ' ' || nm[nl - 1] == '\t')) nm[--nl] = 0;
            snprintf(pathbuf, sizeof(pathbuf), is_put ? "/save?path=%s" : "/delete?path=%s", nm);
        }
        unsigned char *body = NULL; size_t bl = 0, bc = 0;
        char *q = next;
        while (q && *q) {
            char *e2 = strchr(q, '\n');
            char *n2 = e2 ? e2 + 1 : q + strlen(q);
            size_t l2 = e2 ? (size_t)(e2 - q) : strlen(q);
            if (l2 && q[l2 - 1] == '\r') l2--;
            if ((l2 > 7 && !strncmp(q, "---PUT ", 7)) || (l2 > 10 && !strncmp(q, "---DELETE ", 10)) ||
                (l2 >= 6 && !strncmp(q, "---EVAL", 6)) || (l2 >= 9 && !strncmp(q, "---END---", 9)))
                break;
            if (bl + l2 + 1 > bc) {
                bc = (bl + l2 + 1) * 2 + 256;
                unsigned char *nb = realloc(body, bc);
                if (!nb) { free(body); goto fail; }
                body = nb;
            }
            memcpy(body + bl, q, l2); bl += l2; body[bl++] = '\n';
            q = n2;
        }
        if (method[0] == 'D') { free(body); body = NULL; bl = 0; }
        if (n + 1 > cap) { cap = cap ? cap * 2 : 8; DynOp *no = realloc(ops, cap * sizeof(DynOp)); if (!no) { free(body); goto fail; } ops = no; }
        ops[n].method = method;
        ops[n].path = strdup(pathbuf);
        ops[n].data = body;
        ops[n].len = (unsigned)bl;
        if (!ops[n].path) { free(body); goto fail; }
        n++;
        p = q;
    }
    free(buf);
    g_dyn = ops; g_dyn_count = n;
    return true;
fail:
    free(buf);
    if (ops) { for (size_t i = 0; i < n; i++) { free(ops[i].path); free(ops[i].data); } free(ops); }
    return false;
}

typedef struct { char ip[64]; } SeedArgs;

static void *worker(void *argp) {
    SeedArgs *a = argp;
    char ip[64];
    snprintf(ip, sizeof(ip), "%s", a->ip);
    free(a);

    log_reset();
    g_index = 0;
    g_bytes = 0;
    size_t count = g_dyn ? g_dyn_count : seed_op_count;
    unsigned long long total = 0;
    for (size_t j = 0; j < count; j++) total += g_dyn ? g_dyn[j].len : seed_ops[j].len;
    g_total = total;
    set_status(SEED_UPLOADING, "Uploading to %s:%d", ip, SEED_PORT);

    for (size_t i = 0; i < count; i++) {
        const char *method = g_dyn ? g_dyn[i].method : seed_ops[i].method;
        const char *path = g_dyn ? g_dyn[i].path : seed_ops[i].path;
        const unsigned char *data = g_dyn ? g_dyn[i].data : seed_ops[i].data;
        unsigned len = g_dyn ? g_dyn[i].len : seed_ops[i].len;
        set_status(SEED_UPLOADING, "%u/%u  %s %s", (unsigned)(i + 1), (unsigned)count, method, path);
        char resp[1024];
        char err[96];
        int to = strcmp(method, "POST") == 0 ? 120000 : 30000;
        int r = http_do(ip, method, path, data, len, to, resp, sizeof(resp), err, sizeof(err));
        if (r != 0 && strcmp(method, "DELETE") != 0) {
            set_status(SEED_ERROR, "Failed %u/%u: %s (%s)", (unsigned)(i + 1), (unsigned)count, path, err);
            dyn_free();
            g_busy = false;
            return NULL;
        }
        const char *body = strstr(resp, "\r\n\r\n");
        log_append(body ? body + 4 : resp);
        log_append("\n");
        g_index = (int)i + 1;
        g_bytes += len;
    }
    dyn_free();
    set_status(SEED_DONE, "Upload complete - relaunch Seedsow, press A at launcher");
    g_busy = false;
    return NULL;
}

static bool spawn_upload(const char *ip) {
    SeedArgs *a = malloc(sizeof(*a));
    if (!a) { set_status(SEED_ERROR, "Out of memory"); return false; }
    snprintf(a->ip, sizeof(a->ip), "%s", ip);
    g_busy = true;
    pthread_t th;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 256 * 1024);
    int rc = pthread_create(&th, &at, worker, a);
    pthread_attr_destroy(&at);
    if (rc == 0) { pthread_detach(th); return true; }
    free(a);
    g_busy = false;
    set_status(SEED_ERROR, "Could not start upload");
    return false;
}

void seedsow_upload_start(const char *ip) {
    if (g_busy || !ip || !*ip) return;
    dyn_free();
    spawn_upload(ip);
}

void seedsow_upload_file_start(const char *filename, const char *ip) {
    if (g_busy || !filename || !*filename || !ip || !*ip) return;
    dyn_free();
    if (!dyn_parse(filename)) { set_status(SEED_ERROR, "Cannot parse %s", filename); return; }
    if (!spawn_upload(ip)) dyn_free();
}

void seedsow_stop(void) { /* requests are short; nothing to interrupt */ }


/* ---- LAN scan for Artemis servers (:8080/status) ---- */
#define ART_SCAN_MAX 12
#define ART_BATCH 32
static u32  g_scan_ip[ART_SCAN_MAX];
static char g_scan_str[ART_SCAN_MAX][24];
static volatile int g_scan_count = 0;
static volatile bool g_scanning = false;

static bool scan_local_ip_mask(u32 *ip, u32 *mask) {
    Result rc = nifmInitialize(NifmServiceType_User);
    if (R_FAILED(rc)) return false;
    u32 gw = 0, d1 = 0, d2 = 0;
    bool ok = R_SUCCEEDED(nifmGetCurrentIpConfigInfo(ip, mask, &gw, &d1, &d2)) && *ip && *mask;
    nifmExit();
    return ok;
}

static int scan_connect_nb(u32 ip) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int fl = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET; a.sin_port = htons(8080); a.sin_addr.s_addr = ip;
    int rc = connect(fd, (struct sockaddr *)&a, sizeof(a));
    if (rc < 0 && errno != EINPROGRESS) { close(fd); return -1; }
    return fd;
}

static bool scan_status_ok(int fd) {
    int fl = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, fl & ~O_NONBLOCK);
    struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    static const char req[] = "GET /status HTTP/1.1\r\nHost: s\r\nConnection: close\r\n\r\n";
    if (send_all(fd, req, sizeof(req) - 1) < 0) return false;
    char buf[768]; size_t used = 0;
    for (int i = 0; i < 3; i++) {
        ssize_t n = recv(fd, buf + used, sizeof(buf) - 1 - used, 0);
        if (n <= 0) break;
        used += (size_t)n; buf[used] = 0;
        if (strstr(buf, "nora2hax/seedsow")) return true;
    }
    return false;
}

static void *scan_worker(void *argp) {
    (void)argp;
    u32 ip = 0, mask = 0;
    if (!scan_local_ip_mask(&ip, &mask)) { g_scanning = false; return NULL; }
    u32 lh = ntohl(ip), mh = ntohl(mask);
    u64 cnt = (u64)(~mh) + 1;
    if (cnt < 4 || cnt > 1024) { g_scanning = false; return NULL; }
    u32 net = lh & mh;
    u32 cand[1024]; unsigned n = 0;
    for (u32 off = 1; off < cnt - 1; off++) { u32 c = net + off; if (c != lh) cand[n++] = htonl(c); }
    g_scan_count = 0;
    u64 deadline = armGetSystemTick() + armNsToTicks(12000000000ULL);
    for (unsigned base = 0; base < n && armGetSystemTick() < deadline; base += ART_BATCH) {
        int fds[ART_BATCH]; fd_set w; FD_ZERO(&w); int maxfd = -1;
        unsigned batch = n - base; if (batch > ART_BATCH) batch = ART_BATCH;
        for (unsigned i = 0; i < batch; i++) {
            fds[i] = scan_connect_nb(cand[base + i]);
            if (fds[i] >= 0) { FD_SET(fds[i], &w); if (fds[i] > maxfd) maxfd = fds[i]; }
        }
        if (maxfd >= 0) {
            struct timeval tv = { .tv_sec = 0, .tv_usec = 250000 };
            select(maxfd + 1, NULL, &w, NULL, &tv);
        }
        for (unsigned i = 0; i < batch; i++) {
            if (fds[i] < 0) continue;
            int err = 0; socklen_t el = sizeof(err);
            bool ready = FD_ISSET(fds[i], &w) &&
                         getsockopt(fds[i], SOL_SOCKET, SO_ERROR, &err, &el) == 0 && err == 0;
            if (ready && scan_status_ok(fds[i]) && g_scan_count < ART_SCAN_MAX) {
                struct in_addr a; a.s_addr = cand[base + i];
                g_scan_ip[g_scan_count] = cand[base + i];
                snprintf(g_scan_str[g_scan_count], sizeof(g_scan_str[0]), "%s", inet_ntoa(a));
                g_scan_count++;
            }
            close(fds[i]);
        }
    }
    g_scanning = false;
    return NULL;
}

void seedsow_scan_start(void) {
    if (g_scanning || g_busy) return;
    g_scanning = true;
    pthread_t th; pthread_attr_t at; pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 256 * 1024);
    if (pthread_create(&th, &at, scan_worker, NULL) == 0) pthread_detach(th);
    else g_scanning = false;
    pthread_attr_destroy(&at);
}
bool seedsow_scan_busy(void) { return g_scanning; }
int seedsow_scan_count(void) { return g_scan_count; }
const char *seedsow_scan_at(int i) {
    return (i >= 0 && i < g_scan_count) ? g_scan_str[i] : "";
}

bool seedsow_probe(const char *ip) {
    if (!ip || !*ip) return false;
    char resp[600];
    char err[64];
    if (http_do(ip, "GET", "/status", NULL, 0, 6000, resp, sizeof(resp), err, sizeof(err)) != 0)
        return false;
    return strstr(resp, "nora2hax/seedsow") != NULL;
}

bool seedsow_busy(void) { return g_busy; }
SeedPhase seedsow_phase(void) { return g_phase; }
const char *seedsow_status(void) { return g_status; }
const char *seedsow_log(void) { return g_log; }
int seedsow_index(void) { return g_index; }
int seedsow_op_count(void) { return g_dyn ? (int)g_dyn_count : (int)seed_op_count; }
unsigned long long seedsow_bytes(void) { return g_bytes; }
unsigned long long seedsow_total_bytes(void) { return g_total; }
