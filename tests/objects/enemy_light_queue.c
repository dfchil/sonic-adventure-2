/* an enemy light's draw in a split frame's first picture and in an ordinary
 * one. with no queue task, the first picture makes none: it draws the glow
 * at once and leaves the queue as it was. the ordinary picture makes the
 * task and queues the glow, which the task's draw then draws. once the task
 * is there, the first picture queues its glow too. test_objects.py builds
 * it with the source's bodies stubbed */
#include <assert.h>
#include <string.h>

#include "shared/enemy_light.c"

int present_first;
Float _nj_scr_aspect_x_ = 1.0F;

/* the one task task_create gives, the tasks made, and the glows and
 * sprites drawn, with the last glow's color and half size */
static struct task made;
static int tasks;
static int glows;
static int sprites;
static Uint32 glow_color;
static Float glow_size;
static NJS_POINT3 glow_pos;

struct task *task_create(Uint16 flags, int level,
                         void (*step)(struct task *task), const char *name)
{
    assert(flags == 0 && level == QUEUE_LEVEL);
    assert(strcmp(name, "EnemyLightPtclDrawExec") == 0);
    memset(&made, 0, sizeof(made));
    made.step = step;
    tasks++;
    return &made;
}

void njPtclSpriteStart(Sint32 texid, Uint32 col, Sint32 flag)
{
    assert(texid == 0 && flag == GLOW_TRANSLUCENT);
    glow_color = col;
}

/* parenthesized, past port.h's macro of the name */
void(njPtclDrawSprite)(NJS_POINT3 *p, Sint32 n, Float w, Float h)
{
    assert(n == 1 && w == h);
    glow_pos = *p;
    glow_size = w;
    glows++;
}

void njPtclSpriteEnd(void)
{
}

void njDrawSprite3D(NJS_SPRITE *sp, Int n, Uint32 attr)
{
    (void)sp, (void)n, (void)attr;
    sprites++;
}

void constant_material_set(Float alpha, Float red, Float green, Float blue)
{
    (void)alpha, (void)red, (void)green, (void)blue;
}

void njColorBlendingMode(Int target, Int mode)
{
    (void)target, (void)mode;
}

Sint32 njSetTexture(NJS_TEXLIST *texlist)
{
    (void)texlist;
    return 1;
}

void njFogDisable(void)
{
}

void njFogEnable(void)
{
}

/* the light's kind, and its glow's alpha, as its ALPHA of a half gives
 * it */
#define LIGHT_KIND 3
#define HALF_ALPHA 0x7f000000

int main(void)
{
    static struct task_work work;
    static struct task light;
    static struct enemy_light_glow held = {0x12345601, {1.0F, 2.0F, 3.0F}};

    light.work = &work;
    work.pos.x = 4.0F;
    work.pos.y = 5.0F;
    work.pos.z = 6.0F;
    KIND(&work) = LIGHT_KIND;
    ALPHA(&work) = 0.5F;
    SCALE(&work) = KIND_3_SCALE;

    /* a first picture with no queue task draws the glow at once, and leaves
     * the queue and its one held glow as they were */
    enemy_light_glows[0] = held;
    enemy_light_glow_count = 1;
    present_first = TRUE;
    enemy_light_draw(&light);
    assert(tasks == 0 && enemy_light_queue_task == NULL);
    assert(glows == 1 && sprites == 0);
    assert(glow_color == (HALF_ALPHA | GLOW_WHITE));
    assert(glow_size == (CELL_SIZE / 2.0F) * KIND_3_SCALE);
    assert(memcmp(&glow_pos, &work.pos, sizeof(glow_pos)) == 0);
    assert(enemy_light_glow_count == 1);
    assert(memcmp(&enemy_light_glows[0], &held, sizeof(held)) == 0);

    /* the frame's own picture makes the task and queues the glow, which the
     * task's draw draws */
    enemy_light_glow_count = 0;
    present_first = FALSE;
    enemy_light_draw(&light);
    assert(tasks == 1 && enemy_light_queue_task == &made);
    assert(made.draw == enemy_light_queue_draw);
    assert(glows == 1 && enemy_light_glow_count == 1);
    made.draw(&made);
    assert(glows == 2 && enemy_light_glow_count == 0);

    /* with the task there, a first picture queues its glow as shipped */
    present_first = TRUE;
    enemy_light_draw(&light);
    assert(tasks == 1 && glows == 2 && enemy_light_glow_count == 1);
    assert(sprites == 0);
    return 0;
}
