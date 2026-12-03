/* the land blobs (land_blob.h) */
#include <sg_xpt.h>
#include <string.h>

#include "collision/world.h"
#include "engine/dc/ultimate/land_blob.h"
#include "system/loader.h"

#define HEAD 16
/* the blobs loaded, by their land: one room's at a time, and a spare */
#define MOST                                                                   \
    8 /* blobs open at once: a room's land and its doors, the Chao motions,    \
         the hats, the Stadium's or Karate's stage */

static struct loaded {
    struct land_table *land;
    Uint8 *base;
} loaded[MOST];

/* check blob's head and fix its pointers to its address: its root's offset,
 * or 0 where it isn't a whole blob whose root takes root_bytes */
static Uint32 relocate(Uint8 *blob, Uint32 root_bytes)
{
    Uint32 size, root, count, i, at, value;

    memcpy(&size, blob + 4, 4);
    memcpy(&root, blob + 8, 4);
    memcpy(&count, blob + 12, 4);
    if (memcmp(blob, "ULB1", 4) != 0 || root < HEAD ||
        root + root_bytes > size || HEAD + count * 4 > size) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        memcpy(&at, blob + HEAD + i * 4, 4);
        if (at < HEAD || at + 4 > size || at % 4 != 0) {
            return 0;
        }
        memcpy(&value, blob + at, 4);
        if (value >= size) {
            return 0;
        }
        value += (Uint32)blob;
        memcpy(blob + at, &value, 4);
    }
    return root;
}

struct land_table *ultimate_blob_load(const char *name, Uint32 root_bytes)
{
    Uint8 *blob = loader_read_prs_alloc(name);
    Uint32 root;
    int slot;

    if (blob == NULL) {
        return NULL;
    }
    root = relocate(blob, root_bytes);
    if (root == 0) {
        loader_free(blob);
        return NULL;
    }
    for (slot = 0; slot < MOST; slot++) {
        if (loaded[slot].land == NULL) {
            loaded[slot].land = (struct land_table *)(blob + root);
            loaded[slot].base = blob;
            return loaded[slot].land;
        }
    }
    loader_free(blob);
    return NULL;
}

struct land_table *ultimate_blob_place(const char *name, Uint8 *buffer,
                                       Uint32 capacity, Uint32 root_bytes)
{
    Sint32 size = loader_read_prs_buffer(name, buffer, capacity);
    Uint32 root;

    if (size < HEAD) {
        return NULL;
    }
    root = relocate(buffer, root_bytes);
    return root != 0 ? (struct land_table *)(buffer + root) : NULL;
}

struct land_table *ultimate_land_load(const char *name)
{
    return ultimate_blob_load(name, sizeof(struct land_table));
}

void ultimate_land_free(struct land_table *land)
{
    int slot;

    for (slot = 0; slot < MOST; slot++) {
        if (land != NULL && loaded[slot].land == land) {
            loader_free(loaded[slot].base);
            loaded[slot].land = NULL;
            loaded[slot].base = NULL;
        }
    }
}
