/* the messenger's draw in a split frame's first picture and in an ordinary
 * one. the step reads SEEN and clears it. the first picture leaves SEEN
 * clear, as the first step left it, where the ordinary picture sets it. a
 * messenger out of view sets it in neither. SOURCE is shared/messenger.c */
#include <assert.h>
#include <string.h>

#include SOURCE

#include "tests/stages/object_world.h"

int present_first;
struct game_state game_state;
struct task_work *player_work[PLAYER_SLOTS];
int camera_current_index;
Bool objects_fog_off;
struct light lights[LIGHTS];

/* the messenger's art, which the draw reads and draws */
NJS_TEXLIST messenger_texlist;
NJS_CNK_OBJECT messenger_body[1];
NJS_CNK_OBJECT messenger_propeller;
NJS_CNK_OBJECT messenger_face_lights[1];
NJS_CNK_OBJECT messenger_winding_key[1];
NJS_CNK_OBJECT messenger_head;
NJS_CNK_OBJECT messenger_left_arm[1];
NJS_CNK_OBJECT messenger_right_arm[1];
NJS_CNK_OBJECT messenger_right_foot[1];
NJS_CNK_OBJECT messenger_left_foot[1];
struct trail_style messenger_trail_style;
struct model_build messenger_builds[MESSENGER_BUILDS];
Sint32 messenger_built;
NJS_DIRECT_HEAD *messenger_white_face_build;
NJS_CNK_OBJECT shadow_object;

/* what sphere_in_front answers */
static Bool in_front;

Bool sphere_in_front(NJS_POINT3 *center, Float radius, Float *depth)
{
    *depth = 0.0F;
    return in_front;
}

/* the matrix the draw keeps lies on its stack, at an address a host pointer
 * doesn't keep in a Uint32, so no matrix call here reads or writes one */
void njGetMatrix(NJS_MATRIX *m)
{
}

void njMultiMatrix(NJS_MATRIX *md, NJS_MATRIX *ms)
{
}

void njScale(NJS_MATRIX *m, Float sx, Float sy, Float sz)
{
}

void njScaleEx(NJS_VECTOR *v)
{
}

Bool matrix_load_parent(void)
{
    return TRUE;
}

void trail_draw(struct trail_style *style, struct trail *trail, NJS_POINT3 *pos)
{
}

void njFogDisable(void)
{
}

void njFogEnable(void)
{
}

void njColorBlendingMode(Int target, Int mode)
{
}

void njSetDirectLightIntensity(Float inten, Float ambient)
{
}

void njCnkSetEasyLightIntensity(Float inten, Float ambient)
{
}

void njCnkSetSimpleLightIntensity(Float inten, Float ambient)
{
}

void njSetDirectLightColor(Float r, Float g, Float b)
{
}

void njCnkSetEasyLightColor(Float r, Float g, Float b)
{
}

void njCnkSetSimpleLightColor(Float r, Float g, Float b)
{
}

void light_apply(int index)
{
}

void draw_control_set(Uint32 bits)
{
}

void draw_control_clear(Uint32 bits)
{
}

void njCnkModDrawObject(NJS_CNK_OBJECT *object)
{
}

void njCnkEasyDrawModel(NJS_CNK_MODEL *model)
{
}

void njDirectDrawObject(NJS_DIRECT_HEAD *model)
{
}

void model_draw_colored(NJS_CNK_MODEL *model, Uint32 color)
{
}

/* the messenger's submode after a draw in a picture first says, from
 * submode */
static Sint8 drawn(struct task *task, Sint8 submode, int first)
{
    task->work->submode = submode;
    present_first = first;
    messenger_draw(task);
    return task->work->submode;
}

int main(void)
{
    static struct task_work work;
    static struct task task;
    static struct messenger messenger;
    int first;

    task.work = &work;
    task.extra.p = &messenger;
    for (first = FALSE; first <= TRUE; first++) {
        in_front = TRUE;
        assert(drawn(&task, 0, first) == (first ? 0 : SEEN));
        assert(drawn(&task, SEEN, first) == SEEN);
        in_front = FALSE;
        assert(drawn(&task, 0, first) == 0);
    }
    return 0;
}
