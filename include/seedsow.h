#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SEED_IDLE = 0,
    SEED_UPLOADING,
    SEED_DONE,
    SEED_ERROR,
} SeedPhase;

/* Push the console-only kaiHEN chain to <ip>:8080 (the Artemis launcher's
 * HTTP server): 18 PUT /save, 2 DELETE, 1 POST /eval commit. */
void seedsow_upload_start(const char *ip);
void seedsow_upload_file_start(const char *filename, const char *ip);
/* GET http://ip:8080/status and check it is the Seedsow Artemis server. */
bool seedsow_probe(const char *ip);
/* Scan the LAN for Artemis servers (:8080/status). Async. */
void        seedsow_scan_start(void);
bool        seedsow_scan_busy(void);
int         seedsow_scan_count(void);
const char *seedsow_scan_at(int i);
void seedsow_stop(void);

bool                seedsow_busy(void);
SeedPhase           seedsow_phase(void);
const char         *seedsow_status(void);
const char         *seedsow_log(void);
int                 seedsow_index(void);       /* requests done */
int                 seedsow_op_count(void);
unsigned long long  seedsow_bytes(void);
unsigned long long  seedsow_total_bytes(void);

#ifdef __cplusplus
}
#endif
