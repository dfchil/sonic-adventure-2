/* line_queue and the batches' draws in a split frame's first picture and in
 * the frame's own, each drawn from the batches as the steps left them. the
 * first picture keeps nothing: line_queue makes no task and adds to no
 * batch, and a batch's draw for the last camera leaves it full. each
 * camera's pass of the first picture draws what the same pass of the own
 * picture draws: a translucent or additive line or point as many times, an
 * opaque one at least once where the own picture draws it, nothing from a
 * batch where task_draw_all leaves out level 5, and a line or point that
 * finds no batch with room drawn now. test_effects.py builds it */
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "draw/lines.c"
#include "system/game_state.h"

int present_first;
Sint32 camera_active_count;
int camera_current_index;
struct game_state game_state;

/* the tasks line_queue makes, each alive until task_destroy, and the counts
 * made and destroyed */
#define TASKS_MAX 32
static struct task tasks[TASKS_MAX];
static int alive[TASKS_MAX];
static int made;
static int destroyed;

/* what a draw drew: a wide line of a run, a thin line drawn now or a point's
 * square, opaque, translucent or additive, in color, from x */
enum shape { WIDE, THIN, SQUARE };
enum blend { OPAQUE, TRANSLUCENT, ADDITIVE };
struct drawn {
    int shape;
    int blend;
    Uint32 color;
    Float x;
};

/* the draws of each picture's passes: logs[first][camera], with first TRUE
 * for the first picture. the most passes a picture here has */
#define PASSES 2
#define LOG_MAX 8192
static struct drawn logs[2][PASSES][LOG_MAX];
static int log_counts[2][PASSES];
/* the log a pass draws into, or null outside a pass */
static struct drawn *log_at;
static int *log_count;
/* the destination's blending, and the run a start opened: its shape, its
 * blend and its color */
static int destination = NJD_COLOR_BLENDING_INVSRCALPHA;
static int in_run;
static int run_shape;
static int run_blend;
static Uint32 run_color;

/* the calls each pass of a picture makes. the line or point of the i-th
 * runs from x = i */
#define CALLS_MAX 512
struct call {
    enum line_kind kind;
    Uint32 color;
};
static struct call calls[CALLS_MAX];
static int call_count;

struct task *task_create(Uint16 flags, int level,
                         void (*step)(struct task *task), const char *name)
{
    int slot;

    (void)flags;
    assert(level == BATCH_LEVEL);
    assert(strcmp(name, "DrawLine3DExec") == 0);
    for (slot = 0; alive[slot]; slot++) {
        assert(slot + 1 < TASKS_MAX);
    }
    made++;
    memset(&tasks[slot], 0, sizeof(tasks[slot]));
    tasks[slot].step = step;
    tasks[slot].name = name;
    alive[slot] = TRUE;
    return &tasks[slot];
}

void task_destroy(struct task *task)
{
    destroyed++;
    if (task->destructor != NULL) {
        task->destructor(task);
    }
    alive[task - tasks] = FALSE;
}

void *syMalloc(Uint32 size)
{
    return malloc(size);
}

void syFree(void *block)
{
    free(block);
}

int player_character(int slot)
{
    (void)slot;
    return 0;
}

int player_near(NJS_POINT3 *pos, Float range)
{
    (void)pos, (void)range;
    return FALSE;
}

void njSetConstantMaterial(NJS_ARGB *material)
{
    (void)material;
}

void njFogDisable(void)
{
}

void njFogEnable(void)
{
}

void njColorBlendingMode(Int target, Int mode)
{
    if (target == NJD_DESTINATION_COLOR) {
        destination = mode;
    }
}

/* the blend a translucent start or draw takes, by the destination's */
static int blend_now(void)
{
    return destination == NJD_COLOR_BLENDING_ONE ? ADDITIVE : TRANSLUCENT;
}

static void log_draw(int shape, int blend, Uint32 color, Float x)
{
    assert(log_at != NULL);
    assert(*log_count < LOG_MAX);
    log_at[*log_count].shape = shape;
    log_at[*log_count].blend = blend;
    log_at[*log_count].color = color;
    log_at[*log_count].x = x;
    (*log_count)++;
}

void njDrawLine3D(NJS_POINT3COL *p, Int n, Uint32 attr)
{
    assert(n == 1 && p->num == LINE_POINTS);
    log_draw(THIN, attr != 0 ? blend_now() : OPAQUE, p->col[0].color,
             p->p[0].x);
}

static void run_start(int shape, int blend, Uint32 color)
{
    assert(!in_run);
    in_run = TRUE;
    run_shape = shape;
    run_blend = blend;
    run_color = color;
}

static void run_end(int shape)
{
    assert(in_run && run_shape == shape);
    in_run = FALSE;
}

void njDrawLineExStartOpaque(Float half_width, Uint32 color)
{
    assert(half_width == LINE_HALF_WIDTH);
    run_start(WIDE, OPAQUE, color);
}

void njDrawLineExStartTrans(Float half_width, Uint32 color)
{
    assert(half_width == LINE_HALF_WIDTH);
    run_start(WIDE, blend_now(), color);
}

void njDrawLine3DExSetList(NJS_POINT3 *points, Sint32 count)
{
    Sint32 i;

    assert(in_run && run_shape == WIDE);
    assert(count % LINE_POINTS == 0);
    for (i = 0; i < count; i += LINE_POINTS) {
        log_draw(WIDE, run_blend, run_color, points[i].x);
    }
}

void njDrawLineExEnd(void)
{
    run_end(WIDE);
}

void njPtclPolygonStart(Uint32 color)
{
    run_start(SQUARE, OPAQUE, color);
}

void njPtclPolygonStartTrans(Uint32 color)
{
    run_start(SQUARE, blend_now(), color);
}

void njPtclDrawPolygon(NJS_POINT3 *p, Sint32 n, Float h)
{
    Sint32 i;

    assert(in_run && run_shape == SQUARE);
    assert(h == POINT_HALF_SIDE);
    for (i = 0; i < n; i++) {
        log_draw(SQUARE, run_blend, run_color, p[i].x);
    }
}

void njPtclPolygonEnd(void)
{
    run_end(SQUARE);
}

static void calls_clear(void)
{
    call_count = 0;
}

/* count more calls of kind in color */
static void calls_add(enum line_kind kind, Uint32 color, int count)
{
    for (; count > 0; count--) {
        assert(call_count < CALLS_MAX);
        calls[call_count].kind = kind;
        calls[call_count].color = color;
        call_count++;
    }
}

/* TRUE where task_draw_all draws level 5 for camera */
static int level_5_drawn(int camera)
{
    if (game_state.hidden_cameras == HIDDEN_CAMERA_0 && camera == 0) {
        return FALSE;
    }
    if (game_state.hidden_cameras == HIDDEN_CAMERA_1 && camera == 1) {
        return FALSE;
    }
    return game_state.hidden_cameras != (HIDDEN_CAMERA_0 | HIDDEN_CAMERA_1);
}

/* draw a picture of passes passes, the first picture where first is TRUE,
 * as stage.c's draws do: each camera's pass makes the calls, then draws the
 * batches' tasks where task_draw_all draws level 5 */
static void picture(int first, int passes)
{
    NJS_POINT3 points[2];
    NJS_COLOR colors[2];
    int camera;
    int i;

    present_first = first;
    for (camera = 0; camera < passes; camera++) {
        camera_current_index = camera;
        log_at = logs[first][camera];
        log_count = &log_counts[first][camera];
        *log_count = 0;
        for (i = 0; i < call_count; i++) {
            points[0].x = points[1].x = (Float)i;
            points[0].y = 0.0F;
            points[1].y = 1.0F;
            points[0].z = points[1].z = 0.0F;
            colors[0].color = calls[i].color;
            colors[1].color = ~calls[i].color;
            line_queue(points, colors, calls[i].kind);
        }
        if (level_5_drawn(camera)) {
            for (i = 0; i < TASKS_MAX; i++) {
                if (alive[i]) {
                    tasks[i].draw(&tasks[i]);
                }
            }
        }
    }
    present_first = FALSE;
    log_at = NULL;
}

static int drawn_order(const void *a, const void *b)
{
    const struct drawn *left = a;
    const struct drawn *right = b;

    if (left->shape != right->shape) {
        return left->shape - right->shape;
    }
    if (left->blend != right->blend) {
        return left->blend - right->blend;
    }
    if (left->color != right->color) {
        return left->color < right->color ? -1 : 1;
    }
    if (left->x != right->x) {
        return left->x < right->x ? -1 : 1;
    }
    return 0;
}

/* sort a pass's log and keep one of each opaque draw that repeats. it
 * returns the count left */
static int log_settle(struct drawn *log, int count)
{
    int kept = 0;
    int i;

    qsort(log, count, sizeof(*log), drawn_order);
    for (i = 0; i < count; i++) {
        if (kept != 0 && log[i].blend == OPAQUE &&
            drawn_order(&log[i], &log[kept - 1]) == 0) {
            continue;
        }
        log[kept++] = log[i];
    }
    return kept;
}

/* the count of camera's draws in the picture, the first where first is
 * TRUE, of shape and blend in color */
static int tally(int first, int camera, int shape, int blend, Uint32 color)
{
    int count = 0;
    int i;

    for (i = 0; i < log_counts[first][camera]; i++) {
        if (logs[first][camera][i].shape == shape &&
            logs[first][camera][i].blend == blend &&
            logs[first][camera][i].color == color) {
            count++;
        }
    }
    return count;
}

/* TRUE where each picture's pass of camera drew the same */
static int passes_same(int camera)
{
    int first_count = log_settle(logs[TRUE][camera], log_counts[TRUE][camera]);
    int own_count = log_settle(logs[FALSE][camera], log_counts[FALSE][camera]);
    int i;

    if (first_count != own_count) {
        return FALSE;
    }
    for (i = 0; i < first_count; i++) {
        if (drawn_order(&logs[TRUE][camera][i], &logs[FALSE][camera][i]) != 0) {
            return FALSE;
        }
    }
    return TRUE;
}

/* the batches' tasks' steps, which free the batches left empty */
static void steps(void)
{
    int i;

    for (i = 0; i < TASKS_MAX; i++) {
        if (alive[i]) {
            tasks[i].step(&tasks[i]);
        }
    }
}

/* TRUE where no batch has a task */
static int no_tasks(void)
{
    int batch;

    for (batch = 0; batch < BATCHES; batch++) {
        if (line_batch_tasks[batch] != NULL) {
            return FALSE;
        }
    }
    return TRUE;
}

/* a split frame of passes passes from the batches as they stand: its first
 * picture, which keeps nothing, then its own picture and the steps. the
 * logs keep each picture's draws, unsettled */
static void frame(int passes)
{
    static Uint32 kept[BATCH_WORDS * BATCHES];
    struct task *kept_tasks[BATCHES];
    int kept_made = made;
    int kept_destroyed = destroyed;

    game_state.total_steps += 2;
    memcpy(kept, line_batches, sizeof(kept));
    memcpy(kept_tasks, line_batch_tasks, sizeof(kept_tasks));
    picture(TRUE, passes);
    assert(made == kept_made && destroyed == kept_destroyed);
    assert(memcmp(kept, line_batches, sizeof(kept)) == 0);
    assert(memcmp(kept_tasks, line_batch_tasks, sizeof(kept_tasks)) == 0);
    picture(FALSE, passes);
    steps();
}

/* a split frame as frame draws it, whose cameras' passes each draw the same
 * in both pictures */
static void frame_same(int passes)
{
    int camera;

    frame(passes);
    for (camera = 0; camera < passes; camera++) {
        assert(passes_same(camera));
    }
}

int main(void)
{
    int i;

    line_batches_alloc();
    assert(line_batches != NULL);
    camera_active_count = 2;

    /* two cameras, and a line or point of each kind, two of an opaque and
     * of an additive kind. the own picture's batches draw camera 0's
     * calls once, and camera 1's twice, as the batches empty only after
     * camera 1: the first picture draws a translucent or additive line or
     * point once for camera 0 and twice for camera 1, an opaque one once */
    calls_clear();
    calls_add(LINE_OPAQUE, 0xff102030, 2);
    calls_add(LINE_TRANSLUCENT, 0x80405060, 1);
    calls_add(LINE_ADDITIVE, 0xff708090, 2);
    calls_add(POINT_OPAQUE, 0xffa0b0c0, 1);
    calls_add(POINT_TRANSLUCENT, 0x80d0e0f0, 1);
    calls_add(POINT_ADDITIVE, 0xff112233, 1);
    frame(2);
    assert(tally(TRUE, 0, WIDE, ADDITIVE, 0xff708090) == 2);
    assert(tally(FALSE, 0, WIDE, ADDITIVE, 0xff708090) == 2);
    assert(tally(TRUE, 1, WIDE, ADDITIVE, 0xff708090) == 4);
    assert(tally(FALSE, 1, WIDE, ADDITIVE, 0xff708090) == 4);
    assert(tally(TRUE, 1, WIDE, TRANSLUCENT, 0x80405060) == 2);
    assert(tally(TRUE, 1, SQUARE, TRANSLUCENT, 0x80d0e0f0) == 2);
    assert(tally(TRUE, 1, SQUARE, ADDITIVE, 0xff112233) == 2);
    assert(tally(TRUE, 1, WIDE, OPAQUE, 0xff102030) == 2);
    assert(tally(FALSE, 1, WIDE, OPAQUE, 0xff102030) == 4);
    assert(tally(TRUE, 1, SQUARE, OPAQUE, 0xffa0b0c0) == 1);
    assert(tally(TRUE, 1, THIN, ADDITIVE, 0xff708090) == 0);
    assert(passes_same(0) && passes_same(1));
    assert(made == 6 && destroyed == 6 && no_tasks());

    /* a pose: one pass, for camera 0, which game_state.hidden_cameras
     * holds. task_draw_all leaves out the batches, which fill and never
     * empty, as camera 0 isn't the last. neither picture draws until no
     * batch has room, and then both draw each line and point now */
    game_state.hidden_cameras = HIDDEN_CAMERA_0;
    calls_clear();
    calls_add(LINE_ADDITIVE, 0xff708090, 100);
    calls_add(POINT_OPAQUE, 0xffa0b0c0, 50);
    frame_same(1);
    assert(log_counts[TRUE][0] == 0 && log_counts[FALSE][0] == 0);
    for (i = 0; i < 21; i++) {
        frame_same(1);
    }
    assert(tally(FALSE, 0, THIN, ADDITIVE, 0xff708090) == 100);
    assert(tally(FALSE, 0, SQUARE, OPAQUE, 0xffa0b0c0) == 50);
    /* the pose ends: both cameras draw the full batches, and the last
     * empties them */
    game_state.hidden_cameras = 0;
    frame_same(2);
    assert(no_tasks());

    /* the same with no camera hidden: one pass draws the batches, which
     * still never empty */
    for (i = 0; i < 22; i++) {
        frame_same(1);
    }
    assert(tally(FALSE, 0, THIN, ADDITIVE, 0xff708090) == 100);
    frame_same(2);
    assert(no_tasks());

    /* more colors than batches: in each pass the eighth color's batch is
     * the last, and the two colors after it draw now */
    calls_clear();
    for (i = 0; i < 10; i++) {
        calls_add(LINE_ADDITIVE, 0xff000000 + i, 1);
    }
    frame_same(2);
    assert(tally(TRUE, 1, THIN, ADDITIVE, 0xff000009) == 1);
    assert(tally(TRUE, 1, WIDE, ADDITIVE, 0xff000007) == 2);

    /* a batch that fills in camera 1's pass, with no batch free: its lines
     * past the room are drawn now there, and once more by the batch, which
     * took them in camera 0's pass */
    calls_clear();
    for (i = 0; i < 7; i++) {
        calls_add(POINT_ADDITIVE, 0xff000000 + i, 1);
    }
    calls_add(LINE_ADDITIVE, 0xff708090, 200);
    frame_same(2);
    assert(tally(TRUE, 1, THIN, ADDITIVE, 0xff708090) == 144);
    assert(tally(TRUE, 1, WIDE, ADDITIVE, 0xff708090) == 256);

    /* a batch that fills in camera 0's pass: there and in camera 1's its
     * lines past the room are drawn now, and in camera 1's the batch draws
     * again the lines it took */
    calls_clear();
    for (i = 0; i < 7; i++) {
        calls_add(POINT_ADDITIVE, 0xff000000 + i, 1);
    }
    calls_add(LINE_ADDITIVE, 0xff708090, 300);
    frame_same(2);
    assert(tally(TRUE, 0, THIN, ADDITIVE, 0xff708090) == 44);
    assert(tally(TRUE, 1, THIN, ADDITIVE, 0xff708090) == 300);
    assert(tally(TRUE, 1, WIDE, ADDITIVE, 0xff708090) == 256);
    assert(no_tasks());

    line_batches_free();
    return 0;
}
