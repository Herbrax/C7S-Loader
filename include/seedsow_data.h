#pragma once
#include <stddef.h>

typedef struct { const char *method; const char *path; const unsigned char *data; unsigned int len; } SeedOp;
extern const SeedOp seed_ops[]; extern const size_t seed_op_count; extern const unsigned int seed_total_bytes;

