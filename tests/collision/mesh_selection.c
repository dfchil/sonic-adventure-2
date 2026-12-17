/* The order in which collision_mesh_update queues objects and frees meshes.
 * A duplicate world entry can add a mesh. Only the first decides which old
 * meshes stay. */
#include <assert.h>

#include "collision/polygon.c"

struct collision_mesh *collision_mesh_list;
struct world_object *world_objects;
Sint16 world_count;

static struct collision_mesh *freed[MESHES];
static int frees;

void collision_mesh_free(struct collision_mesh *mesh)
{
    assert(frees < MESHES);
    freed[frees++] = mesh;
    mesh->next = NULL;
}

int main(void)
{
    static NJS_OBJECT a, b, c, d;
    static NJS_OBJECT *objects[MESHES];
    static Uint32 flags[MESHES];
    static struct collision_mesh meshes[4];
    static struct world_object entries[MESHES + 2];
    int i;

    collision_mesh_list = meshes;
    for (i = 0; i < 3; i++) {
        meshes[i].next = &meshes[i + 1];
    }
    meshes[0].object = &a;
    meshes[1].object = &b;
    meshes[2].object = &b;
    meshes[3].object = &c;
    world_objects = entries;
    entries[0].object = &a;
    entries[1].object = &b;
    entries[2].object = &c;
    world_count = 3;
    assert(mesh_select(objects, flags) == 0);
    assert(frees == 0);

    /* a moves only on its second entry. b moves on its first, so both
     * its meshes go. c is stale once. d has no mesh yet, even at its
     * second entry. */
    entries[1].flags = WORLD_MOVING | 1;
    entries[3].object = &a;
    entries[3].flags = WORLD_MOVING | 3;
    entries[4].object = &b;
    entries[5].object = &c;
    entries[6].object = &d;
    entries[6].flags = 6;
    entries[7].object = &d;
    entries[7].flags = 7;
    world_count = 8;
    mesh_stale_object = &c;
    assert(mesh_select(objects, flags) == 5);
    assert(frees == 2 && freed[0] == &meshes[1] && freed[1] == &meshes[2]);
    assert(objects[0] == &b && flags[0] == (WORLD_MOVING | 1));
    assert(objects[1] == &c && flags[1] == 0 && mesh_stale_object == NULL);
    assert(objects[2] == &a && flags[2] == (WORLD_MOVING | 3));
    assert(objects[3] == &d && flags[3] == 6);
    assert(objects[4] == &d && flags[4] == 7);

    /* c first occurs past the queue's limit. it can keep a mesh there.
     * neither entry can add one there or clear the stale mark. */
    meshes[0].next = &meshes[3];
    frees = 0;
    for (i = 0; i < MESHES; i++) {
        entries[i].object = &a;
        entries[i].flags = 0;
    }
    entries[MESHES].object = &c;
    entries[MESHES + 1].object = &c;
    entries[MESHES + 1].flags = WORLD_MOVING;
    world_count = MESHES + 2;
    assert(mesh_select(objects, flags) == 0 && frees == 0);
    mesh_stale_object = &c;
    assert(mesh_select(objects, flags) == 0 && mesh_stale_object == &c);
    assert(frees == 1 && freed[0] == &meshes[3]);

    /* a full queue leaves every old mesh in place */
    meshes[0].next = NULL;
    frees = 0;
    for (i = 0; i < MESHES; i++) {
        entries[i].flags = WORLD_MOVING;
    }
    assert(mesh_select(objects, flags) == MESHES && frees == 0);

    /* a forgotten mesh has a null object. queuing the stale object
     * restores the null mark before the free loop tests that mesh. */
    meshes[0].object = NULL;
    entries[0].object = NULL;
    entries[0].flags = 0;
    entries[1].object = &c;
    entries[1].flags = 0;
    world_count = 2;
    assert(mesh_select(objects, flags) == 1 && objects[0] == &c);
    assert(frees == 1 && freed[0] == &meshes[0]);
    return 0;
}
