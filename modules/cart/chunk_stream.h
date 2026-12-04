/* the check of a downloaded kart model's chunk lists, which
 * njCnkSimpleDrawObject draws */
#ifndef CART_CHUNK_STREAM_H
#define CART_CHUNK_STREAM_H
#include <sg_xpt.h>

/* whether the vertex list at vertices and the polygon list at polygons, each
 * an offset in the size bytes of the unrelocated model, are lists
 * njCnkSimpleVlist and njCnkSimplePlist read within the model. a texture
 * chunk must name one of textures textures. an offset of 0 omits its list.
 * on TRUE each extent holds its list's bytes, its end chunk's among them. on
 * FALSE neither changes */
Bool cart_chunk_streams_valid(const Uint8 *model, Uint32 size, Uint32 vertices,
                              Uint32 polygons, Uint32 textures,
                              Uint32 *vertex_bytes, Uint32 *polygon_bytes);
#endif
