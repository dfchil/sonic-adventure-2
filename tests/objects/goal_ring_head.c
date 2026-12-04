/* a goal Chao's draw in a split frame's first picture and in an ordinary
 * one. the first picture draws the mark over the head and leaves the head
 * and head_set as they were, for a Chao drawn before and for one never
 * drawn. the ordinary picture keeps the head's matrix in the world: the
 * motion callback gets the head's matrix, and the draw takes its starting
 * matrix back out of it. each draw takes the callback back out of Ninja.
 * test_objects.py builds it with the source's bodies stubbed */
#include <assert.h>
#include <string.h>

#include "shared/goal_ring.c"

int present_first;
Bool objects_fog_off;

/* a matrix here is a move along x, which these calls keep in current. a get
 * fills each of the matrix's 16 Floats with it, a move or a multiply adds to
 * it, and an inverse negates it. VIEW is the matrix a draw starts from, AT
 * the Chao's x in the world, and HEAD the head's x in the Chao's model */
#define VIEW 100.0F
#define AT 3.0F
#define HEAD 5.0F
/* the matrices njPushMatrixEx may hold */
#define STACK 4
static Float current;
static Float stack[STACK];
static int depth;
/* the matrix the last get outside the record got */
static Float started;
/* the record, the marks drawn, and the motion callback Ninja holds */
static struct goal_ring_chao record;
static int marks;
static void (*callback)(NJS_CNK_OBJECT *object);

/* the draw's own starting matrix lies on its stack, at an address a host
 * pointer doesn't keep in a Uint32. a get anywhere but the record keeps the
 * matrix in started, for njSetMatrix to give back */
void njGetMatrix(NJS_MATRIX *m)
{
    int i;

    if ((void *)m == (void *)&record) {
        for (i = 0; i < 16; i++) {
            record.head[i] = current;
        }
    } else {
        started = current;
    }
}

void njSetMatrix(NJS_MATRIX *md, NJS_MATRIX *ms)
{
    assert(md == NULL && (void *)ms != (void *)&record);
    current = started;
}

Bool njInvertMatrix(NJS_MATRIX *m)
{
    assert(m == NULL);
    current = -current;
    return TRUE;
}

void njMultiMatrix(NJS_MATRIX *md, NJS_MATRIX *ms)
{
    assert(md == NULL && (void *)ms == (void *)&record);
    current += record.head[0];
}

void njTranslateEx(NJS_VECTOR *v)
{
    current += v->x;
}

Bool njPushMatrixEx(void)
{
    assert(depth < STACK);
    stack[depth++] = current;
    return TRUE;
}

Bool njPopMatrixEx(void)
{
    assert(depth > 0);
    current = stack[--depth];
    return TRUE;
}

void njCnkSetMotionCallback(void (*func)(NJS_CNK_OBJECT *object))
{
    callback = func;
}

/* the motion reaches the head of the model it draws, HEAD along x */
void njCnkEasyDrawMotion(NJS_CNK_OBJECT *object, NJS_MOTION *motion,
                         Float frame)
{
    (void)motion;
    (void)frame;
    njPushMatrixEx();
    current += HEAD;
    callback(object == &chao_touched_object ? &chao_touched_head_object
                                            : &chao_head_object);
    njPopMatrixEx();
}

void particle_draw_quad(NJS_POINT3 *pos, Sint32 texture, Angle turn_x,
                        Angle turn_z, Float half_width, Float half_height,
                        Uint32 color, Sint32 flags, Float u, Float v)
{
    (void)pos, (void)texture, (void)turn_x, (void)turn_z, (void)half_width;
    (void)half_height, (void)color, (void)flags, (void)u, (void)v;
    marks++;
}

void njRotateY(NJS_MATRIX *m, Angle a)
{
    (void)m, (void)a;
}

Sint32 njSetTexture(NJS_TEXLIST *texlist)
{
    (void)texlist;
    return 1;
}

void njColorBlendingMode(Int target, Int mode)
{
    (void)target, (void)mode;
}

/* the ring's draw, which no Chao reaches */
NJS_CNK_OBJECT shadow_object;

void njFogDisable(void)
{
}

void njFogEnable(void)
{
}

void njScale(NJS_MATRIX *m, Float sx, Float sy, Float sz)
{
    (void)m, (void)sx, (void)sy, (void)sz;
}

void njScaleEx(NJS_VECTOR *v)
{
    (void)v;
}

void njCnkModDrawObject(NJS_CNK_OBJECT *object)
{
    (void)object;
}

void njCnkSimpleDrawModel(NJS_CNK_MODEL *model)
{
    (void)model;
}

/* draw the Chao of task in a picture first says, and check that the mark
 * drew, that Ninja holds no callback, and that the matrix is the one the
 * draw began with */
static void draw(struct task *task, int first)
{
    present_first = first;
    marks = 0;
    current = VIEW;
    goal_ring_draw(task);
    assert(marks == 1);
    assert(head_matrix == NULL && callback == NULL);
    assert(depth == 0 && current == VIEW);
}

/* whether each of the head's Floats is head */
static Bool head_is(Float head)
{
    int i;

    for (i = 0; i < 16; i++) {
        if (record.head[i] != head) {
            return FALSE;
        }
    }
    return TRUE;
}

int main(void)
{
    static struct task_work work;
    static struct task task;
    struct goal_ring_chao before;
    int i;

    work.ang.x = GOAL_RING_CHAO;
    work.pos.x = AT;
    task.work = &work;
    task.motion.p = &record;

    /* never drawn: the first picture leaves head_set clear */
    draw(&task, TRUE);
    assert(!record.head_set && head_is(0.0F));

    /* the ordinary picture keeps the head's matrix in the world */
    draw(&task, FALSE);
    assert(record.head_set && head_is(AT + HEAD));

    /* drawn before: the first picture leaves the head the last picture
     * kept */
    for (i = 0; i < 16; i++) {
        record.head[i] = (Float)i;
    }
    before = record;
    draw(&task, TRUE);
    assert(memcmp(&record, &before, sizeof(record)) == 0);

    /* a touched Chao's model keeps its head as well */
    TOUCHED(&work) = TRUE;
    draw(&task, FALSE);
    assert(record.head_set && head_is(AT + HEAD));
    return 0;
}
