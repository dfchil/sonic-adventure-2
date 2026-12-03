/* lands the port loads from the disc while a room is open (ULTIMATE.md,
 * step 4): tools/battle/landblob.py's relocatable blobs of Battle's maps */
#ifndef ENGINE_DC_ULTIMATE_LAND_BLOB_H
#define ENGINE_DC_ULTIMATE_LAND_BLOB_H
#include <sg_xpt.h>

struct land_table;

/* read the blob file name (a PRS file) into the heap and fix its pointers.
 * returns its land, or NULL where the file isn't on the disc or isn't a
 * blob. free it with ultimate_land_free once world_land_stop is done with
 * it */
struct land_table *ultimate_land_load(const char *name);
/* the same for a blob whose root isn't a land: its root takes root_bytes
 * (an object blob's table, tools/battle/objblob.py). free it the same way */
struct land_table *ultimate_blob_load(const char *name, Uint32 root_bytes);
/* read the blob into buffer (capacity bytes) and fix its pointers there, for
 * a blob too big for the heap; NULL where it doesn't fit or isn't a blob.
 * the caller owns the buffer: nothing to free */
struct land_table *ultimate_blob_place(const char *name, Uint8 *buffer,
                                       Uint32 capacity, Uint32 root_bytes);
void ultimate_land_free(struct land_table *land);

#endif
