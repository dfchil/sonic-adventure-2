/* a shedding chaos's pieces drawn as task.c's walk draws a task's children,
 * while one of them has burst and has no draw. the draws leave the matrix
 * stack at the depth the walk gave them, never read below it, and end in
 * light_after_draw, whichever piece has burst. test_objects.py builds it */
#include <assert.h>

#include "shared/enemy_chaos.c"

NJS_TEXLIST chaos_texlist;
NJS_CNK_MODEL piece_model;
struct piece_polygons_layout piece_polygons;
struct game_state game_state;
Sint8 light_after_draw = 3;

#define PIECES 3

/* the stack's depth, as a camera leaves it, the reads of a parent below
 * its base, the pops that failed there, and the light last applied */
static int depth = 1;
static int below_base;
static int failed_pops;
static int light;

Bool njPushMatrixEx(void)
{
    depth++;
    return TRUE;
}

/* as Ninja's: a pop fails where it would leave the stack no matrix */
Bool njPopMatrixEx(void)
{
    if (depth <= 1) {
        failed_pops++;
        return FALSE;
    }
    depth--;
    return TRUE;
}

Bool matrix_load_parent(void)
{
    if (depth <= 1) {
        below_base++;
    }
    return TRUE;
}

void light_apply(int index)
{
    light = index;
}

Sint32 njSetTexture(NJS_TEXLIST *texlist)
{
    (void)texlist;
    return 1;
}

void njSetDirectClip(void)
{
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

void njCnkSimpleDrawModel(NJS_CNK_MODEL *model)
{
    (void)model;
}

void njDirectDrawObject(NJS_DIRECT_HEAD *model)
{
    (void)model;
}

void njCnkSetSimpleLightIntensity(Float inten, Float ambient)
{
    (void)inten, (void)ambient;
}

void njCnkSetSimpleLightColor(Float r, Float g, Float b)
{
    (void)r, (void)g, (void)b;
}

/* draw PIECES pieces of parent by draw, but the one at burst, which has
 * none, from the first child along next, as task.c's walk does */
static void draw_pieces(void (*draw)(struct task *task), int burst)
{
    static struct task parent;
    static struct task tasks[PIECES];
    static struct task_work works[PIECES];
    static struct piece pieces[PIECES];
    int i;

    for (i = 0; i < PIECES; i++) {
        tasks[i].parent = &parent;
        tasks[i].next = &tasks[(i + 1) % PIECES];
        tasks[i].prev = &tasks[(i + PIECES - 1) % PIECES];
        tasks[i].work = &works[i];
        tasks[i].extra.p = &pieces[i];
        tasks[i].draw = i == burst ? NULL : draw;
        PIECE_LIT(&works[i]) = i == 1;
    }
    parent.child = &tasks[0];
    light = 0;
    for (i = 0; i < PIECES; i++) {
        if (tasks[i].draw != NULL) {
            tasks[i].draw(&tasks[i]);
        }
    }
    assert(depth == 1);
    assert(below_base == 0);
    assert(failed_pops == 0);
    assert(light == light_after_draw);
}

int main(void)
{
    int burst;

    /* PIECES names no piece: none has burst */
    for (burst = 0; burst <= PIECES; burst++) {
        draw_pieces(piece_draw, burst);
        draw_pieces(piece_draw_red, burst);
    }
    return 0;
}
