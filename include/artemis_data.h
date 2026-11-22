#pragma once
#include <stddef.h>

typedef struct { const char *name; const unsigned char *data; unsigned int len; } ArtBlob;
extern const unsigned char art_bootstrap[]; extern const size_t art_bootstrap_len;
extern const unsigned char art_stage[]; extern const size_t art_stage_len;
extern const ArtBlob art_blobs[]; extern const size_t art_blob_count;
extern const char art_run_id[];

