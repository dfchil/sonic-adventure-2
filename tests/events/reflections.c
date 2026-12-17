/* The two scene walks share a mirror table. Even entities that never
 * reach a mirror can change the lights or the current motion. */
#include <assert.h>
#include <nj_light_state.h>
#include "event/scene.c"

struct nj_multilight_parameters _nj_cnk_easy_multilight_buffer_mdst_;
struct nj_multilight_parameters _nj_cnk_simple_multilight_buffer_mdst_;
#define EASY _nj_cnk_easy_multilight_buffer_mdst_.modes
#define SIMPLE _nj_cnk_simple_multilight_buffer_mdst_.modes

static struct event_scene_file file;
static struct event_mirrors mirrors;
static struct event_scene scenes[2];
static NJS_CNK_OBJECT object;
static NJS_MOTION motion;
/* Keep the object pointers in the scene data. GCC 15 can otherwise
 * pool their addresses with scene.c's draw callbacks and pull the
 * whole event player into this test. */
static struct event_entity entities[2][8] = {{{&object, &motion},
                                              {&object, &motion, &motion},
                                              {&object},
                                              {&object},
                                              {&object},
                                              {&object},
                                              {&object},
                                              {&object}},
                                             {{&object},
                                              {&object},
                                              {&object},
                                              {&object},
                                              {&object},
                                              {&object},
                                              {&object},
                                              {&object}}};
static int active;
static int passes;
static int motions;
static int distances;
static int reflected;

void draw_control_set(Uint32 bits)
{
    assert(!active && bits == DRAW_CONTROL_SHADOW);
    active = TRUE;
}

void draw_control_clear(Uint32 bits)
{
    assert(active && bits == DRAW_CONTROL_SHADOW);
    active = FALSE;
    passes++;
}

Float njScalor(NJS_VECTOR *v)
{
    distances++;
    return v->x;
}

Bool event_motion_position(NJS_MOTION *m, int frame, NJS_POINT3 *pos)
{
    assert(active && m == &motion && frame == 12 && pos == NULL);
    motions++;
    return FALSE;
}

void event_mirrors_draw(enum event_draw_kind kind, int scene, int index)
{
    assert(active && mirrors.count == 1);
    if (!reflected) {
        assert(scene == 0 && index == 1 && kind == EVENT_MULTI_SHAPE);
        assert(EASY == 8 && SIMPLE == 8);
    } else {
        assert(scene == 1 && index == 2 && kind == EVENT_MODIFIER);
        assert(EASY == 64 && SIMPLE == 64);
    }
    reflected++;
}

static void switches(void)
{
    Uint32 seed = 31;
    Uint32 start;
    Uint32 easy;
    Uint32 simple;
    Uint32 flags;
    int i;
    int light;

    for (i = 0; i < 4096; i++) {
        seed = seed * 1664525U + 1013904223U;
        start = seed;
        EASY = start;
        SIMPLE = ~start;
        flags = i;
        for (light = 1; light <= 4; light++) {
            njCnkSetEasyMultiLightSwitch(light, flags & EVENT_LIGHT(light));
            njCnkSetSimpleMultiLightSwitch(light, flags & EVENT_LIGHT(light));
        }
        easy = EASY;
        simple = SIMPLE;
        EASY = start;
        SIMPLE = ~start;
        event_select_lights(flags);
        assert(EASY == easy && SIMPLE == simple);
    }
}

static void views(int count)
{
    mirrors.count = count;
    EASY = SIMPLE = 0;
    passes = reflected = motions = distances = 0;
    draw_reflections(0);
    assert(EASY == 8 && SIMPLE == 8);
    draw_reflections(1);
    assert(!active && passes == 2 && reflected == 2 * count);
    assert(EASY == 64 && SIMPLE == 64);
    assert(motions == 2);
    assert(distances == 1 + 2 * count);
}

int main(void)
{
    int scene;

    switches();
    event_scene_file = &file;
    event_scenes = file.scenes = scenes;
    file.mirrors = &mirrors;
    event_scene_frame = 12.5F;
    for (scene = 0; scene < 2; scene++) {
        scenes[scene].entities = entities[scene];
        scenes[scene].entity_count = 8;
    }
    entities[0][1].flags = EVENT_LIGHT(2) | EVENT_REFLECTED;
    entities[1][0].flags = EVENT_LIGHT(3);
    entities[1][1].flags = EVENT_REFLECTED | EVENT_SKIP_FOG;
    entities[1][2].flags = EVENT_REFLECTED | EVENT_SHADOW_VOLUME;
    entities[1][3].flags = EVENT_REFLECTED;
    entities[1][3].position.x = CULL_RADIUS;
    views(0);
    views(1);
    return 0;
}
