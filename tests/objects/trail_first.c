/* a trail's draw in a split frame's first picture and in an ordinary one.
 * the first picture draws the trail and leaves it as it was: its points, its
 * count kept, its head and its step, with time running and with time
 * stopped. a frame of two steps that drop a point each, as the Omochao's
 * hover does, then leaves the same trail with the first picture as without
 * it, for each kind of style. test_objects.py builds it */
#include <assert.h>
#include <math.h>
#include <string.h>

#include "system/areas.h"

/* the strip's vertices, where the draws put them */
static Sint32 work[1024];

#undef WORK_AREA
#define WORK_AREA ((Uint8 *)work)
#include "shared/common_object.c"

int present_first;
struct game_state game_state;

/* the trail's points, the place each picture keeps, and the strips drawn */
#define POINTS 8
#define STEPS 100
static const NJS_POINT3 first_place = {40.0F, 50.0F, 0.0F};
static const NJS_POINT3 own_place = {80.0F, 90.0F, 0.0F};
static int strips;

int stage_get_mode(void)
{
    return STAGE_PLAY;
}

/* the matrix is a unit one */
void njCalcPoint(NJS_MATRIX *m, NJS_POINT3 *p, NJS_POINT3 *out)
{
    (void)m;
    *out = *p;
}

Float njScalor(NJS_VECTOR *v)
{
    return sqrtf((v->x * v->x) + (v->y * v->y) + (v->z * v->z));
}

Float njSin(Angle ang)
{
    return sinf(ang * (2.0F * 3.14159265F / 65536.0F));
}

Uint32 color_blend(Uint32 from, Uint32 to, Float mix)
{
    (void)to, (void)mix;
    return from;
}

void point_midpoint(NJS_POINT3 *from, NJS_POINT3 *to, NJS_POINT3 *mid)
{
    mid->x = (from->x + to->x) / 2.0F;
    mid->y = (from->y + to->y) / 2.0F;
    mid->z = (from->z + to->z) / 2.0F;
}

Bool njPushMatrixEx(void)
{
    return TRUE;
}

Bool njPopMatrixEx(void)
{
    return TRUE;
}

void njUnitMatrix(NJS_MATRIX *m)
{
    (void)m;
}

void njDrawPolygon3DEx(NJS_POLYGON_VTX *p, Int count, Int trans)
{
    (void)p, (void)trans;
    assert(count >= 3);
    strips++;
}

Sint32 njSetTextureNum(Uint32 n)
{
    (void)n;
    return 1;
}

void njDrawTexture3DEx(NJS_TEXTURE_VTX *p, Int count, Int trans)
{
    (void)p, (void)trans;
    assert(count >= 3);
    strips++;
}

/* fill trail as a frame finds it: three points kept from the ring's end on,
 * far enough apart to draw, last kept at step STEPS */
static void fill(struct trail *trail, NJS_POINT3 *points)
{
    int i;

    memset(points, 0, POINTS * sizeof(NJS_POINT3));
    for (i = 0; i < 3; i++) {
        points[(POINTS - 2 + i) % POINTS].x = 10.0F * i;
        points[(POINTS - 2 + i) % POINTS].y = -10.0F * i;
    }
    trail->points = points;
    trail->count = POINTS;
    trail->head = POINTS - 2;
    trail->used = 3;
    trail->step = STEPS;
}

static void same(struct trail *a, struct trail *b)
{
    assert(a->count == b->count && a->head == b->head);
    assert(a->used == b->used && a->step == b->step);
    assert(memcmp(a->points, b->points, POINTS * sizeof(NJS_POINT3)) == 0);
}

/* a first picture's draw of a filled trail, which draws it and leaves it as
 * it was */
static void check_first(struct trail_style *style, Uint32 steps, int stopped)
{
    NJS_POINT3 points[POINTS];
    NJS_POINT3 kept_points[POINTS];
    struct trail trail;
    struct trail kept;
    NJS_POINT3 place = first_place;

    fill(&trail, points);
    kept = trail;
    memcpy(kept_points, points, sizeof(points));
    kept.points = kept_points;
    game_state.steps = steps;
    game_state.time_stopped = stopped;
    strips = 0;
    present_first = TRUE;
    trail_draw(style, &trail, &place);
    present_first = FALSE;
    assert(strips == 1);
    same(&trail, &kept);
}

/* a frame of two steps, each of which drops a point, drawn once at its end,
 * or with a first picture after its first step too */
static void frame(struct trail_style *style, struct trail *trail, int first)
{
    NJS_POINT3 place;

    game_state.time_stopped = 0;
    game_state.steps = STEPS + 1;
    assert(trail_drop(trail) == 1);
    if (first) {
        place = first_place;
        present_first = TRUE;
        trail_draw(style, trail, &place);
        present_first = FALSE;
    }
    game_state.steps = STEPS + 2;
    assert(trail_drop(trail) == 1);
    place = own_place;
    trail_draw(style, trail, &place);
}

static void check(struct trail_style *style)
{
    NJS_POINT3 held_points[POINTS];
    NJS_POINT3 split_points[POINTS];
    struct trail held;
    struct trail split;

    check_first(style, STEPS + 1, 0);
    check_first(style, STEPS, 1);
    fill(&held, held_points);
    fill(&split, split_points);
    frame(style, &held, FALSE);
    frame(style, &split, TRUE);
    same(&split, &held);
    assert(held.used == 3 && held.step == STEPS + 2);
    assert(memcmp(&held.points[(held.head + 1) % POINTS], &own_place,
                  sizeof(NJS_POINT3)) == 0);
    assert(memcmp(&held.points[(held.head + 2) % POINTS], &own_place,
                  sizeof(NJS_POINT3)) == 0);
}

int main(void)
{
    struct trail_style style;

    memset(&style, 0, sizeof(style));
    style.new_width = 4.0F;
    style.old_width = 1.0F;
    check(&style);
    style.flags = TRAIL_TEXTURED | TRAIL_SINE;
    check(&style);
    return 0;
}
