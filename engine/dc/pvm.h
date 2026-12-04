/* the GCC build's checked PVM loads. a load that fails leaves its target
 * with no handles, not with those it held before */
#ifndef ENGINE_DC_PVM_H
#define ENGINE_DC_PVM_H

#include <ninja.h>

/* Read the PVM's directory and validate all chunks before Ninja opens it. */
Uint32 texture_pvm_count(const void *archive, Uint32 size);
Bool texture_load_pvm_memory(const void *archive, Uint32 size,
                             NJS_TEXLIST *target);
/* texture_load_pvm_memory for an archive of size bytes at the start of
 * capacity bytes that the load may write. a chunk that ends short of what
 * Ninja copies of it grows with zeros. where capacity holds the grown
 * archive, it grows where it lies and the load takes no heap for it.
 * otherwise it grows in a heap copy of the archive, as texture_load_pvm_memory
 * grows every one. the bytes from size up to capacity don't survive the
 * call. a size past capacity fails the load, which then reads none of
 * buffer */
Bool texture_load_pvm_buffer(void *buffer, Uint32 size, Uint32 capacity,
                             NJS_TEXLIST *target);
/* Release the reference owned by a previous publication and clear its handles.
 * A target with no recorded acquisition has no references to release. */
void texture_discard_pvm(NJS_TEXLIST *target);
/* release exactly the handles acquired for target, which may differ from
 * those it shows, and clear target's. target must still be live, in no
 * overlay since replaced. it returns 0 where the loader holds no record of
 * target. otherwise it returns as njReleaseTexture does: 1, or -1 where a
 * texture fails to release, with _nj_texerr_.n the last failed texture's
 * index */
Sint32 texture_release_owned(NJS_TEXLIST *target);
/* drop every record of acquired handles, as a reset of texture memory frees
 * their textures. it reads no list, as a bank reset can follow an overlay
 * change. a list loaded before the reset still shows its handles:
 * texture_discard_pvm then only clears it, where njReleaseTexture would
 * release them */
void texture_forget_all_pvms(void);

#endif
