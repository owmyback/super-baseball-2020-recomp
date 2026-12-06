/* Reading the player's disc image: MAME CHD (via libchdr), CUE with its
 * BIN files, or a plain ISO of the data track (no CD audio then). */
#pragma once
#include <neogeorecomp/neogeo.h>

/* Fills `out` (ng_cd_disc_t's callbacks) for the image at `path`; 0 = ok,
 * otherwise a message is on stderr. */
int disc_open(const char *path, ng_cd_disc_t *out);
