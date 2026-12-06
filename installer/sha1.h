/* SHA-1 (FIPS 180-4), for checking the disc's files against the known release. */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t h[5];
    uint64_t bytes;
    uint8_t  block[64];
    size_t   used;
} sha1_t;

void sha1_init(sha1_t *s);
void sha1_add(sha1_t *s, const void *data, size_t n);
void sha1_hex(sha1_t *s, char out[41]);              /* finishes s */
void sha1_of(const void *data, size_t n, char out[41]);
