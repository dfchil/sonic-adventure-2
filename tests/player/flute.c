/* Find the flute's node in a picture, but not in a split frame's first. */
#include <assert.h>
#include <stdlib.h>

#include <ninja.h>
#include <sg_xpt.h>

#include "player/mystic_melody.h"

int present_first;
NJS_CNK_OBJECT mystic_flute_object;

static struct flute *flute_drawing;
static NJS_MATRIX view_to_world;

/* each takes its point or vector a step along x, a step for each matrix */
void njCalcPoint(NJS_MATRIX *m, NJS_POINT3 *ps, NJS_POINT3 *pd)
{
    *pd = *ps;
    pd->x += 1.0F;
}
void njCalcVector(NJS_MATRIX *m, NJS_VECTOR *vs, NJS_VECTOR *vd)
{
    *vd = *vs;
    vd->x += 1.0F;
}

#include "extracted.inc"

int main(void)
{
    struct flute flute = {1};

    flute.pos.x = flute.pos.y = flute.pos.z = 7.0F;
    flute.dir.x = flute.dir.y = flute.dir.z = 7.0F;
    flute_drawing = &flute;
    /* the first picture keeps the node the last picture left */
    present_first = 1;
    flute_locate(&mystic_flute_object);
    assert(flute.pos.x == 7.0F && flute.pos.y == 7.0F && flute.pos.z == 7.0F);
    assert(flute.dir.x == 7.0F && flute.dir.y == 7.0F && flute.dir.z == 7.0F);
    /* a frame's own picture keeps the node it finds */
    present_first = 0;
    flute_locate(&mystic_flute_object);
    assert(flute.pos.x == 2.0F && flute.pos.y == 0.0F && flute.pos.z == 0.0F);
    assert(flute.dir.x == 3.0F && flute.dir.y == 0.0F && flute.dir.z == 0.0F);
    return 0;
}
