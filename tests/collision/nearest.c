/* Two equal distances can lead to opposite ends of a rail or turn the
 * player toward different tasks. Check the place and the task as well. */
#include <assert.h>
#include <math.h>

#include "collision/collision.h"
#include "stage/path.h"
#include "system/task.h"

Float njUnitVector(NJS_VECTOR *v)
{
    Float length = __builtin_sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);
    assert(length > 0);
    v->x /= length;
    v->y /= length;
    v->z /= length;
    return length;
}

static Float distance_between(NJS_POINT3 a, NJS_POINT3 b)
{
    Float x = a.x - b.x;
    Float y = a.y - b.y;
    Float z = a.z - b.z;
    Float square = x * x + y * y + z * z;

    return square < 0.025F ? 0.0F : __builtin_sqrtf(square);
}

/* The two ends are the only contenders. The middle segment stays ten
 * units above the query. */
static void endpoints(int layout, Float x, Float y)
{
    NJS_POINT3 origin = {0};
    NJS_POINT3 points[] = {{x, y, 0}, {x, 10, 0}, {x + 1, 10, 10}, {x, 0, 0}};
    struct path_point slopes[4] = {0};
    struct path_up_point ups[4] = {0};
    struct path path = {0};
    NJS_POINT3 on;
    Float along;
    Float first = distance_between(origin, points[0]);
    int i;

    path.flags = layout;
    path.count = 4;
    path.points = layout == PATH_LAYOUT_UPS ? (void *)ups : (void *)slopes;
    for (i = 0; i < 4; i++) {
        slopes[i].pos = ups[i].pos = points[i];
        if (i < 3) {
            slopes[i].length = ups[i].length =
                distance_between(points[i], points[i + 1]);
            path.length += slopes[i].length;
        }
    }
    assert(path_find_nearest(&path, &origin, &on, &along) == x);
    assert(on.x == x && on.z == 0);
    assert(on.y == (first == x ? y : 0.0F));
    assert(along == (first == x ? 0.0F : path.length));
}

static void rails(int layout)
{
    struct path_point slopes[3] = {0};
    struct path_up_point ups[3] = {0};
    struct path path = {0};
    NJS_POINT3 query = {0.08F, 0, 0};
    NJS_POINT3 on;
    Float along;
    unsigned int index;
    struct path_sample sample = {0};
    int i;

    for (i = 1; i <= 63; i++) {
        endpoints(layout, 2.8125F, i * 0.000025F);
        endpoints(layout, 90.0F, i * 0.0008F);
    }
    path.flags = layout;
    path.count = 2;
    path.points = layout == PATH_LAYOUT_UPS ? (void *)ups : (void *)slopes;
    slopes[1].pos.x = ups[1].pos.x = 10;
    path.length = slopes[0].length = ups[0].length = 10;
    for (i = 1; i <= 200; i++) {
        query.y = i * 0.001F;
        assert(path_find_nearest(&path, &query, &on, &along) ==
               distance_between(query, ((NJS_POINT3){query.x, 0, 0})));
        assert(along == 0 && __builtin_fabsf(on.x - query.x) < 0.000001F);
    }

    /* An empty span contributes neither a candidate nor distance. */
    slopes[0].length = ups[0].length = 0;
    slopes[1].length = ups[1].length = 10;
    slopes[2].pos.x = ups[2].pos.x = 20;
    path.count = 3;
    query.x = 5;
    query.y = 0;
    assert(path_find_nearest(&path, &query, &on, &along) == 5);
    assert(on.x == 10 && along == 0);

    slopes[0].pos.x = ups[0].pos.x = 10;
    query.x = 10.5F;
    assert(path_find_nearest(&path, &query, &on, &along) == 0);
    assert(on.x == query.x && along == 0.5F);
    ups[1].up.y = ups[2].up.y = 1;
    assert(path_segment_at(&path, 0, &index) && index == 1);
    sample.distance = along;
    assert(path_get_sample(&path, &sample));
    assert(__builtin_fabsf(sample.pos.x - query.x) < 0.001F);
    slopes[0].pos.x = ups[0].pos.x = 0;
    query.x = 5;
    path.flags |= PATH_CLOSED;
    slopes[2].length = ups[2].length = 20;
    path.length = 30;
    assert(path_find_nearest(&path, &query, NULL, &along) == 0);
    assert(along == 25);
    assert(path_find_nearest(&path, &query, &on, NULL) == 0);
    assert(on.x == 5);
    for (path.count = 0; path.count < 2; path.count++) {
        along = -1;
        path_find_nearest(&path, &query, &on, &along);
        assert(along == -1 && !path_get_sample(&path, &sample));
    }
}

static void hits(void)
{
    struct task tasks[3] = {0};
    struct task_work work[3] = {0};
    struct collision_work records[3] = {0};
    struct collision_shape shapes[3] = {0};
    struct task *winner;
    int i;
    int j;

    for (i = 0; i < 3; i++) {
        tasks[i].work = &work[i];
        work[i].collision = &records[i];
        records[i].shapes = &shapes[i];
        shapes[i].id = 7;
    }
    records[0].normal.x = 1;
    records[0].normal.z = -1;
    collision_reset(&tasks[0]);
    assert(records[0].normal.x == 0 && records[0].normal.z == 0);
    records[0].hits[0].hit_shape = records[0].hits[1].hit_shape = 0;
    records[0].hits[0].task = &tasks[1];
    records[0].hits[1].task = &tasks[2];
    work[1].pos.z = 0.125F;
    work[2].pos.z = 0.05F;
    assert(collision_nearest(tasks) == &tasks[1]);
    assert(collision_nearest_within(tasks, 0, 0) == &tasks[1]);
    assert(collision_nearest_with_id(tasks, 7) == &tasks[1]);
    shapes[1].id = -1;
    assert(collision_nearest_with_id(tasks, 255) == &tasks[1]);
    assert(collision_nearest_with_id_within(tasks, 0, 0, 7) == &tasks[2]);
    shapes[1].id = 7;
    work[1].pos.z = -0.125F;
    assert(collision_nearest_within(tasks, 0, 0) == &tasks[2]);
    work[1].pos.z = 0.125F;

    for (i = 0; i < 2; i++) {
        winner = &tasks[i + 1];
        records[1].kind = i ? COLLISION_ITEM : COLLISION_PLAYER;
        records[2].kind = COLLISION_PLAYER;
        assert(collision_nearest_player(tasks) == winner);
        assert(collision_nearest_player_within(tasks, 0, 0) == winner);
        records[1].kind = i ? COLLISION_PLAYER : COLLISION_ITEM;
        records[2].kind = COLLISION_ENEMY;
        assert(collision_nearest_item_or_enemy(tasks) == winner);
        assert(collision_nearest_item_or_enemy_within(tasks, 0, 0) == winner);
        records[1].kind = i ? COLLISION_PLAYER : COLLISION_OBJECT;
        records[2].kind = COLLISION_OBJECT_MUTUAL;
        assert(collision_nearest_object(tasks) == winner);
        assert(collision_nearest_object_within(tasks, 0, 0) == winner);
        records[1].kind = i ? COLLISION_PLAYER : COLLISION_PICKUP;
        records[2].kind = COLLISION_PICKUP_TARGET;
        assert(collision_nearest_pickup(tasks) == winner);
        assert(collision_nearest_pickup_within(tasks, 0, 0) == winner);
        records[1].kind = i ? COLLISION_PLAYER : COLLISION_UNK_9;
        records[2].kind = COLLISION_UNK_9;
        assert(collision_nearest_unk_9(tasks) == winner);
        assert(collision_nearest_unk_9_within(tasks, 0, 0) == winner);
    }

    work[1].pos.x = work[2].pos.x = 2.8125F;
    work[1].pos.z = 0.00075F;
    work[2].pos.z = 0;
    assert(collision_nearest(tasks) == &tasks[1]);
    work[1].pos.x = work[2].pos.x = 0;
    for (i = 1; i <= 200; i++) {
        work[1].pos.z = i * 0.001F;
        for (j = 1; j <= 200; j++) {
            work[2].pos.z = j * 0.001F;
            winner = distance_between(work[0].pos, work[2].pos) <
                             distance_between(work[0].pos, work[1].pos)
                         ? &tasks[2]
                         : &tasks[1];
            assert(collision_nearest_with_id_within(tasks, 0, 0, 7) == winner);
        }
    }
}

int main(void)
{
    rails(PATH_LAYOUT_SLOPES);
    rails(PATH_LAYOUT_UPS);
    hits();
    return 0;
}
