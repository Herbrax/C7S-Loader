#include "artemis.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include "app.h"
#include "artemis_data.h"

/* ---- shared status ---- */
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile ArtPhase g_phase = ART_IDLE;
static volatile bool g_busy = false;
static volatile bool g_stop = false;
static char g_status[176] = "Idle";
static unsigned long long g_sent = 0, g_total = 0;
static unsigned short g_port = 0;
static char g_peer[64] = "";
static char g_current[48] = "";
static int g_listen_fd = -1;

static void set_status(ArtPhase ph, const char *fmt, ...) {
    char buf[176];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&g_lock);
    g_phase = ph;
    snprintf(g_status, sizeof(g_status), "%s", buf);
    pthread_mutex_unlock(&g_lock);
}

/* ---- SLE generation (same splitter the PC tool uses) ---- */
static size_t build_lines(const char *body, size_t n, char *out, size_t cap) {
    if (n == 0) return 0;
    char *safe = calloc(n + 1, 1);
    char *valid = calloc(n + 1, 1);
    int *cnt = malloc((n + 1) * sizeof(int));
    double *pen = malloc((n + 1) * sizeof(double));
    int *nxt = malloc((n + 1) * sizeof(int));
    if (!safe || !valid || !cnt || !pen || !nxt) {
        free(safe); free(valid); free(cnt); free(pen); free(nxt);
        return 0;
    }
    safe[0] = 1;
    safe[n] = 1;
    for (size_t i = 0; i < n;) {
        if (body[i] == '\\' && i + 1 < n) {
            size_t j = i + 1;
            if (isdigit((unsigned char)body[j])) {
                while (j < n && j < i + 4 && isdigit((unsigned char)body[j])) j++;
            } else {
                j++;
            }
            safe[j] = 1;
            i = j;
        } else {
            i++;
            safe[i] = 1;
        }
    }
    for (size_t k = 0; k <= n; k++)
        valid[k] = safe[k] && (k == 0 || k == n ||
                               (body[k - 1] != ' ' && body[k] != ' '));

    const int INF = 0x7fffffff;
    for (size_t i = 0; i <= n; i++) { cnt[i] = INF; pen[i] = 1e18; nxt[i] = -1; }
    cnt[n] = 0; pen[n] = 0;

    for (size_t start = n; start-- > 0;) {
        if (!valid[start]) continue;
        int bestc = INF;
        double bestp = 1e18;
        int bestend = -1;
        size_t hi = start + 32 < n ? start + 32 : n;
        for (size_t end = start + 1; end <= hi; end++) {
            if (!valid[end] || cnt[end] == INF) continue;
            int c = cnt[end] + 1;
            int slack = 32 - (int)(end - start);
            char last = body[end - 1];
            double p = pen[end] + (double)slack * slack +
                       (last == ';' || last == ')' || last == ',' ||
                        last == '}' || last == ']' ? 0.0 : 0.2);
            if (bestend < 0 || c < bestc || (c == bestc && p < bestp)) {
                bestc = c; bestp = p; bestend = (int)end;
            }
        }
        if (bestend >= 0) { cnt[start] = bestc; pen[start] = bestp; nxt[start] = bestend; }
    }
    if (nxt[0] < 0) { free(safe); free(valid); free(cnt); free(pen); free(nxt); return 0; }

    size_t used = 0;
    for (size_t pos = 0; pos < n;) {
        int end = nxt[pos];
        if (end <= (int)pos) { used = 0; break; }
        size_t len = (size_t)(end - (int)pos);
        if (used + len + 1 > cap) { used = 0; break; }
        memcpy(out + used, body + pos, len);
        used += len;
        out[used++] = '\n';
        pos = (size_t)end;
    }
    free(safe); free(valid); free(cnt); free(pen); free(nxt);
    return used;
}

size_t artemis_build_sle(const char *ip, int port, int launcher_slot,
                         int uploader_slot, char *out, size_t cap) {
    (void)uploader_slot; /* used by the caller for the editor slot only */
    char l1[64], l2[48], l3[48];
    int n1 = snprintf(l1, sizeof(l1), "local PC_IP=\"%s\";", ip ? ip : "");
    int n2 = snprintf(l2, sizeof(l2), "local TARGET_SLOT=%d;", launcher_slot);
    int n3 = snprintf(l3, sizeof(l3), "local PC_PORT=%d;", port);
    if (n1 <= 0 || n2 <= 0 || n3 <= 0) return 0;
    if ((size_t)n1 > 32 || (size_t)n2 > 32 || (size_t)n3 > 32) return 0;

    size_t used = 0;
    if (used + (size_t)n1 + 1 > cap) return 0;
    memcpy(out + used, l1, (size_t)n1); used += (size_t)n1; out[used++] = '\n';
    if (used + (size_t)n2 + 1 > cap) return 0;
    memcpy(out + used, l2, (size_t)n2); used += (size_t)n2; out[used++] = '\n';
    if (used + (size_t)n3 + 1 > cap) return 0;
    memcpy(out + used, l3, (size_t)n3); used += (size_t)n3; out[used++] = '\n';

    size_t more = build_lines((const char *)art_bootstrap, art_bootstrap_len,
                              out + used, cap - used);
    if (more == 0) return 0;
    used += more;
    out[used] = '\0';
    return used;
}

bool artemis_write_sle(const char *name, const char *ip, int port,
                       int launcher_slot, int uploader_slot) {
    char buf[8192];
    size_t n = artemis_build_sle(ip, port, launcher_slot, uploader_slot, buf, sizeof(buf));
    if (n == 0) return false;
    char path[1024];
    if (snprintf(path, sizeof(path), "%s/%s", C7S_DIR, name) >= (int)sizeof(path))
        return false;
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    size_t w = fwrite(buf, 1, n, f);
    fclose(f);
    return w == n;
}

/* ---- file server ---- */
static int send_all(int fd, const void *data, size_t size) {
    const char *p = data;
    while (size > 0) {
        ssize_t w = send(fd, p, size, 0);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return -1;
        p += w;
        size -= (size_t)w;
    }
    return 0;
}

static int send_blob(int fd, const unsigned char *data, size_t len) {
    unsigned char h[4] = { (unsigned char)(len & 0xff), (unsigned char)((len >> 8) & 0xff),
                           (unsigned char)((len >> 16) & 0xff), (unsigned char)((len >> 24) & 0xff) };
    if (send_all(fd, h, 4) < 0) return -1;
    if (len && send_all(fd, data, len) < 0) return -1;
    g_sent += len;
    return 0;
}

static void *serve_worker(void *arg) {
    unsigned short port = (unsigned short)(uintptr_t)arg;
    g_stop = false;

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { set_status(ART_ERROR, "socket() failed"); g_busy = false; return NULL; }
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
        set_status(ART_ERROR, "bind :%u failed", (unsigned)port);
        close(fd); g_busy = false; return NULL;
    }
    if (listen(fd, 1) < 0) {
        set_status(ART_ERROR, "listen failed");
        close(fd); g_busy = false; return NULL;
    }
    g_listen_fd = fd;
    pthread_mutex_lock(&g_lock); g_peer[0] = '\0'; g_current[0] = '\0'; pthread_mutex_unlock(&g_lock);
    set_status(ART_LISTENING, "Listening :%u - now RUN buffer on the console", (unsigned)port);

    int conn = -1;
    while (!g_stop) {
        fd_set r; FD_ZERO(&r); FD_SET(fd, &r);
        struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
        int rc = select(fd + 1, &r, NULL, NULL, &tv);
        if (rc > 0 && FD_ISSET(fd, &r)) {
            struct sockaddr_in peer; socklen_t plen = sizeof(peer);
            conn = accept(fd, (struct sockaddr *)&peer, &plen);
            if (conn >= 0) {
                char ip[INET_ADDRSTRLEN] = "?";
                inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof(ip));
                pthread_mutex_lock(&g_lock);
                snprintf(g_peer, sizeof(g_peer), "%s:%u", ip, (unsigned)ntohs(peer.sin_port));
                pthread_mutex_unlock(&g_lock);
            }
            break;
        }
        if (rc < 0 && errno != EINTR) break;
    }
    if (conn < 0) {
        close(fd); g_listen_fd = -1;
        if (!g_stop && g_phase != ART_ERROR) set_status(ART_ERROR, "accept failed");
        g_busy = false;
        return NULL;
    }

    set_status(ART_SENDING, "Console connected - streaming");
    g_sent = 0;
    pthread_mutex_lock(&g_lock); snprintf(g_current, sizeof(g_current), "installer stage"); pthread_mutex_unlock(&g_lock);
    if (send_blob(conn, art_stage, art_stage_len) < 0) goto fail;
    for (size_t i = 0; i < art_blob_count; i++) {
        pthread_mutex_lock(&g_lock); snprintf(g_current, sizeof(g_current), "%s", art_blobs[i].name); pthread_mutex_unlock(&g_lock);
        set_status(ART_SENDING, "%s  %llu/%llu", art_blobs[i].name, g_sent, g_total);
        if (send_blob(conn, art_blobs[i].data, art_blobs[i].len) < 0) goto fail;
    }
    close(conn);
    close(fd);
    g_listen_fd = -1;
    pthread_mutex_lock(&g_lock); g_current[0] = '\0'; pthread_mutex_unlock(&g_lock);
    set_status(ART_DONE, "Sent %llu bytes - check ax_install.log", g_sent);
    g_busy = false;
    return NULL;

fail:
    close(conn);
    close(fd);
    g_listen_fd = -1;
    pthread_mutex_lock(&g_lock); g_current[0] = '\0'; pthread_mutex_unlock(&g_lock);
    set_status(ART_ERROR, "Send failed at %llu/%llu", g_sent, g_total);
    g_busy = false;
    return NULL;
}

void artemis_serve_start(unsigned short port) {
    if (g_busy) return;
    g_busy = true;
    g_port = port;
    g_sent = 0;
    g_total = art_stage_len;
    for (size_t i = 0; i < art_blob_count; i++) g_total += art_blobs[i].len;

    pthread_t th;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 256 * 1024);
    int rc = pthread_create(&th, &at, serve_worker, (void *)(uintptr_t)port);
    pthread_attr_destroy(&at);
    if (rc == 0) {
        pthread_detach(th);
    } else {
        g_busy = false;
        set_status(ART_ERROR, "Could not start server");
    }
}

void artemis_serve_stop(void) {
    g_stop = true;
    if (g_listen_fd >= 0) shutdown(g_listen_fd, SHUT_RDWR);
}

bool artemis_serve_busy(void) { return g_busy; }
ArtPhase artemis_phase(void) { return g_phase; }
const char *artemis_status(void) { return g_status; }
const char *artemis_run_id(void) { return art_run_id; }
unsigned long long artemis_sent(void) { return g_sent; }
unsigned long long artemis_total(void) { return g_total; }
const char *artemis_peer(void) { return g_peer; }
const char *artemis_current(void) { return g_current; }
unsigned short artemis_port(void) { return g_port; }
