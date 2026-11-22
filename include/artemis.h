#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ART_IDLE = 0,
    ART_LISTENING,
    ART_SENDING,
    ART_DONE,
    ART_ERROR,
} ArtPhase;

/* Build the bare-lines .SLE uploader (no header): three config lines followed
 * by <=32-char chunks of the embedded bootstrap. Returns bytes written or 0. */
size_t artemis_build_sle(const char *ip, int port, int launcher_slot,
                         int uploader_slot, char *out, size_t cap);

/* Build and write the .SLE into C7S_DIR/name. */
bool artemis_write_sle(const char *name, const char *ip, int port,
                       int launcher_slot, int uploader_slot);

/* Serve the embedded Artemis launcher files to the console's uploader. One
 * connection, then it stops. Listens on 0.0.0.0:<port>. */
void artemis_serve_start(unsigned short port);
void artemis_serve_stop(void);

bool               artemis_serve_busy(void);
ArtPhase           artemis_phase(void);
const char        *artemis_status(void);
const char        *artemis_run_id(void);   /* fixed id baked into the stage */
unsigned long long artemis_sent(void);
unsigned long long artemis_total(void);
const char        *artemis_peer(void);     /* "ip:port" once a client connects */
const char        *artemis_current(void);  /* file being sent, or "" */
unsigned short     artemis_port(void);     /* port of the last/active server */

#ifdef __cplusplus
}
#endif
