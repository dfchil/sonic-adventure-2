/* particle_draw_quad over quads that its size_limit refuses, in each arm of
 * its size test, and one that it passes. a refused quad starts no run and
 * selects no texture, so Ninja's texture cache names no texture the context
 * lacks. the passed one starts, selects, draws and ends one */
#include <assert.h>

#include "effect/particle.c"

NJS_SCREEN _nj_screen_;
Float _nj_scr_aspect_x_ = 1.0F;
Float _nj_scr_aspect_y_ = 1.0F;
NJS_TEXLIST *_nj_current_texlist;
static int starts, selections, draws, ends;

Bool texture_slot_loaded(const NJS_TEXLIST *texlist, Uint32 index)
{
    return TRUE;
}

void njCalcPoint(NJS_MATRIX *m, NJS_POINT3 *ps, NJS_POINT3 *pd)
{
    *pd = *ps;
}

void njCalcVector(NJS_MATRIX *m, NJS_VECTOR *vs, NJS_VECTOR *vd)
{
    *vd = *vs;
}

/* a quarter turn's sine and cosine, the only turn the harness gives */
Float njSin(Angle n)
{
    assert(n == QUARTER_TURN);
    return 1.0F;
}

Float njCos(Angle n)
{
    assert(n == QUARTER_TURN);
    return 0.0F;
}

void njQuadTextureStart(Sint32 trans)
{
    assert(starts == ends);
    starts++;
}

void njSetQuadTexture(Sint32 texid, Uint32 col)
{
    assert(starts == ends + 1);
    selections++;
}

void njDrawQuadTextureEx(NJS_QUAD_TEXTURE_EX *q)
{
    assert(selections == starts);
    draws++;
}

void njQuadTextureEnd(void)
{
    assert(draws == starts);
    ends++;
}

/* draw a quad of half sides 1 at a depth of 10, turned by ang. at a screen
 * distance of 100 it is 20 by 20, so its halves' product, 100, lies above a
 * size_limit of 50 and below one of 200 */
static void draw(Angle ang, Float size_limit)
{
    NJS_POINT3 pos = {0.0F, 0.0F, 10.0F};

    particle_draw_quad(&pos, 0, QUARTER_TURN, ang, 1.0F, 1.0F, 0xffffffff, 0,
                       0.0F, size_limit);
}

int main(void)
{
    _nj_screen_.dist = 100.0F;
    draw(0, 50.0F);
    draw(QUARTER_TURN, 50.0F);
    assert(starts == 0 && selections == 0 && draws == 0 && ends == 0);
    draw(0, 200.0F);
    assert(starts == 1 && selections == 1 && draws == 1 && ends == 1);
    return 0;
}
