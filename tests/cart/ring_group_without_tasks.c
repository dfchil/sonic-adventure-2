/* a ring group's step where the heap has tasks for only some of its rings, as
 * where a download's set entry asks for more rings than the heap holds. the
 * step makes the rings it has tasks for, each a step of the group's scl past
 * the last, then ends its own task. test_objects.py's ObjectInitFailures
 * empties each ring's step and draw, and the group's draw */
#include <assert.h>
#include <string.h>

#include "cart/objects.h"
#include "object/set.h"
#include "system/task.h"
#include "system/vector.h"

/* the rings the group asks for, and the tasks the heap has */
enum { RINGS = 4, TASKS = 2 };
static struct task rings[TASKS];
static struct task_work ring_works[TASKS];
static int created;
static struct task *destroyed;

struct task *task_create(Uint16 flags, int level,
                         void (*step)(struct task *task), const char *name)
{
    (void)flags;
    (void)level;
    (void)name;
    assert(step == cart_ring_step);
    if (created == TASKS) {
        return NULL;
    }
    rings[created].step = step;
    rings[created].work = &ring_works[created];
    return &rings[created++];
}

void task_destroy(struct task *task)
{
    destroyed = task;
}

void placement_kill(struct task *task)
{
    (void)task;
    assert(!"the group has no placement");
}

void vector_sum(const NJS_VECTOR *first, const NJS_VECTOR *second,
                NJS_VECTOR *out)
{
    out->x = first->x + second->x;
    out->y = first->y + second->y;
    out->z = first->z + second->z;
}

int main(void)
{
    struct task group;
    struct task_work work;

    memset(&group, 0, sizeof(group));
    memset(&work, 0, sizeof(work));
    group.work = &work;
    work.ang.x = RINGS;
    work.scl.x = 10.0F;
    cart_ring_group_step(&group);
    assert(created == TASKS && destroyed == &group);
    assert(ring_works[0].pos.x == 0.0F && ring_works[1].pos.x == 10.0F);
    return 0;
}
