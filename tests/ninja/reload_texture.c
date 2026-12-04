/* njReLoadTextureLN closes each texture file it opens, on each return: a
 * mipmapped reload whose lod isn't a power of two returns -1 with its file
 * closed, and the next reload opens and closes its own. */
#include <assert.h>
#include <kamui.h>
#include <nj_texlist.h>
#include <ninja.h>
#include <sg_xpt.h>
#include <stdlib.h>
#include <string.h>

NJS_TEXERRSTAT _nj_texerr_;
Uint32 _nj_ImageByteSize[11];
static Uint32 texels[64];
Sint8 *_nj_texture_buffer_st = (Sint8 *)texels;
Uint32 _nj_texture_buffer_max_size = sizeof(texels);

/* the files opened and closed, and the reads since the last open. a file
 * holds a PVRT chunk's name, then its header, then texels */
static Int opened;
static Int closed;
static Int reads;

Sint32 njCheckFileName(char *path, const char *name, const char *ext)
{
    strcpy(path, name);
    return 1;
}

Sint32 njTexFopen(const char *filename)
{
    assert(opened == closed);
    opened++;
    reads = 0;
    return 0;
}

void njTexFclose(void)
{
    assert(closed < opened);
    closed++;
}

Sint32 njTexFread(void *buf, Uint32 size)
{
    Uint32 name = iff_PVRT;

    assert(closed < opened);
    if (reads++ == 0) {
        assert(size == sizeof(name));
        memcpy(buf, &name, sizeof(name));
    } else {
        memset(buf, 0, size);
    }
    return 1;
}

void njTexFseek(Sint32 offset, Sint32 type)
{
    assert(closed < opened);
}

Sint32 njGetTextureLevel(Uint32 nWidth, Uint32 nHeight)
{
    Sint32 level = 0;

    if (nWidth > nHeight) {
        nWidth = nHeight;
    }
    while (nWidth > 1 && !(nWidth & 1)) {
        nWidth >>= 1;
        level++;
    }
    return nWidth == 1 ? level : -1;
}

/* each reload below reads a file, so none loads from memory */
KMSTATUS kmReLoadMipmap(PKMSURFACEDESC pSurfaceDesc, void *pTexture,
                        KMINT32 nMipmapCount)
{
    abort();
}

Sint32 njLoadTextureLow(NJS_TEXSURFACE *surface, Uint32 *source)
{
    abort();
}

Sint32 njLoadTexturePart(NJS_TEXSURFACE *surface, Uint32 *source, Uint32 offset,
                         Uint32 size)
{
    return KMSTATUS_SUCCESS;
}

KMSTATUS kmQueryFinishLastTextureDMA(void)
{
    return KMSTATUS_SUCCESS;
}

void syCacheOCWB(void *address, Uint32 size)
{
}

int main(void)
{
    NJS_TEXMEMLIST tex;
    char name[] = "TEXTURE.PVR";

    memset(&tex, 0, sizeof(tex));
    tex.texinfo.texsurface.Type = NJD_TEXFMT_TWIDDLED_MM
                                  << TEXSURFACE_FORMAT_SHIFT;
    tex.texinfo.texsurface.fSurfaceFlags = NJD_SURFACEFLAGS_MIPMAPED;
    tex.texinfo.texsurface.TextureSize = sizeof(texels);
    assert(njReLoadTextureLN(&tex, name, 0, 3) == -1);
    assert(opened == 1 && closed == 1);
    assert(njReLoadTextureLN(&tex, name, 0, 4) == 1);
    assert(opened == 2 && closed == 2);
    assert(njReLoadTextureLN(&tex, name, 0, 0) == 1);
    assert(opened == 3 && closed == 3);
    return 0;
}
