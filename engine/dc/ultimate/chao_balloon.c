/* Battle's stats balloon (chao_balloon.h): ParamFukidasiExecutor, from
 * Battle's ChaoMain. fn_59_46A44 opens it, fn_59_47350 steps it,
 * fn_59_46BE8 draws it. its sprites are Battle's (BT_CHAO_BALLOON.PRS,
 * lbl_59_data_2ABB20) on Battle's art (AL_BT_TEX_COMMON.PRS, AL_TEX_COMMON's
 * level00); its numbers are Battle's, from lbl_59_rodata_6700 to 6878 */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "chao/garden.h"
#include "chao/work.h"
#include "engine/dc/pvm.h"
#include "engine/dc/ultimate/chao_balloon.h"
#include "engine/dc/ultimate/chao_growth.h"
#include "player/player.h"
#include "sound/sound.h"
#include "system/areas.h"
#include "system/loader.h"
#include "system/task.h"

#define SPRITES 22
#define SPRITE_PLUS 10
#define SPRITE_LV 11
#define SPRITE_LEVEL_UP 12
#define SPRITE_SKILL 13 /* swim, fly, run, power, stamina */
#define SPRITE_TOP 18
#define SPRITE_NECK 19
#define SPRITE_BODY 20
#define SPRITE_BOTTOM 21
#define ART_TEXTURES 7

#define ROWS 5 /* the skills it shows */
#define ROW_PITCH 40
#define CENTER_Y 216.0F /* 6800 */
/* the garden areas' level, which an area change empties */
#define BALLOON_TASK_LEVEL 3
#define LEFT_X 120.0F /* 67DC: the balloon left of a Chao on the right */
#define RIGHT_X 520.0F /* 67FC */
#define SPLIT_X 320.0F /* 67F8 */
#define FRAME_ALPHA 0.4F /* 6808 */
#define FADE_STEP 0.1F /* 6868 */
#define FOLLOW 0.04F /* 6878 */
#define SHOW_FRAMES 180 /* once put down */
/* Battle ticks the gauge with its 0x4006; the Dreamcast's cursor sound */
#define LEVEL_UP_SOUND SOUND_CURSOR_ID

/* njDrawQuadTexture's depth: nearer the larger */
#define DEPTH 0.5F

/* a Battle sprite, as the asset holds it (little-endian words) */
struct sprite {
    Sint32 mode;
    Float width, height;
    Float u0, v0, u1, v1;
    Uint32 texlist;
    Sint32 texture;
};

enum {
    BALLOON_OFF,
    BALLOON_GROW, /* 1: its rows grow, one a frame */
    BALLOON_FADE_IN = 3,
    BALLOON_HELD, /* 4: while the player holds the Chao */
    BALLOON_SHOW, /* 5: SHOW_FRAMES once put down */
    BALLOON_FADE_OUT = 7,
    BALLOON_SHRINK = 9,
    BALLOON_DONE
};

static struct sprite sprites[SPRITES];
static NJS_TEXNAME art_names[ART_TEXTURES];
static NJS_TEXLIST art = {art_names, ART_TEXTURES};
static Bool ready;
static struct task *held_last;
static struct task *drawer; /* the task that steps and draws it */

/* a row, as Battle's +0x4c: the level and exp cells it shows, the points
 * it counts up to the Chao's, and its LEVEL UP flash */
struct row {
    Uint8 level;
    Sint8 cells;
    Uint16 points;
    int flash;
    Bool right;
    Uint16 gain;
};

static struct balloon {
    int state;
    int timer;
    int rows; /* +0x0c: drawn body rows, 0 to 5 */
    Float x, target;
    Float alpha; /* +0x20 */
    int side; /* +0x30: 1 where the balloon is on the right */
    int watch; /* +0x34 */
    int pending; /* +0x40, +0x44: a change waits, and its delay */
    int delay;
    int sound_wait; /* +0x48 */
    Bool released; /* put down before it finished opening */
    struct task *chao;
    struct row row[ROWS];
} balloon;

static Uint32 color(Float alpha, Uint32 rgb)
{
    int a = (int)(alpha * 255.0F);

    if (a < 0) {
        a = 0;
    } else if (a > 255) {
        a = 255;
    }
    return ((Uint32)a << 24) | (rgb & 0xffffff);
}

void chao_balloon_load(void)
{
    struct sprite *data;
    Sint32 size;

    ready = FALSE;
    data = loader_read_prs_alloc("BT_CHAO_BALLOON.PRS");
    if (data == NULL) {
        return;
    }
    memcpy(sprites, data, sizeof(sprites));
    loader_free(data);
    size = loader_read_prs_buffer("AL_BT_TEX_COMMON.PRS", WORK_AREA,
                                  WORK_AREA_END - WORK_AREA);
    if (size < 0 || !texture_load_pvm_memory(WORK_AREA, (Uint32)size, &art)) {
        return;
    }
    memset(&balloon, 0, sizeof(balloon));
    held_last = NULL;
    ready = TRUE;
}

void chao_balloon_release(void)
{
    if (drawer != NULL) {
        task_kill(drawer);
    }
    if (ready) {
        njReleaseTexture(&art);
    }
    ready = FALSE;
    balloon.state = BALLOON_OFF;
    balloon.chao = NULL;
    held_last = NULL;
}

void chao_balloon_close(struct task *chao)
{
    if (balloon.state == BALLOON_OFF || balloon.state >= BALLOON_FADE_OUT) {
        return;
    }
    if (chao != NULL && chao != balloon.chao) {
        return;
    }
    balloon.state = BALLOON_FADE_OUT;
    balloon.timer = 0;
}

/* a sprite at x, y: across and down as Battle's fn_59_AFC anchors it, 0
 * its center, 1 its right or bottom, -1 its left or top */
static void sprite(int index, Float x, Float y, int across, int down,
                   Float alpha, Uint32 rgb, Float depth)
{
    const struct sprite *s = &sprites[index];
    NJS_QUAD_TEXTURE q;

    if (across == 0) {
        x -= 0.5F * s->width;
    } else if (across == 1) {
        x -= s->width;
    }
    if (down == 0) {
        y -= 0.5F * s->height;
    } else if (down == 1) {
        y -= s->height;
    }
    q.x1 = x;
    q.y1 = y;
    q.x2 = x + s->width;
    q.y2 = y + s->height;
    q.u1 = s->u0;
    q.v1 = s->v0;
    q.u2 = s->u1;
    q.v2 = s->v1;
    /* each its own quad run: the gauges' polygons come between them */
    njQuadTextureStart(TRUE);
    njSetQuadTexture(s->texture, color(alpha, rgb));
    njDrawQuadTexture(&q, depth);
    njQuadTextureEnd();
}

/* a solid rectangle, as Battle's fn_59_418 */
static void rect(Float x0, Float y0, Float x1, Float y1, Float z, Uint32 argb)
{
    NJS_POLYGON_VTX v[4];

    v[0].x = v[1].x = x0;
    v[2].x = v[3].x = x1;
    v[0].y = v[2].y = y0;
    v[1].y = v[3].y = y1;
    v[0].z = v[1].z = v[2].z = v[3].z = z;
    v[0].col = v[1].col = v[2].col = v[3].col = argb;
    njDrawPolygon(v, 4, 1);
}

/* the experience gauge, Battle's fn_59_44778: ten cells of what the row
 * showed and what it has */
static void exp_gauge(Float x, Float y, Float alpha, int shown, int now)
{
    Uint32 rgb;
    int i;

    rect(x, y, x + 92.0F, y + 8.0F, DEPTH + 0.01F, color(alpha, 0x000000));
    for (i = 0; i < 10; i++) {
        if (i < shown) {
            rgb = i < now ? 0x5a5aff : 0xff0000;
        } else {
            rgb = i < now ? 0xffff00 : 0x7f7f7f;
        }
        rect(x + 2.0F + i * 9, y + 2.0F, x + 9.0F + i * 9, y + 6.0F,
             DEPTH + 0.02F, color(alpha, rgb));
    }
}

/* the points gauge, Battle's fn_59_44FD8: each thousand its own colors */
static void points_gauge(Float x, Float y, Float alpha, int points)
{
    static const Uint32 shades[] = {0x7f7f7f, 0xffff00, 0xff7f00,
                                    0xff0000, 0xff7fc4, 0xff7fc4};
    int band = points / 1000;
    Float inner = 92.0F - 4.0F;

    if (band > 4) {
        band = 4;
    }
    rect(x, y, x + 92.0F, y + 8.0F, DEPTH + 0.01F, color(alpha, 0x000000));
    rect(x + 2.0F, y + 2.0F, x + 90.0F, y + 6.0F, DEPTH + 0.02F,
         color(alpha, shades[band]));
    rect(x + 2.0F, y + 2.0F, x + 2.0F + inner * (points % 1000) / 1000.0F,
         y + 6.0F, DEPTH + 0.03F, color(alpha, shades[band + 1]));
}

/* four digits of points, Battle's fn_59_44DC0 */
static void number(Float x, Float y, Float alpha, int value)
{
    int i, place = 1000;

    for (i = 0; i < 4; i++, place /= 10) {
        sprite((value / place) % 10, x + i * 14, y, -1, -1, alpha, 0xffffff,
               DEPTH + 0.04F);
    }
}

static int cells_of(const struct chao_growth *g, int i)
{
    return (g->exp[i] + 5) / 10;
}

static void open(struct task *chao)
{
    struct chao_growth *g = chao_growth_of(chao);
    NJS_POINT3 at;
    NJS_POINT2 screen;
    int i;

    if (g == NULL) {
        return;
    }
    memset(&balloon, 0, sizeof(balloon));
    balloon.chao = chao;
    balloon.state = BALLOON_GROW;
    at = chao->work->pos;
    njProjectScreen(NULL, &at, &screen);
    if (screen.x <= SPLIT_X) {
        balloon.x = balloon.target = RIGHT_X;
        balloon.side = 1;
    } else {
        balloon.x = balloon.target = LEFT_X;
    }
    for (i = 0; i < ROWS; i++) {
        balloon.row[i].level = g->level[i];
        balloon.row[i].points =
            CHAO_WORK(chao)->profile.parameters.stats[chao_growth_dc_skill(i)];
        balloon.row[i].cells = (Sint8)cells_of(g, i);
    }
}

/* the rows count up to the Chao's own, as fn_59_47350's second half */
static void step_rows(void)
{
    struct chao_growth *g = chao_growth_of(balloon.chao);
    const struct chao_parameters *p =
        &CHAO_WORK(balloon.chao)->profile.parameters;
    Bool moved = FALSE;
    int i, points;

    if (g == NULL) {
        return;
    }
    if (balloon.sound_wait > 0) {
        balloon.sound_wait--;
    }
    for (i = 0; i < ROWS; i++) {
        struct row *r = &balloon.row[i];

        points = p->stats[chao_growth_dc_skill(i)];
        if (r->flash != 0) {
            if (++r->flash == 0x400) {
                r->flash = 0;
            }
            if ((r->flash & 7) == 0 && r->points < points) {
                r->points++;
            }
        }
        if (points < r->points) {
            r->points--;
        }
    }
    if (!balloon.pending) {
        for (i = 0; i < ROWS; i++) {
            if (balloon.row[i].level != g->level[i] ||
                balloon.row[i].cells != cells_of(g, i)) {
                balloon.pending = TRUE;
                balloon.delay = 60;
            }
        }
        return;
    }
    if (--balloon.delay != 0) {
        return;
    }
    for (i = 0; i < ROWS; i++) {
        struct row *r = &balloon.row[i];

        if (r->level < g->level[i] || r->cells < cells_of(g, i)) {
            if (++r->cells == 11) {
                r->cells = 0;
                r->level++;
                r->flash = 1;
                r->right = balloon.side;
                r->gain =
                    (Uint16)(p->stats[chao_growth_dc_skill(i)] - r->points);
            }
            moved = TRUE;
        } else if (cells_of(g, i) < r->cells) {
            r->cells--;
            moved = TRUE;
        }
    }
    if (moved) {
        sound_play(LEVEL_UP_SOUND, NULL, 0, 0);
        balloon.delay = 20;
    } else {
        balloon.pending = FALSE;
    }
}

static void step(void)
{
    NJS_POINT3 at;
    NJS_POINT2 screen;

    switch (balloon.state) {
    case BALLOON_GROW:
        if (++balloon.rows > 4) {
            balloon.rows = ROWS;
            balloon.state = BALLOON_FADE_IN;
        }
        break;
    case BALLOON_FADE_IN:
        balloon.alpha += FADE_STEP;
        if (balloon.alpha > 1.0F) {
            balloon.alpha = 1.0F;
            balloon.state = balloon.released ? BALLOON_SHOW : BALLOON_HELD;
            balloon.timer = 0;
        }
        break;
    case BALLOON_SHOW:
        if (balloon.timer++ > SHOW_FRAMES) {
            balloon.state = BALLOON_FADE_OUT;
        }
        break;
    case BALLOON_FADE_OUT:
        balloon.alpha -= FADE_STEP;
        if (balloon.alpha < 0.0F) {
            balloon.alpha = 0.0F;
            balloon.state = BALLOON_SHRINK;
        }
        break;
    case BALLOON_SHRINK:
        if (--balloon.rows < 1) {
            balloon.rows = 0;
            balloon.state = BALLOON_DONE;
        }
        break;
    case BALLOON_DONE:
        balloon.state = BALLOON_OFF;
        balloon.chao = NULL;
        return;
    }
    if (balloon.state < BALLOON_HELD || balloon.state > BALLOON_SHOW + 1) {
        return;
    }
    /* the balloon moves aside where the Chao goes under it, and closes
     * where the Chao leaves the screen */
    if (++balloon.watch > 100) {
        at = balloon.chao->work->pos;
        njProjectScreen(NULL, &at, &screen);
        if (screen.x > 450.0F && screen.x < 640.0F) {
            if (balloon.side == 1) {
                balloon.target = LEFT_X;
                balloon.side = 0;
                balloon.watch = 0;
            }
        } else if (screen.x > 0.0F && screen.x < 190.0F) {
            if (balloon.side == 0) {
                balloon.target = RIGHT_X;
                balloon.side = 1;
                balloon.watch = 0;
            }
        } else if (screen.x < 0.0F || screen.x > 640.0F) {
            balloon.state = BALLOON_FADE_OUT;
        }
    }
    balloon.x += FOLLOW * (balloon.target - balloon.x);
    step_rows();
}

static void draw(void)
{
    struct chao_growth *g;
    Float x = balloon.x, y = CENTER_Y, top, x0, y0, row_y, label_y, lift;
    int i, half;

    if (balloon.state == BALLOON_OFF) {
        return;
    }
    njSetTexture(&art);
    half =
        (balloon.rows / 2) * ROW_PITCH + (balloon.rows % 2) * (ROW_PITCH / 2);
    top = y - (Float)half;
    sprite(SPRITE_TOP, x, top - 8.0F, 0, 1, FRAME_ALPHA, 0xffffff, DEPTH);
    sprite(SPRITE_NECK, x, top, 0, 1, FRAME_ALPHA, 0xffffff, DEPTH);
    sprite(SPRITE_BOTTOM, x, y + (Float)half, 0, -1, FRAME_ALPHA, 0xffffff,
           DEPTH);
    for (i = 0; i < balloon.rows; i++) {
        sprite(SPRITE_BODY, x, top + i * ROW_PITCH, 0, -1, FRAME_ALPHA,
               0xffffff, DEPTH);
    }
    g = balloon.chao != NULL ? chao_growth_of(balloon.chao) : NULL;
    if (g == NULL || balloon.alpha <= 0.01F) {
        return;
    }
    x0 = x - 72.0F;
    y0 = y - 96.0F;
    for (i = 0; i < ROWS; i++) {
        const struct row *r = &balloon.row[i];
        int now = r->level < g->level[i] ? 10 : cells_of(g, i);

        row_y = y0 + i * ROW_PITCH;
        label_y = row_y + 20.0F;
        sprite(SPRITE_SKILL + i, x0, row_y, -1, -1, balloon.alpha, 0xffffff,
               DEPTH + 0.04F);
        sprite(SPRITE_LV, x0, label_y, -1, -1, balloon.alpha, 0xffff00,
               DEPTH + 0.04F);
        sprite(r->level / 10, x0 + 24.0F, label_y, -1, -1, balloon.alpha,
               0xffff00, DEPTH + 0.04F);
        sprite(r->level % 10, x0 + 36.0F, label_y, -1, -1, balloon.alpha,
               0xffff00, DEPTH + 0.04F);
        number(x0 + 86.0F, row_y + 5.0F, balloon.alpha, r->points);
        points_gauge(x0 + 49.0F, label_y, balloon.alpha, r->points);
        exp_gauge(x0 + 49.0F, row_y + 26.0F, balloon.alpha, r->cells, now);
        /* LEVEL UP rises beside the row, then the points it gave */
        if (r->flash > 0 && r->flash < 0x3d) {
            Float a = r->flash > 0x1e ? (0x3d - r->flash) / 30.0F : 1.0F;

            lift = (Float)((r->flash - 1) / 2);
            sprite(SPRITE_LEVEL_UP, x0 + (r->right ? -66.0F : 231.0F),
                   row_y + 5.0F - lift, 0, -1, a, 0xffff00, DEPTH + 0.05F);
        } else if (r->flash > 0x3c && r->flash < 0x79) {
            Float a = r->flash > 0x5a ? (0x79 - r->flash) / 30.0F : 1.0F;
            Float px = x0 + (r->right ? -66.0F : 231.0F);

            lift = (Float)((r->flash - 0x3d) / 2);
            sprite(SPRITE_PLUS, px - 12.0F, row_y + 5.0F - lift, 0, -1, a,
                   0xffff00, DEPTH + 0.05F);
            sprite((r->gain / 10) % 10, px, row_y + 5.0F - lift, 0, -1, a,
                   0xffff00, DEPTH + 0.05F);
            sprite(r->gain % 10, px + 12.0F, row_y + 5.0F - lift, 0, -1, a,
                   0xffff00, DEPTH + 0.05F);
        }
    }
}

static void balloon_draw(struct task *task)
{
    (void)task;
    if (ready) {
        draw();
    }
}

static void balloon_gone(struct task *task)
{
    (void)task;
    drawer = NULL;
    balloon.state = BALLOON_OFF;
    balloon.chao = NULL;
    held_last = NULL;
}

void chao_balloon_forget(struct task *chao)
{
    if (balloon.chao == chao) {
        balloon.state = BALLOON_OFF;
        balloon.chao = NULL;
    }
    if (held_last == chao) {
        held_last = NULL;
    }
}

static void balloon_step(struct task *task)
{
    (void)task;
    if (ready) {
        step();
    }
}

void chao_balloon_watch(struct task *chao)
{
    int area = chao_current_area();
    Bool held = (chao->work->flags & WORK_HELD_BY_PLAYER) != 0;

    if (!ready || !chao_growth_active()) {
        return;
    }
    /* one task steps and draws the balloon, made with the first Chao */
    if (drawer == NULL) {
        drawer =
            task_create(0, BALLOON_TASK_LEVEL, balloon_step, "ParamFukidasi");
        if (drawer == NULL) {
            return;
        }
        drawer->draw = balloon_draw;
        drawer->destructor = balloon_gone;
    }
    if (held && held_last != chao) {
        held_last = chao;
        if (area >= CHAO_AREA_NEUTRAL && area <= CHAO_AREA_DARK) {
            open(chao);
        }
    } else if (!held && held_last == chao) {
        held_last = NULL;
        if (balloon.chao == chao && balloon.state <= BALLOON_HELD) {
            if (balloon.state == BALLOON_HELD) {
                balloon.state = BALLOON_SHOW;
                balloon.timer = 0;
            } else {
                balloon.released = TRUE;
            }
        }
    }
}
