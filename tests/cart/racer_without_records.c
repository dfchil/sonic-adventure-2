/* cart_create_racer where the heap withholds one of a racer's records: its
 * task, its kart or its collision record, as argv[1] names. the create stops
 * the game on port_stop with HEAP and the task's name. port_stop, which stops
 * the console on its crash screen, ends this program instead */
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include <ninja.h>
#include <shinobi.h>

#include "cart/kart_art.h"
#include "cart/vehicle.h"
#include "collision/collision.h"
#include "engine/dc/crash.h"
#include "player/player.h"
#include "system/task.h"

struct task_work *player_work[PLAYER_SLOTS];
/* player_markers, which the port keeps whether or not code reads it, names
 * them */
NJS_CNK_OBJECT cart_player_marker_1, cart_player_marker_2;

static struct task racer;
static struct task_work racer_work;
static struct cart_vehicle kart;
/* the record the heap withholds */
static const char *withheld;
/* the name task_create was given */
static const char *created;

struct task *task_create(Uint16 flags, int level,
                         void (*step)(struct task *task), const char *name)
{
    (void)flags;
    (void)level;
    created = name;
    if (strcmp(withheld, "task") == 0) {
        return NULL;
    }
    racer.step = step;
    racer.work = &racer_work;
    racer.name = name;
    return &racer;
}

void *syCalloc(Uint32 count, Uint32 size)
{
    assert(count == 1 && size == sizeof(kart));
    return strcmp(withheld, "kart") == 0 ? NULL : &kart;
}

Bool collision_init(struct task *task, const struct collision_shape *shapes,
                    int count, Uint8 kind)
{
    (void)shapes;
    (void)count;
    (void)kind;
    assert(task == &racer && task->motion.p == &kart);
    assert(strcmp(withheld, "collision") == 0);
    return FALSE;
}

void port_stop(const char *what, const char *name, Uint32 number)
{
    (void)number;
    assert(strcmp(what, "HEAP") == 0);
    assert(name == created);
    exit(0);
}

int main(int argc, char **argv)
{
    struct cart_start start;

    assert(argc == 2);
    withheld = argv[1];
    memset(&start, 0, sizeof(start));
    cart_create_racer(&start);
    assert(!"cart_create_racer returned without its records");
    return 1;
}
