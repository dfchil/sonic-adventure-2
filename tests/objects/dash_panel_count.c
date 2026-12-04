/* a dash panel's two draws in a split frame's first picture and in an
 * ordinary one. the first picture leaves the count UNK_00 as it was, and the
 * ordinary picture adds UNK_00_STEP. test_objects.py builds it */
#include <assert.h>

#include "shared/dash_panel.c"

int present_first;
struct game_state game_state;
NJS_TEXLIST dash_panel_texlist;
NJS_TEXLIST dash_panel_anim_texlist;
NJS_CNK_MODEL dash_panel_model;
NJS_CNK_MODEL dash_panel_anim_model;
NJS_CNK_OBJECT dash_panel_object;
NJS_CNK_OBJECT dash_panel_anim_object;
struct texture_anim dash_panel_texture_anim;

Bool sphere_in_front_no_depth(NJS_POINT3 *center, Float radius)
{
    (void)center, (void)radius;
    return TRUE;
}

Bool njPushMatrixEx(void)
{
    return TRUE;
}

Bool njPopMatrixEx(void)
{
    return TRUE;
}

void draw_control_set(Uint32 bits)
{
    (void)bits;
}

void draw_control_clear(Uint32 bits)
{
    (void)bits;
}

void njTranslateEx(NJS_VECTOR *v)
{
    (void)v;
}

void njRotateX(NJS_MATRIX *m, Angle ang)
{
    (void)m, (void)ang;
}

void njRotateY(NJS_MATRIX *m, Angle ang)
{
    (void)m, (void)ang;
}

void njRotateZ(NJS_MATRIX *m, Angle ang)
{
    (void)m, (void)ang;
}

Sint32 njSetTexture(NJS_TEXLIST *texlist)
{
    (void)texlist;
    return 1;
}

void texture_anim_apply(NJS_CNK_MODEL *model, struct texture_anim *anim,
                        Uint32 time)
{
    (void)model, (void)anim, (void)time;
}

void njCnkEasyDrawModel(NJS_CNK_MODEL *model)
{
    (void)model;
}

void njDirectDrawObject(NJS_DIRECT_HEAD *model)
{
    (void)model;
}

/* draw task by draw in a first picture, then in an ordinary one, and check
 * the count after each */
static void check(void (*draw)(struct task *task), struct task *task)
{
    UNK_00(task) = 0;
    present_first = TRUE;
    draw(task);
    assert(UNK_00(task) == 0);
    present_first = FALSE;
    draw(task);
    assert(UNK_00(task) == UNK_00_STEP);
}

int main(void)
{
    static struct task_work work;
    static struct task task;

    task.work = &work;
    check(dash_panel_draw, &task);
    check(dash_panel_draw_built, &task);
    return 0;
}
