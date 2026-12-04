/* the event's camera in a split frame's first picture. njCameraMotion stands
 * the camera further along x at each scene frame, so a still entity that the
 * last frame's picture saw lies beyond the cull at the first picture's frame.
 * the first picture culls it by its own camera, and event_draw_step then
 * puts cull_origin back, so the frame's second step leaves the entity's
 * afterimage the kind the last frame's picture gave, as shipped.
 * test_loader.py builds it with the source's data stubbed */
#include <assert.h>
#include <math.h>
#include <string.h>

#include "event/scene.c"

int present_first;
NJS_CAMERA _nj_motion_camera_;
struct event_repeat event_repeats[EVENT_SLOTS];

/* the camera's x at a scene frame, and how far behind the camera's cull
 * point the entity stands at the first scene frame */
#define CAMERA_SPEED 1000.0F
#define ENTITY_BEHIND (CULL_RADIUS - 100.0F)
#define FIRST_FRAME 10.0F

static NJS_CNK_OBJECT object;
static struct event_entity entity;
/* the kind the last afterimage took, the afterimages made, and the kind the
 * last picture drew the entity by */
static enum event_draw_kind afterimage_kind;
static int afterimages;
static enum event_draw_kind picture_kind;

void njCameraMotion(NJS_CAMERA *camera, NJS_MOTION *motion, Float frame)
{
    (void)camera, (void)motion;
    memset(&_nj_motion_camera_, 0, sizeof(_nj_motion_camera_));
    _nj_motion_camera_.px = frame * CAMERA_SPEED;
    _nj_motion_camera_.vz = -1.0F;
}

void njSetCamera(NJS_CAMERA *camera)
{
    (void)camera;
}

void event_editor_set_camera(void)
{
}

void vector_sum(const NJS_VECTOR *first, const NJS_VECTOR *second,
                NJS_VECTOR *out)
{
    out->x = first->x + second->x;
    out->y = first->y + second->y;
    out->z = first->z + second->z;
}

void look_angles(NJS_VECTOR *dir, Angle *ax, Angle *ay)
{
    (void)dir;
    *ax = 0;
    *ay = 0;
}

Float njScalor(NJS_VECTOR *v)
{
    return (Float)sqrt((v->x * v->x) + (v->y * v->y) + (v->z * v->z));
}

Bool event_motion_position(NJS_MOTION *motion, int frame, NJS_POINT3 *pos)
{
    (void)motion, (void)frame, (void)pos;
    return FALSE;
}

void event_afterimage_start(struct event_afterimage *pose)
{
    afterimage_kind = pose->kind;
    afterimages++;
}

void event_fog_select(Sint32 scene)
{
    (void)scene;
}

int event_texture_frame(struct event_texture_set *sets, Sint32 texture,
                        Sint32 frame)
{
    (void)sets, (void)texture, (void)frame;
    return 0;
}

void njPrintD(Int loc, Int val, Int digit)
{
    (void)loc, (void)val, (void)digit;
}

void event_movie_draw(void)
{
}

/* the pictures' draws: the scene task's set_camera, and the kind the
 * entity draws by under its camera */
void task_draw_all(void)
{
    set_camera();
    picture_kind = draw_kind(&entity);
}

int main(void)
{
    static struct event_scene scenes[2];
    static struct event_scene_file file;
    static NJS_CNK_OBJECT *slots[1];
    static NJS_MOTION camera_motion;
    static NJS_MOTION *cameras[1];
    static struct task task;
    NJS_POINT3 last;

    cameras[0] = &camera_motion;
    slots[0] = &object;
    entity.object = &object;
    entity.position.x = (FIRST_FRAME * CAMERA_SPEED) - ENTITY_BEHIND;
    entity.position.z = -CULL_AHEAD;
    scenes[0].frames = 1000;
    scenes[1].entities = &entity;
    scenes[1].entity_count = 1;
    scenes[1].cameras = cameras;
    scenes[1].camera_count = 1;
    scenes[1].frames = 1000;
    file.scenes = scenes;
    file.scene_count = 1;
    file.slot_objects = slots;
    event_scene_file = &file;
    event_scenes = scenes;
    event_repeats[0].active = TRUE;
    event_repeats[0].pose_frames = 10;
    event_repeats[0].emission_frames = 100;
    event_frame_step = EVENT_FRAME_STEP;
    event_frame = FIRST_FRAME - EVENT_FRAME_STEP;

    /* the last frame's step and its own picture, at FIRST_FRAME */
    scene_step(&task);
    assert(event_scene_index == 1 && event_scene_frame == FIRST_FRAME);
    task_draw_all();
    assert(picture_kind == EVENT_OBJECT);
    last = cull_origin;

    /* the frame's first step, and its first picture, which culls the entity
     * by the camera it moves to and then puts cull_origin back */
    scene_step(&task);
    assert(afterimage_kind == EVENT_OBJECT);
    present_first = TRUE;
    event_draw_step();
    present_first = FALSE;
    assert(picture_kind == EVENT_CULLED);
    assert(memcmp(&cull_origin, &last, sizeof(last)) == 0);

    /* the frame's second step culls by the last frame's picture, as shipped,
     * and the frame's own picture by its camera */
    scene_step(&task);
    assert(afterimages == 3 && afterimage_kind == EVENT_OBJECT);
    task_draw_all();
    assert(picture_kind == EVENT_CULLED);
    return 0;
}
