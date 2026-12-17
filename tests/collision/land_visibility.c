/* A camera must get the same entries in the same order when it skips runs
 * of hidden land. Exercise the selector before any model goes to Ninja. */
#include <assert.h>
#include <stdint.h>
#include <string.h>

#include "src/collision/world.c"

struct game_state game_state;
static struct camera_place views[CAMERAS];
struct camera_place *camera_views[CAMERAS] = {views, views + 1};
int camera_current_index;
NJS_SCREEN _nj_screen_;
Float _nj_far_clip_ = 512.0F;
NJS_MATRIX _nj_unit_matrix_;
Int port_wide;

static int pushes;
static int depth;
static struct land_entry entries[3 * DRAWN_MAX];
static struct land_entry *shown[DRAWN_MAX + 1];
static struct land_table land;

Bool njPushMatrix(NJS_MATRIX *m)
{
    assert(depth == 0 && m == &_nj_unit_matrix_);
    pushes++;
    depth++;
    return TRUE;
}

Bool njPopMatrixEx(void)
{
    assert(depth == 1);
    depth--;
    return TRUE;
}

Float njSqrt(Float x)
{
    return __builtin_sqrtf(x);
}

static void start(int count, int drawn, int run)
{
    static const Sint32 masks[] = {1, 2, 0, INT32_MIN, 3};
    int i;

    world_reset();
    assert(!land_indexed);
    world_land = &land;
    world_drawn = shown;
    land.count = count;
    land.drawn = drawn;
    land.clip = 256.0F;
    land.entries = entries;
    memset(entries, 0, sizeof(entries));
    for (i = 0; i < count; i++) {
        entries[i].flags = LAND_DRAWN;
        entries[i].blocks = masks[i / run % 5];
    }
    land_index(&land);
    memset(views, 0, sizeof(views));
    views[0].pos.z = views[1].pos.z = land.clip * 0.5F;
    views[1].pos.x = 64.0F;
}

/* Both cameras face down -Z with their clip spheres centered on z = 0.
 * All these coordinates and their squares have exact Float values. */
static void check(int camera, Sint32 mask, Sint32 expected)
{
    int n = land.drawn < 0 ? land.count : land.drawn;
    int count = 0;
    int i;
    Sint32 other = game_state.land_blocks[camera ^ 1];

    camera_current_index = camera;
    game_state.land_block_mask[camera] = mask;
    pushes = 0;
    memset(shown, 0, sizeof(shown));
    world_land_list_drawn();
    assert(pushes == 1 && depth == 0);
    assert(game_state.land_blocks[camera] == expected);
    assert(game_state.land_blocks[camera ^ 1] == other);
    for (i = 0; i < n && count < DRAWN_MAX; i++) {
        struct land_entry *e = &entries[i];
        Float x = e->center.x - views[camera].pos.x;
        Float y = e->center.y;
        Float z = e->center.z;
        Float clip = e->flags & LAND_FAR ? _nj_far_clip_ : land.clip * 0.5F;
        Float reach = e->radius + clip;

        if ((e->flags & LAND_DRAWN) && (!e->blocks || (e->blocks & expected)) &&
            x * x + y * y + z * z <= reach * reach) {
            assert(shown[count] == e);
            count++;
        }
    }
    assert(world_drawn_count == count && shown[count] == NULL);
}

static void two_views(void)
{
    static char cells[] = {0, 1};
    static struct land_block_color colors[] = {{0, 1}, {1, INT32_MIN}};

    start(80, 77, 10);
    assert(land_indexed == 77);
    game_state.block_grid_loaded = TRUE;
    block_grid = cells;
    block_grid_colors = colors;
    block_grid_x = 0.0F;
    block_grid_z = 128.0F;
    block_grid_cell_x = block_grid_cell_z = 64.0F;
    block_grid_rows = 1;
    block_grid_columns = 2;
    block_grid_bits = 8;
    check(0, -1, 1);
    check(1, -1, INT32_MIN);

    /* Security Hall can hide an entry without changing its block mask. */
    entries[0].flags = 0;
    entries[1].center.x = -128.0F;
    entries[2].center.y = 129.0F;
    entries[3].center.z = 132.0F;
    entries[3].radius = 4.0F;
    entries[4].center.x = 100.0F;
    entries[4].center.z = 100.0F;
    check(0, -1, 1);
    entries[0].flags = LAND_DRAWN;
    entries[2].flags |= LAND_FAR;
    check(0, 3, 1);
    check(1, 3, 0);
    land.drawn = -1;
    check(0, 1, 1);
}

/* With round-to-nearest on the host, rounding the x square before
 * adding it admits the first sphere. Rounding the camera offset before
 * adding the position loses the second. */
static void tangents(void)
{
    start(1, -1, 1);
    land.clip = 3000.0F;
    camera_current_index = 0;
    views[0].pos.z = 1500.0F;
    entries[0].center.x = 177.477112F;
    entries[0].center.y = 1489.46362F;
    world_land_list_drawn();
    assert(world_drawn_count == 0);
    views[0].pos.x = 2000.0F;
    views[0].pos.z = 0.0F;
    views[0].ang.y = 118;
    entries[0].center.x = 483.03064F;
    entries[0].center.y = 0.0F;
    entries[0].center.z = -1499.90393F;
    world_land_list_drawn();
    assert(world_drawn_count == 1 && shown[0] == entries);
}

int main(void)
{
    start(0, 0, 1);
    check(0, 3, 3);
    two_views();

    /* Split runs at 255, skip whole runs and stop inside a visible one. */
    start(3 * DRAWN_MAX, -1, 512);
    assert(land_indexed == land.count);
    check(0, -1, -1);
    check(1, 2, 2);
    check(0, 0, 0);

    /* Reuse the same addresses with new masks. Fill the last slot,
     * then exceed the limit by one run. */
    start(4 * LAND_RUNS, -1, 4);
    assert(land_indexed == land.count);
    check(0, 1, 1);
    start(4 * (LAND_RUNS + 1), -1, 4);
    assert(!land_indexed);
    check(0, 1, 1);
    start(48, -1, 3);
    assert(!land_indexed);
    check(1, 2, 2);
    tangents();
    return 0;
}
