/* A decision sees the highest slot first, even when lower slots emptied. */
#include <assert.h>
#include <string.h>
#include "chao/work.h"
#include "chao/world.h"
#include "player/player.h"
#include "system/task.h"

struct task *player_tasks[PLAYER_SLOTS];
static struct task observer, toys[32], seed, player, others[7], fruit[10],
    trees[5];
static struct chao_work work;
static struct task_work bodies[64];
static int used;

Float njDistanceP2P(NJS_POINT3 *from, NJS_POINT3 *to)
{
    assert(from->z == 0 && !to->x && !to->y && to->z > 0);
    return to->z;
}

static void put(struct task *task, int category)
{
    task->work = &bodies[used++];
    task->work->pos.z = 10;
    assert(garden_register_object(category, task, 0));
}

static void populate(void)
{
    int i;
    player_tasks[0] = &player;
    player.work = &bodies[used++];
    player.work->pos.z = 10;
    assert(garden_register_object(GARDEN_OBJECT_CHAO, &observer, 0));
    for (i = 0; i < 7; i++) {
        put(&others[i], GARDEN_OBJECT_CHAO);
    }
    for (i = 0; i < 10; i++) {
        put(&fruit[i], GARDEN_OBJECT_FRUIT);
    }
    for (i = 0; i < 5; i++) {
        put(&trees[i], i < 3 ? GARDEN_OBJECT_TREE : GARDEN_OBJECT_GARDEN_TREE);
    }
}

static void look(int count, int populated)
{
    struct chao_perception *senses = &work.perception;
    int i;

    for (i = 0; i < 32; i++) {
        toys[i].work->pos.z = i < count ? 10 : senses->sight_range;
    }
    assert(chao_notice_objects(&observer) == !!(count || populated));
    assert(senses->tail.groups.toy.count == count);
    for (i = 0; i < count; i++) {
        assert(senses->tail.all_toys.objects[i].entry ==
               toys[count - i - 1].force.p);
    }
    assert(chao_nearest_toy_task(&observer) ==
           (count ? &toys[count - 1] : NULL));
    assert(senses->player.count == populated);
    assert(senses->chao.count == 7 * populated);
    assert(senses->fruit.count == 10 * populated);
    assert(senses->tree.count == 5 * populated);
    if (populated) {
        assert(chao_visible_player_task(&observer) == &player);
        assert(chao_nearest_fruit_task(&observer) == &fruit[9]);
        assert(chao_nearest_tree_task(&observer) == &trees[2]);
        assert(senses->tree.objects[3].entry == trees[4].force.p);
    }
    if (!count) {
        assert(senses->tail.groups.sound.nearest == -1);
        for (i = 0; i < CHAO_PERCEPTION_CAPACITY; i++) {
            assert(!senses->tail.groups.sound.objects[i].entry);
            assert(!senses->tail.groups.toy.objects[i].entry);
        }
    }
}

int main(void)
{
    static const int counts[] = {0, 1, 16, 17, 32, 32, 17, 0};
    int i, populated;

    observer.work = &work.base;
    memset(&work.perception, 0xa5, sizeof(work.perception));
    chao_perception_init(&observer);
    for (i = 0; i < 32; i++) {
        put(&toys[i], GARDEN_OBJECT_TOY);
    }
    for (populated = 0; populated <= 1; populated++) {
        if (populated) {
            populate();
        }
        for (i = 0; i < 8; i++) {
            look(counts[i], populated);
        }
    }

    /* Keep slot 31 and a nearest toy beyond the first 16 results.
     * A seed takes the slot vacated by toy 16. */
    look(32, 1);
    assert(garden_unregister_object(&toys[16]));
    assert(garden_unregister_object(&toys[1]));
    put(&seed, GARDEN_OBJECT_SEED);
    seed.work->pos.z = 1;
    toys[0].work->pos.z = 2;
    assert(chao_notice_objects(&observer));
    assert(work.perception.tail.groups.toy.count == 30);
    assert(work.perception.tail.all_toys.objects[0].entry == toys[31].force.p);
    assert(chao_nearest_toy_task(&observer) == &toys[0]);
    return 0;
}
