/* a burst piece's draw in a split frame's first picture and in an ordinary
 * one. at an age the trail's interval divides, the first picture makes no
 * trail, and the ordinary picture makes one, at the piece's position and
 * velocity. test_loader.py builds it with the source's data stubbed */
#include <assert.h>

#include "event/model_burst.c"

int present_first;
event_particle_effect *event_particles[EVENT_PARTICLES];

/* the kind of trail the piece makes, the trails made, and the point and
 * speed the last was made at */
#define TRAIL 1
static int trails;
static NJS_POINT3 *made_at;
static NJS_VECTOR *made_speed;

static struct particle *trail_create(NJS_POINT3 *position, NJS_VECTOR *speed,
                                     Float scale)
{
    (void)scale;
    trails++;
    made_at = position;
    made_speed = speed;
    return NULL;
}

Sint32 njSetTexture(NJS_TEXLIST *texlist)
{
    (void)texlist;
    return 1;
}

Bool njPushMatrix(NJS_MATRIX *m)
{
    (void)m;
    return TRUE;
}

Bool njPopMatrix(Uint32 n)
{
    (void)n;
    return TRUE;
}

void njTranslateV(NJS_MATRIX *m, NJS_VECTOR *v)
{
    (void)m, (void)v;
}

void njRotateXYZ(NJS_MATRIX *m, Angle x, Angle y, Angle z)
{
    (void)m, (void)x, (void)y, (void)z;
}

void njScale(NJS_MATRIX *m, Float x, Float y, Float z)
{
    (void)m, (void)x, (void)y, (void)z;
}

void njCnkSimpleDrawModel(NJS_CNK_MODEL *model)
{
    (void)model;
}

int main(void)
{
    static struct event_model_burst piece;
    static struct task task;

    event_particles[TRAIL] = trail_create;
    piece.trail = TRAIL;
    piece.trail_interval = 1;
    piece.age = 0;
    task.work = (struct task_work *)&piece;
    present_first = TRUE;
    burst_draw(&task);
    assert(trails == 0);
    present_first = FALSE;
    burst_draw(&task);
    assert(trails == 1);
    assert(made_at == &piece.position && made_speed == &piece.velocity);
    return 0;
}
