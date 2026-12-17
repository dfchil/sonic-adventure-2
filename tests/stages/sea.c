/* Both views must get the same vertices even if another draw has filled the
 * work area and changed the texture between them. */
#include <assert.h>
#include <string.h>

#include "draw/chunk.h"
#include "effect/particle.h"
#include "system/areas.h"

#define SIDE 11
#define POINTS (SIDE * SIDE)
#define WORDS (CHUNK_HEAD_WORDS + POINTS * CHUNK_D8_WORDS + 1)

static Sint32 scratch[WORDS];
static int blends;
static int roots;
static int binds;
static int draws;

static Uint32 blend(Uint32 from, Uint32 to, Float mix)
{
    blends++;
    return color_blend(from, to, mix);
}

#undef WORK_AREA
#define WORK_AREA scratch
#define color_blend blend
#include "stg10/sea.c"
#undef color_blend

struct game_state game_state;
NJS_CNK_OBJECT sea_object[1];
NJS_TEXLIST sea_texlist;

static Sint32 source[WORDS];
static Sint32 other[WORDS];
static Sint32 drawn[WORDS];
static Sint16 polygons[2];
static NJS_CNK_MODEL model;

Float njSqrt(Float n)
{
    roots++;
    return __builtin_sqrtf(n);
}

Float njSin(Angle angle)
{
    assert(angle == 0x4000 || angle == -0x4000);
    return angle > 0 ? 1.0F : -1.0F;
}

Sint32 njSetTexture(NJS_TEXLIST *list)
{
    assert(list == &sea_texlist);
    binds++;
    return 0;
}

void njCnkSimpleDrawModel(NJS_CNK_MODEL *m)
{
    draws++;
    assert(draws == binds && m == &model);
    assert(m->vlist != source && m->vlist != other);
    assert((Uint16)m->plist[1] == (0x8000 | ((game_state.steps / 2) % 20)));
    memcpy(drawn, m->vlist, sizeof(drawn));
}

static void draw(Sint32 *vertices, int expected_roots)
{
    int before = draws;

    memset(scratch, 0xa5, sizeof(scratch));
    polygons[1] = (Sint16)0xbfff;
    model.vlist = vertices;
    roots = blends = 0;
    sea_draw();
    assert(draws == before + 1 && model.vlist == vertices);
    assert(roots == expected_roots);
}

static void calm_views(void)
{
    Sint32 expected[WORDS];
    int i;
    int a;
    int b;
    int calls;
    Float mix;

    memcpy(expected, source, sizeof(source));
    for (game_state.steps = 0; game_state.steps <= SIDE * 50;
         game_state.steps++) {
        mix = (Float)(game_state.steps % 50) / 50;
        calls = 0;
        for (i = 0; i < POINTS; i++) {
            a = (i + (game_state.steps / 50) * SIDE) % POINTS;
            b = (a + SIDE) % POINTS;
            expected[5 + 4 * i] =
                color_blend(source[5 + 4 * a], source[5 + 4 * b], mix);
            if (mix != 0.0F && source[5 + 4 * a] != source[5 + 4 * b]) {
                calls++;
            }
        }
        draw(source, 1);
        assert(blends == calls && !memcmp(drawn, expected, sizeof(drawn)));
        draw(source, 1);
        assert(blends == calls && !memcmp(drawn, expected, sizeof(drawn)));
    }

    game_state.steps = 0;
    draw(source, 1);
    memcpy(other, source, sizeof(source));
    other[5] ^= 0xff;
    draw(other, 1);
    assert(!memcmp(drawn, other, sizeof(drawn)));
}

int main(void)
{
    struct sea_wave *wave;
    int i;

    sea_object->model = &model;
    model.plist = polygons;
    source[0] = CHUNK_D8_HEAD(POINTS);
    source[1] = CHUNK_D8_COUNT(POINTS);
    for (i = 0; i < POINTS; i++) {
        source[5 + 4 * i] = i % SIDE == 0 ? 0 : i * 0x23456789U;
    }
    source[WORDS - 1] = 0xff;
    calm_views();

    /* At the center, age one leaves half the swing. The final wave sets
     * height while all waves contribute to the tint. */
    game_state.steps = 0;
    draw(source, 1);
    for (i = 0; i < SEA_WAVES; i++) {
        wave = sea_wave_add();
        wave->age = 1;
        wave->life = 2;
        wave->rate = 0x4000;
        wave->pos.z = 2.0F * (i + 1);
        draw(source, 1 + POINTS * (i + 1));
        assert(WORD_FLOAT(drawn[3]) == (Float)(i + 1));
        assert((Uint32)drawn[5] ==
               color_blend(0, CREST_COLOR, i >= 3 ? 1.0F : (i + 1) * 0.25F));
    }
    wave->rate = -0x4000;
    draw(source, 1 + POINTS * SEA_WAVES);
    assert(WORD_FLOAT(drawn[3]) == -5.0F);
    assert((Uint32)drawn[5] == color_blend(0, CREST_COLOR, 0.75F));
    sea_waves_clear();
    draw(source, 1);
    assert(!memcmp(drawn, source, sizeof(drawn)));
    return 0;
}
