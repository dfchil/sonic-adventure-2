/* a parked car's wreck where collision_init gives it no record, and where it
 * gives one. SOURCE is shared/parked_car.c */
#include <assert.h>
#include <string.h>

#include SOURCE

#include "tests/stages/object_world.h"

void njCalcVector(NJS_MATRIX *m, NJS_VECTOR *vs, NJS_VECTOR *vd)
{
    *vd = *vs;
}

void njRotateZXY(NJS_MATRIX *m, Angle x, Angle y, Angle z)
{
}

int main(void)
{
    static NJS_CNK_MODEL model;
    static NJS_CNK_OBJECT object = {0, &model};
    static struct collision_shape shapes[WRECK_SHAPES];
    struct car_kind kind;
    NJS_POINT3 pos = {0.0F, 0.0F, 0.0F};
    struct angles ang = {0, 0, 0};
    NJS_VECTOR spd = {0.0F, 1.0F, 0.0F};
    struct task *wreck;
    int fails;

    memset(&kind, 0, sizeof(kind));
    kind.wreck_object = &object;
    kind.shapes = shapes;
    task_init();
    for (fails = FALSE; fails <= TRUE; fails++) {
        collision_fails = fails;
        wreck = parked_car_wreck_create(&kind, &pos, &ang, &spd, &pos, &ang,
                                        CRASH_HIT, 0);
        if (fails) {
            /* without a record, the call destroys the wreck and frees its
             * record, but not its kind */
            assert(wreck == NULL && task_levels[WRECK_LEVEL] == NULL);
        } else {
            assert(wreck != NULL && wreck->work->collision != NULL);
            assert(WRECK_KIND(wreck) == &kind);
            task_destroy(wreck);
        }
        assert(heap_live == 0);
    }
    return 0;
}
