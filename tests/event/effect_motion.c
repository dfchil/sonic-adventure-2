/* an event's effects, each placed at the root of one of the scene's motions.
 * an effect whose motion lies past the scene's motion_count, or is null, makes
 * no particle and starts no sprite, where SEGA's places either where nothing
 * set. the last motion the scene counts still places its effect, and an off
 * acts whatever its motion. tests/test_loader.py builds it */
#include <assert.h>
#include <string.h>

#include "event/effect_track.c"

int present_first;
struct event_scene *event_scenes;
Float event_frame;
Float event_scene_frame;
Sint32 event_scene_index;
struct event_scene_file *event_scene_file;

/* the scene's motions. motion i places at (i + 1, 0, 0). the table holds a
 * motion past the two the scene counts, as the next scene's table may */
static NJS_MOTION motions[3];
static NJS_MOTION *table[3] = {&motions[0], &motions[1], &motions[2]};
static int read_motions;
static int made;
static NJS_POINT3 made_at;

Bool event_motion_position(NJS_MOTION *motion, int frame, NJS_POINT3 *pos)
{
    (void)frame;
    if (motion == NULL) {
        return FALSE;
    }
    read_motions++;
    pos->x = (Float)(motion - motions + 1);
    pos->y = pos->z = 0.0F;
    return TRUE;
}

static struct particle *make(NJS_POINT3 *pos, NJS_VECTOR *spd, Float scale)
{
    (void)spd, (void)scale;
    made_at = *pos;
    made++;
    return NULL;
}

#define PARTICLE(name)                                                         \
    struct particle *name(NJS_POINT3 *pos, NJS_VECTOR *spd, Float scale)       \
    {                                                                          \
        return make(pos, spd, scale);                                          \
    }
PARTICLE(dust_create)
PARTICLE(sparkle_create)
PARTICLE(ring_sparkle_create_long)
PARTICLE(dirt_create)
PARTICLE(burst_create_wobbling)
PARTICLE(rocket_thrust_create)
PARTICLE(white_breath_fade_create)
PARTICLE(splash_create)
PARTICLE(black_smoke_sinking_create)
PARTICLE(dust_short_create)
PARTICLE(white_breath_short_create)
PARTICLE(flame_create)
PARTICLE(warp_hole_particle_create)

void flash_manager_create(Float x, Float y, Float z, Float scale)
{
    NJS_POINT3 pos;

    pos.x = x, pos.y = y, pos.z = z;
    make(&pos, NULL, scale);
}

void njDrawSprite3D(NJS_SPRITE *sp, Int n, Uint32 attr)
{
    (void)sp, (void)n, (void)attr;
}

void njColorBlendingMode(Int target, Int mode)
{
    (void)target, (void)mode;
}

void lens_flare_draw(NJS_POINT3 *pos)
{
    (void)pos;
}

/* fire an effect of kind at motion, and return the particles it made */
static int fire(Sint8 kind, Sint8 motion)
{
    struct event_effect effect;

    memset(&effect, 0, sizeof(effect));
    effect.kind = kind;
    effect.motion = motion;
    effect.speed.y = 3.0F; /* a sprite's id */
    made = read_motions = 0;
    event_effect_fire(&effect);
    return made;
}

int main(void)
{
    static struct event_scene scenes[2];

    scenes[1].motions = table;
    scenes[1].motion_count = 2;
    event_scenes = scenes;
    event_scene_index = 1;

    /* the last motion the scene counts places the dust */
    assert(fire(1, 1) == 1 && made_at.x == 2.0F);
    /* one past it reads no motion and makes none, though the table's next
     * word names one */
    assert(fire(1, 2) == 0 && read_motions == 0);
    assert(fire(1, -1) == 0 && read_motions == 0);
    /* a null motion the scene counts makes none */
    table[0] = NULL;
    assert(fire(1, 0) == 0);
    /* the flash, through its adapter, as any particle */
    assert(fire(15, 0) == 0 && fire(15, 1) == 1 && made_at.x == 2.0F);

    /* the flare goes on at a motion, and not where none is. its off acts
     * whatever the motion */
    event_flare_off();
    fire(EVENT_FLARE_ON, 2);
    assert(!flare_on);
    fire(EVENT_FLARE_ON, 1);
    assert(flare_on && flare_position.x == 2.0F);
    fire(EVENT_FLARE_OFF, 2);
    assert(!flare_on);

    /* a sprite starts at a motion, and not where none is. its off hides it
     * whatever the motion */
    event_effects_reset();
    fire(EVENT_MOTION_SPRITE_ON, 0);
    fire(EVENT_MOTION_SPRITE_ON, 2);
    assert(sprites[0].id == 0);
    fire(EVENT_MOTION_SPRITE_ON, 1);
    assert(sprites[0].id == 3 && sprites[0].motion == 1);
    fire(EVENT_MOTION_SPRITE_OFF, 2);
    assert(sprites[0].id == 0);
    return 0;
}
