/* an event's motion sprites through a split frame whose first step starts a
 * new scene. the first picture passes over the last scene's sprite without
 * hiding it, so the second step's new sprite takes the slot it takes with
 * no picture between, and the frame's own picture hides the last scene's
 * sprite, and a new one of its id, as shipped. tests/test_loader.py builds
 * it */
#include <assert.h>
#include <string.h>

#include "event/effect_track.c"

int present_first;
struct event_scene *event_scenes;
Float event_frame;
Float event_scene_frame;
Sint32 event_scene_index;
struct event_scene_file *event_scene_file;

/* the sprites drawn, with the last one's place */
static int drawn;
static NJS_POINT3 drawn_at;

Bool event_motion_position(NJS_MOTION *motion, int frame, NJS_POINT3 *pos)
{
    (void)motion, (void)frame;
    pos->x = 1.0F;
    pos->y = 2.0F;
    pos->z = 3.0F;
    return TRUE;
}

void njDrawSprite3D(NJS_SPRITE *sp, Int n, Uint32 attr)
{
    assert(n == 0 && attr == (NJD_SPRITE_ALPHA | NJD_SPRITE_SCALE));
    drawn_at = sp->p;
    drawn++;
}

void njColorBlendingMode(Int target, Int mode)
{
    (void)target, (void)mode;
}

void lens_flare_draw(NJS_POINT3 *pos)
{
    (void)pos;
    assert(!"no flare is on");
}

/* the two scenes, the sprites' ids, and fade pattern 1, which scales a sprite
 * that starts at frame 0 by a fifth at event frame 1, since sprite_scale
 * plays the next row's UP(5) first */
#define OLD_SCENE 1
#define NEW_SCENE 2
#define OLD_ID 5
#define NEW_ID 7
#define PATTERN 1

/* start a sprite of id in the current scene, as its effect's step does */
static void start(Sint32 id)
{
    struct event_effect effect;

    memset(&effect, 0, sizeof(effect));
    effect.kind = EVENT_MOTION_SPRITE_ON;
    effect.speed.x = PATTERN;
    effect.speed.y = id;
    effect.speed.z = 1.0F;
    start_sprite(&effect);
}

/* a split frame whose first step moves from OLD_SCENE to NEW_SCENE, with a
 * sprite of OLD_SCENE's still on, and whose second step starts a sprite of
 * id */
static void split_frame(Sint32 id)
{
    event_effects_reset();
    event_scene_index = OLD_SCENE;
    start(OLD_ID);
    assert(sprites[0].id == OLD_ID && sprites[0].scene == OLD_SCENE);
    drawn = 0;

    /* the first step, then its picture, which draws no sprite of another
     * scene and leaves its slot held */
    event_scene_index = NEW_SCENE;
    present_first = TRUE;
    event_effects_draw();
    present_first = FALSE;
    assert(drawn == 0);
    assert(sprites[0].id == OLD_ID && sprites[0].scene == OLD_SCENE);

    /* the second step takes the slot after it, as with no picture between */
    start(id);
    assert(sprites[0].id == OLD_ID);
    assert(sprites[1].id == id && sprites[1].scene == NEW_SCENE);
}

int main(void)
{
    static struct event_scene scenes[NEW_SCENE + 1];
    static NJS_MOTION *motions[1];
    static struct event_texture_size sizes[1] = {{32, 16}};
    static NJS_TEXLIST texlist;
    static struct event_scene_file file;

    scenes[NEW_SCENE].motions = motions;
    scenes[NEW_SCENE].motion_count = 1;
    file.scenes = scenes;
    file.texlist = &texlist;
    file.scene_count = NEW_SCENE;
    file.texture_sizes = sizes;
    event_scenes = scenes;
    event_scene_file = &file;
    event_frame = 1.0F;

    /* the frame's own picture hides the last scene's sprite and draws the
     * new one */
    split_frame(NEW_ID);
    event_effects_draw();
    assert(sprites[0].id == 0);
    assert(sprites[1].id == NEW_ID && drawn == 1);
    assert(drawn_at.x == 1.0F && drawn_at.y == 2.0F && drawn_at.z == 3.0F);

    /* a new sprite of the last scene's id goes with it in that picture, as
     * shipped, and draws in neither */
    split_frame(OLD_ID);
    event_effects_draw();
    assert(sprites[0].id == 0 && sprites[1].id == 0 && drawn == 0);

    /* the first picture still draws the scene's own sprites, and keeps them */
    present_first = TRUE;
    event_scene_index = NEW_SCENE;
    start(NEW_ID);
    event_effects_draw();
    present_first = FALSE;
    assert(sprites[0].id == NEW_ID && drawn == 1);
    return 0;
}
