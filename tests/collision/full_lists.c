/* The two lists polygon.c fills, filled: a sweep whose touch fills
 * polygon_contacts leaves the matrix stack as deep as it found it, and the
 * mesh after the one that fills polygon_collect_near's list has no part of
 * it, whatever part it had before. */
#include <assert.h>

#include "collision/polygon.c"

struct game_state game_state;
struct collision_mesh *collision_mesh_list;
struct world_object *world_objects;
Sint16 world_count;
NJS_MATRIX _nj_unit_matrix_;
/* the matrix stack's depth past the test's own: pushes less pops */
static int depth;

void world_list_near(Float x, Float y, Float z, Float radius)
{
}

Bool njPushMatrix(NJS_MATRIX *m)
{
    depth++;
    return TRUE;
}

Bool njPopMatrixEx(void)
{
    depth--;
    return TRUE;
}

void njGetMatrix(NJS_MATRIX *m)
{
}

Bool njInvertMatrix(NJS_MATRIX *m)
{
    return TRUE;
}

void shz_xmtrx_transpose(void)
{
}

void njRotateX(NJS_MATRIX *m, Angle ang)
{
}

void njRotateY(NJS_MATRIX *m, Angle ang)
{
}

/* the stack's matrix stays the unit matrix: no turn above changes it */
void njCalcPoint(NJS_MATRIX *m, NJS_POINT3 *ps, NJS_POINT3 *pd)
{
    *pd = *ps;
}

Float njScalor(NJS_VECTOR *v)
{
    return sqrtf((v->x * v->x) + (v->y * v->y) + (v->z * v->z));
}

Float njScalor2(NJS_VECTOR *v)
{
    return (v->x * v->x) + (v->y * v->y) + (v->z * v->z);
}

Float njUnitVector(NJS_VECTOR *v)
{
    Float length = njScalor(v);

    v->x /= length;
    v->y /= length;
    v->z /= length;
    return length;
}

/* a loose sweep's helpers, which these sweeps don't take */
void vector_sum(const NJS_VECTOR *first, const NJS_VECTOR *second,
                NJS_VECTOR *out)
{
    assert(0);
}

void vector_diff(const NJS_VECTOR *first, const NJS_VECTOR *second,
                 NJS_VECTOR *out)
{
    assert(0);
}

void njPrintC(Int loc, const char *s)
{
}

void njDrawTriangle3D(NJS_POINT3COL *p, Int n, Uint32 attr)
{
}

/* a flat triangle around the ball's x and z */
static void flat(struct polygon *polygon)
{
    polygon->vertex[0].x = -100.0F;
    polygon->vertex[0].z = -100.0F;
    polygon->vertex[1].x = 100.0F;
    polygon->vertex[1].z = -100.0F;
    polygon->vertex[2].z = 100.0F;
}

static void sweep_fills_contacts(void)
{
    static struct polygon polygon;
    static struct polygon *near[POLYGON_CONTACTS + 2];
    static struct collision_mesh mesh;
    static NJS_OBJECT object;
    struct polygon_ball ball = {0};
    int i;

    flat(&polygon);
    for (i = 0; i < POLYGON_CONTACTS + 2; i++) {
        near[i] = &polygon;
    }
    mesh.object = &object;
    mesh.near = near;
    mesh.near_count = POLYGON_CONTACTS + 2;
    collision_mesh_list = &mesh;
    ball.radius = 2.0F;
    ball.pos.y = 1.0F;
    ball.speed.y = -0.5F;
    depth = 0;
    assert(polygon_sweep(&ball, &object, 0, FALSE));
    assert(ball.count == POLYGON_CONTACTS);
    assert(depth == 0);
}

static void near_list_fills(void)
{
    static struct polygon polygons[NEAR_POLYGONS];
    static struct collision_mesh full;
    static struct collision_mesh left;
    static NJS_OBJECT objects[2];
    static struct world_object entries[2];
    struct polygon_ball ball = {0};
    int i;

    for (i = 0; i < NEAR_POLYGONS; i++) {
        flat(&polygons[i]);
        polygons[i].radius2 = 1.0F;
        polygons[i].next = i + 1 < NEAR_POLYGONS ? &polygons[i + 1] : NULL;
        polygons[i].prev = i > 0 ? &polygons[i - 1] : NULL;
    }
    full.object = &objects[0];
    full.polygons = &polygons[0];
    full.last = &polygons[NEAR_POLYGONS - 1];
    full.next = &left;
    left.object = &objects[1];
    left.polygons = &polygons[0];
    left.last = &polygons[NEAR_POLYGONS - 1];
    /* the part an earlier call gave it */
    left.near = &near_polygons[NEAR_POLYGONS - 5];
    left.near_count = 5;
    collision_mesh_list = &full;
    entries[0].object = &objects[0];
    entries[1].object = &objects[1];
    world_objects = entries;
    world_count = 2;
    ball.radius = 2.0F;
    assert(polygon_collect_near(&ball) == NEAR_POLYGONS);
    assert(full.near == near_polygons && full.near_count == NEAR_POLYGONS);
    assert(left.near == NULL && left.near_count == 0);
}

int main(void)
{
    sweep_fills_contacts();
    near_list_fills();
    return 0;
}
