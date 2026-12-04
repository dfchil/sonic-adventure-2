/* Two moving objects to mesh where the pool has one mesh left:
 * collision_mesh_update meshes the first, makes no mesh for the second,
 * writes through no null one, and leaves the matrix stack as deep as it
 * found it. */
#include <assert.h>

#include "collision/polygon.c"

struct game_state game_state;
struct collision_mesh *collision_mesh_list;
struct world_object *world_objects;
Sint16 world_count;
NJS_MATRIX _nj_unit_matrix_;
static int allocs;
static int clears;
static int depth;
static struct collision_mesh last_mesh;

/* the pool lends one mesh, then is out of meshes */
struct collision_mesh *collision_mesh_alloc(void)
{
    allocs++;
    return allocs == 1 ? &last_mesh : NULL;
}

void collision_mesh_free(struct collision_mesh *mesh)
{
    assert(0);
}

void collision_mesh_clear_buckets(void)
{
    clears++;
}

void collision_mesh_take_buckets(struct collision_mesh *mesh)
{
    assert(mesh != NULL);
}

struct polygon *polygon_alloc(Float z)
{
    return NULL;
}

Float vector_length2(Float x, Float y, Float z)
{
    return (x * x) + (y * y) + (z * z);
}

void world_collect_near_players(void)
{
}

Bool njPushMatrix(NJS_MATRIX *m)
{
    depth++;
    return TRUE;
}

Bool njPushMatrixEx(void)
{
    depth++;
    return TRUE;
}

Bool njPopMatrixEx(void)
{
    assert(depth > 0);
    depth--;
    return TRUE;
}

void njTranslateEx(NJS_VECTOR *v)
{
}

void njRotateX(NJS_MATRIX *m, Angle ang)
{
}

void njRotateY(NJS_MATRIX *m, Angle ang)
{
}

void njRotateZ(NJS_MATRIX *m, Angle ang)
{
}

void njRotateXYZ(NJS_MATRIX *m, Angle angx, Angle angy, Angle angz)
{
}

void njScaleEx(NJS_VECTOR *v)
{
}

void njCalcPoint(NJS_MATRIX *m, NJS_POINT3 *ps, NJS_POINT3 *pd)
{
    *pd = *ps;
}

void njPrintC(Int loc, const char *s)
{
}

void njPrintColor(Uint32 c)
{
}

void njPrintD(Int loc, Int val, Int digit)
{
}

int main(void)
{
    static NJS_MODEL model;
    static NJS_OBJECT objects[2];
    static struct world_object entries[2];
    int i;

    for (i = 0; i < 2; i++) {
        objects[i].model = &model;
        objects[i].scl[0] = objects[i].scl[1] = objects[i].scl[2] = 1.0F;
        entries[i].flags = WORLD_MOVING;
        entries[i].object = &objects[i];
    }
    world_objects = entries;
    world_count = 2;
    collision_mesh_update();
    assert(allocs == 2 && clears == 1 && depth == 0);
    assert(last_mesh.object == &objects[0]);
    assert(last_mesh.flags == WORLD_MOVING);
    return 0;
}
