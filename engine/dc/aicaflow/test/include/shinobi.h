/* the PC test's stand-in for the rest of what the layer takes from Shinobi.
 * its heap gives blocks on 32 bytes, as Shinobi's does */
#ifndef FAKE_SHINOBI_H
#define FAKE_SHINOBI_H
#include "sg_xpt.h"
#include <stddef.h>
#include <stdlib.h>

Uint32 syTmrGetCount(void);
Uint32 syTmrDiffCount(Uint32 count1, Uint32 count2);
Uint32 syTmrCountToMicro(Uint32 count);

void *fake_syMalloc(size_t size);
#define malloc(size) fake_syMalloc(size)
/* Shinobi's heap calls the layer makes. syRealloc's block must not be null,
 * as on the console */
void *syMalloc(Uint32 size);
void syFree(void *ptr);
void *syRealloc(void *ptr, Uint32 size);

#endif
