/* a powder trail's draw in a split frame's first picture and in an
 * ordinary one, at the camera of the trail's player. the first picture draws
 * the trail's second line and its model at the player, but keeps neither
 * the line's points nor the mode: the trail stays following, and the
 * frame's second step pulls no tip in. the frame's own picture then keeps
 * the line and closes the trail, as shipped. test_effects.py builds it with
 * the source's data stubbed */
#include <assert.h>
#include <string.h>

#include "effect/powder.c"

int present_first;
struct game_state game_state;
struct task_work *player_work[PLAYER_SLOTS];
struct player *player_records[PLAYER_SLOTS];
int camera_current_index;
NJS_CNK_OBJECT wave_object_a;
NJS_CNK_OBJECT wave_object_b;
NJS_CNK_OBJECT wave_object_c;

/* what a draw drew: its strips, with the last one's corners, and the place
 * of its last model */
static int strips;
static NJS_POLYGON_VTX drawn[WAVE_POINTS];
static int models;
static NJS_POINT3 model_at;
static NJS_POINT3 translated;

int stage_current_id(void)
{
    return STAGE_RADICAL_HIGHWAY;
}

void task_kill(struct task *task)
{
    (void)task;
    assert(!"no trail ends here");
}

void njColorBlendingMode(Int target, Int mode)
{
    (void)target, (void)mode;
}

void njDrawPolygon3DEx(NJS_POLYGON_VTX *p, Int count, Int trans)
{
    (void)trans;
    assert(count == WAVE_POINTS);
    memcpy(drawn, p, sizeof(drawn));
    strips++;
}

Bool njPushMatrixEx(void)
{
    return TRUE;
}

Bool njPopMatrixEx(void)
{
    return TRUE;
}

void njTranslateEx(NJS_VECTOR *v)
{
    translated = *v;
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

void njScale(NJS_MATRIX *m, Float sx, Float sy, Float sz)
{
    (void)m, (void)sx, (void)sy, (void)sz;
}

void njCnkEasyDrawObject(NJS_CNK_OBJECT *object)
{
    (void)object;
    model_at = translated;
    models++;
}

static int same_point(const NJS_POINT3 *a, const NJS_POINT3 *b)
{
    return a->x == b->x && a->y == b->y && a->z == b->z;
}

static int drawn_at(int i, const NJS_POINT3 *point)
{
    return drawn[i].x == point->x && drawn[i].y == point->y &&
           drawn[i].z == point->z;
}

/* a following trail of the given mode, as wave_create makes it at start, a
 * step ago: no draw has placed its second line yet, and the model draws at
 * this step's draws */
static void make_trail(struct wave *wave, int mode, const NJS_POINT3 *start)
{
    memset(wave, 0, sizeof(*wave));
    wave->mode = mode;
    wave->player = 1;
    wave->timer = WAVE_MODEL_TIMER;
    wave->color = WAVE_COLOR;
    wave->scale = 1.0F;
    wave->points[0] = *start;
    wave->points[1].x = start->x;
    wave->points[1].y = start->y + 1.0F;
    wave->points[1].z = start->z;
}

/* draw a trail of mode, whose line root is at the player's root, at player
 * 1's camera in a split frame's first picture, step it, and draw it at the
 * same camera in the frame's own picture */
static void check(int mode, const NJS_POINT3 *start, const NJS_POINT3 *root)
{
    static struct task task;
    struct wave wave;
    struct wave kept;
    NJS_POINT3 tip;

    make_trail(&wave, mode, start);
    task.extra.p = &wave;
    camera_current_index = 1;
    kept = wave;
    strips = 0;
    models = 0;

    /* the first picture keeps nothing in the trail, and draws its second
     * line and its model at the player */
    present_first = TRUE;
    wave_draw(&task);
    assert(memcmp(&wave, &kept, sizeof(wave)) == 0);
    assert(strips == 1 && models == 1);
    assert(drawn_at(0, &kept.points[0]) && drawn_at(1, &kept.points[1]));
    assert(drawn_at(2, root));
    assert(same_point(&model_at, root));
    tip.x = drawn[3].x;
    tip.y = drawn[3].y;
    tip.z = drawn[3].z;
    assert(!same_point(&tip, &kept.points[3]));

    /* the frame's second step finds the trail following, and pulls no tip
     * in */
    present_first = FALSE;
    wave_step(&task);
    assert(wave.mode == mode);
    assert(wave.timer == WAVE_MODEL_TIMER + 1);
    assert(same_point(&wave.points[1], &kept.points[1]));
    assert(same_point(&wave.points[3], &kept.points[3]));

    /* the frame's own picture keeps the second line at the player and
     * closes the trail. the player hasn't moved, so it draws the line where
     * the first picture drew it */
    wave_draw(&task);
    assert(wave.mode == WAVE_CLOSING);
    assert(same_point(&wave.points[2], root));
    assert(same_point(&wave.points[3], &tip));
    assert(strips == 2 && models == 1);
    assert(drawn_at(2, root) && drawn_at(3, &tip));
}

int main(void)
{
    static struct player record;
    static struct task_work work;
    NJS_POINT3 start = {10.0F, 20.0F, 30.0F};

    record.unk_200.x = 50.0F;
    record.unk_200.y = 20.0F;
    record.unk_200.z = 30.0F;
    record.unk_20c.x = 50.0F;
    record.unk_20c.y = 22.0F;
    record.unk_20c.z = 30.0F;
    record.unk_230.x = 50.0F;
    record.unk_230.y = 40.0F;
    record.unk_230.z = 30.0F;
    player_records[1] = &record;
    player_work[1] = &work;
    game_state.split_screen = 1;

    check(WAVE_FOLLOWING_FIRST, &start, &record.unk_200);
    check(WAVE_FOLLOWING_SECOND, &start, &record.unk_20c);
    return 0;
}
