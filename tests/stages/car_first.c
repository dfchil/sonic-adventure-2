/* a parked car's draw and its wreck's in a split frame's first picture and
 * in an ordinary one. the first picture leaves CAR_UNSEEN, set or clear, and
 * the wreck's count of draws out of view, at each return out of view and
 * where the wreck is in view. the ordinary picture sets, clears, counts and
 * resets them. SOURCE is shared/parked_car.c, its shadow's body emptied */
#include <assert.h>
#include <string.h>

#include SOURCE

#include "tests/stages/object_world.h"

int present_first;
struct game_state game_state;
NJS_TEXLIST glow_texlist;

/* what sphere_in_front answers, and the depth it gives */
static Bool in_front;
static Float front_depth;

Bool sphere_in_front(NJS_POINT3 *center, Float radius, Float *depth)
{
    *depth = front_depth;
    return in_front;
}

Float njScalor2(NJS_VECTOR *v)
{
    return (v->x * v->x) + (v->y * v->y) + (v->z * v->z);
}

void njCnkEasyDrawModel(NJS_CNK_MODEL *model)
{
}

void njDirectDrawObject(NJS_DIRECT_HEAD *object)
{
}

void model_draw_tinted(NJS_CNK_MODEL *model, Uint32 color)
{
}

void draw_control_save(void)
{
}

void draw_control_restore(void)
{
}

void draw_control_set(Uint32 control)
{
}

void draw_attr_save(void)
{
}

void draw_attr_restore(void)
{
}

void njSetConstantAttr(Uint32 and_attr, Uint32 or_attr)
{
}

/* the calls of a car's beacons, which no car here has */
Bool matrix_load_parent(void)
{
    return TRUE;
}

void njCalcVector(NJS_MATRIX *m, NJS_VECTOR *vs, NJS_VECTOR *vd)
{
    *vd = *vs;
}

void njColorBlendingMode(Int target, Int mode)
{
}

void njFogDisable(void)
{
}

void njFogEnable(void)
{
}

Float njScalor(NJS_VECTOR *v)
{
    return 0.0F;
}

void particle_draw_quad(NJS_POINT3 *pos, Sint32 texture, Angle turn_x,
                        Angle turn_z, Float half_width, Float half_height,
                        Uint32 color, Sint32 flags, Float u, Float v)
{
}

/* the car's submode after a draw in a picture first says, from submode */
static Sint8 car_drawn(struct task *task, Sint8 submode, int first)
{
    task->work->submode = submode;
    present_first = first;
    parked_car_draw(task);
    return task->work->submode;
}

/* the wreck's count after a draw in a picture first says, from 5 */
#define UNSEEN 5
static Sint32 wreck_drawn(struct task *task, int first)
{
    WRECK(task)->unseen = UNSEEN;
    present_first = first;
    parked_car_wreck_draw(task);
    return WRECK(task)->unseen;
}

int main(void)
{
    static NJS_CNK_MODEL model;
    static NJS_CNK_OBJECT object = {0, &model};
    static struct task_work work;
    static struct task task;
    static struct car car;
    static struct task_work wreck_work;
    static struct task wreck_task;
    static struct wreck wreck;
    struct car_kind *kind;
    int first;

    model.r = 10.0F;
    kind = &car_kinds[0];
    kind->object = &object;
    kind->wreck_object = &object;
    kind->build = NULL;
    kind->flags = 0;
    task.work = &work;
    task.motion.p = &car;
    wreck_task.work = &wreck_work;
    wreck_task.motion.p = &wreck;
    wreck_task.extra.p = kind;

    for (first = FALSE; first <= TRUE; first++) {
        /* past VIEW_FAR the ordinary picture sets CAR_UNSEEN */
        work.pos.z = VIEW_FAR + 1.0F;
        assert(car_drawn(&task, 0, first) == (first ? 0 : CAR_UNSEEN));
        /* in view it clears it */
        work.pos.z = 0.0F;
        assert(car_drawn(&task, CAR_UNSEEN, first) == (first ? CAR_UNSEEN : 0));

        /* a fading wreck out of view counts a draw */
        wreck_work.submode = WRECK_FADE;
        in_front = FALSE;
        assert(wreck_drawn(&wreck_task, first) ==
               (first ? UNSEEN : UNSEEN + 1));
        /* so does a living one */
        wreck_work.submode = 0;
        assert(wreck_drawn(&wreck_task, first) ==
               (first ? UNSEEN : UNSEEN + 1));
        /* a wreck in view starts the count again */
        in_front = TRUE;
        front_depth = LIFE_VIEW_NEAR;
        assert(wreck_drawn(&wreck_task, first) == (first ? UNSEEN : 0));
    }
    return 0;
}
