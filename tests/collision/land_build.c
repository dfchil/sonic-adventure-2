/* The two addresses of one buffer must admit the same land builds. */
#include <assert.h>
#include <stdint.h>

#include "src/collision/world.c"

struct game_state game_state;
static Uint32 cost;
static int sizes;
static int builds;
static int fog;
static Uint32 cursor;

void njUserClipping(Int mode, NJS_POINT2 *p)
{
    assert(0);
}

void draw_control_set(Uint32 bits)
{
    assert(bits == DRAW_CONTROL_SHADOW);
}

void draw_control_clear(Uint32 bits)
{
    assert(bits == DRAW_CONTROL_SHADOW);
}

Sint32 njSetTexture(NJS_TEXLIST *list)
{
    assert(list == world_land->texlist);
    return 0;
}

void light_apply(int index)
{
    assert(index == LIGHT_LAND);
}

void njSetDirectClip(void)
{
}

void njFogDisable(void)
{
    assert(fog);
    fog = 0;
}

void njFogEnable(void)
{
    assert(!fog);
    fog = 1;
}

Uint32 njCnkDirectObjectCompileSize(NJS_CNK_OBJECT *object)
{
    sizes++;
    assert(!fog);
    return cost;
}

void *njCnkDirectObjectCompile(NJS_CNK_OBJECT *object, void *buf)
{
    builds++;
    assert((uintptr_t)buf == cursor);
    assert(!fog);
    cursor += cost;
    return (void *)(uintptr_t)cursor;
}

typedef Uint32 (*builder)(struct land_table *, Uint32);

static void check(builder build, Uint32 start, Uint32 bytes, int measured,
                  int compiled)
{
    struct land_table land = {0};
    struct land_entry entry = {0};
    NJS_OBJECT object = {0};
    Uint32 end;

    entry.object = &object;
    entry.flags = LAND_DRAWN | LAND_NO_FOG;
    land.count = 1;
    land.entries = &entry;
    world_land = &land;
    sizes = builds = 0;
    fog = 1;
    cost = bytes;
    cursor = measured ? (start + 31U) & ~31U : start;
    end = build(&land, start);
    assert(sizes == measured && builds == compiled && fog);
    assert(end == cursor);
    assert(!!(entry.flags & LAND_BUILT) == compiled);
    if (compiled) {
        assert((uintptr_t)entry.built == end - bytes);
    } else {
        assert(!entry.built);
    }
    world_land = NULL;
}

static void boundary(builder build, Uint32 limit)
{
    check(build, limit - 64, 32, 1, 1);
    check(build, limit - 64, 64, 1, 0);
    check(build, limit - 64, 96, 1, 0);
    check(build, limit - 63, 32, 1, 0);
    check(build, limit - 64, UINT32_MAX, 1, 0);
    check(build, limit, 32, 0, 0);
    check(build, limit + 32, 32, 0, 0);
    check(build, UINT32_MAX, 32, 0, 0);
}

int main(void)
{
    Uint32 view;
    int i;

    for (i = 0; i < 2; i++) {
        view = i ? 0x80000000U : 0;
        boundary(world_build_land, view | 0x0cb00000U);
        boundary(world_build_land_at_origin, view | 0x0cb00000U);
        boundary(world_build_chao_land, view | 0x0cbd0000U);
        check(world_build_chao_land, view | 0x0cafffc0U, 96, 1, 1);
    }
    return 0;
}
