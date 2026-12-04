/* Blend a motion of three lists into itself, at frames that stop a walk of
 * keys inside its list and that wrap it. Then blend a motion of two lists into
 * one of three, and back, over two nodes, from one frame into another start:
 * each side's counts and records come from its own layout, the first key from
 * the old motion at frame, and the second from the new one at start_frame. */
#include <assert.h>
#include <stdlib.h>

#include <ninja.h>
#include <sg_xpt.h>
#include <shinobi.h>

#include "player/player.h"
#include "system/angle.h"
#include "system/util.h"

struct model_entry model_table[MODEL_SLOTS];
struct motion_entry motion_table[MOTION_SLOTS];

/* player.c's, in its 16 bits */
#define NARROW_ANGLE(ang) ((ang) = (Sint16)(ang))

void *syMalloc(Uint32 size)
{
    return calloc(1, size);
}

/* the model's nodes. the first motion moves one, the mixed ones two */
static NJS_OBJECT nodes[2];

int tree_list_nodes(NJS_OBJECT *root, NJS_OBJECT **list)
{
    assert(root == &nodes[0]);
    list[0] = &nodes[0];
    list[1] = &nodes[1];
    return 2;
}

#include "extracted.inc"
#include "util.inc"

/* a key no walk should reach */
#define POISON_FRAME 100
#define POISON_F {-50.0F, -50.0F, -50.0F}
#define POISON_A {0x4000, 0x4000, 0x4000}

/* one node's lists: a position key, an angle at frames 0, 4 and 8 of 10, and
 * a scale key. each list ends in a key no walk should reach */
static NJS_MKEY_F positions[2] = {{0, {1.0F, 2.0F, 3.0F}},
                                  {POISON_FRAME, POISON_F}};
static NJS_MKEY_A angles[4] = {{0, {0, 0, 0}},
                               {4, {0x100, 0, 0}},
                               {8, {0x200, 0, 0}},
                               {POISON_FRAME, POISON_A}};
static NJS_MKEY_F scales[2] = {{0, {1.0F, 1.0F, 1.0F}},
                               {POISON_FRAME, {9.0F, 9.0F, 9.0F}}};
static NJS_MDATA3 lists = {{positions, angles, scales}, {1, 3, 1}};
static NJS_MOTION motion = {
    &lists, 10, NJD_MTYPE_POS_0 | NJD_MTYPE_ANG_1 | NJD_MTYPE_SCL_2, 3};

/* two motions of two nodes, of two lists and of three. each node's
 * positions and angles differ from the other motion's and node's. a count
 * read from the other layout's place takes a walk to a poison key, and a
 * record of the other layout's size takes the second node's lists from the
 * first's counts */
static NJS_MKEY_F two_pos_0[3] = {
    {0, {1.0F, 1.0F, 1.0F}}, {8, {3.0F, 3.0F, 3.0F}}, {POISON_FRAME, POISON_F}};
static NJS_MKEY_A two_ang_0[3] = {
    {0, {0x100, 0, 0}}, {8, {0x300, 0, 0}}, {POISON_FRAME, POISON_A}};
static NJS_MKEY_F two_pos_1[2] = {{0, {2.0F, 2.0F, 2.0F}},
                                  {POISON_FRAME, POISON_F}};
static NJS_MKEY_A two_ang_1[2] = {{0, {0x1000, 0, 0}},
                                  {POISON_FRAME, POISON_A}};
static NJS_MDATA2 two_lists[2] = {{{two_pos_0, two_ang_0}, {2, 2}},
                                  {{two_pos_1, two_ang_1}, {1, 1}}};
static NJS_MOTION two = {two_lists, 10, NJD_MTYPE_POS_0 | NJD_MTYPE_ANG_1, 2};

static NJS_MKEY_F three_pos_0[3] = {
    {0, {5.0F, 5.0F, 5.0F}}, {4, {7.0F, 7.0F, 7.0F}}, {POISON_FRAME, POISON_F}};
static NJS_MKEY_A three_ang_0[3] = {
    {0, {0x800, 0, 0}}, {4, {0xc00, 0, 0}}, {POISON_FRAME, POISON_A}};
static NJS_MKEY_F three_scl_0[2] = {{0, {1.0F, 1.0F, 1.0F}},
                                    {POISON_FRAME, POISON_F}};
static NJS_MKEY_F three_pos_1[2] = {{0, {6.0F, 6.0F, 6.0F}},
                                    {POISON_FRAME, POISON_F}};
static NJS_MKEY_A three_ang_1[2] = {{0, {0x2000, 0, 0}},
                                    {POISON_FRAME, POISON_A}};
static NJS_MKEY_F three_scl_1[2] = {{0, {1.0F, 1.0F, 1.0F}},
                                    {POISON_FRAME, POISON_F}};
static NJS_MDATA3 three_lists[2] = {
    {{three_pos_0, three_ang_0, three_scl_0}, {2, 2, 1}},
    {{three_pos_1, three_ang_1, three_scl_1}, {1, 1, 1}}};
static NJS_MOTION three = {
    three_lists, 10, NJD_MTYPE_POS_0 | NJD_MTYPE_ANG_1 | NJD_MTYPE_SCL_2, 3};

/* the motion slots of the motions above */
#define SAME 1
#define TWO 2
#define THREE 3

/* blend from motion old at frame into motion new at start, and return the
 * blend's lists */
static NJS_MDATA3 *blend(Sint16 old, Sint16 new, Float frame, Float start)
{
    struct player_action actions[2] = {{old, 1}, {new, 1}};
    struct player_anim anim = {0};
    NJS_MDATA3 *out;

    anim.actions = actions;
    anim.current = 0;
    anim.next = 1;
    anim.frame = frame;
    anim.start_frame = start;
    anim.blend = calloc(1, sizeof(NJS_MOTION));
    anim.blend->mdata = calloc(2, sizeof(NJS_MDATA3));
    player_anim_make_blend(&anim);
    out = anim.blend->mdata;
    assert(anim.blend->inp_fn == 3);
    return out;
}

/* check a node's blend: its position and angle x at the first key and the
 * second */
static void check(NJS_MDATA3 *out, NJS_POINT3 pos_0, Angle ang_0,
                  NJS_POINT3 pos_1, Angle ang_1)
{
    NJS_MKEY_F *pos = out->p[0];
    NJS_MKEY_A *ang = out->p[1];

    assert(out->nb[0] == 2 && out->nb[1] == 2);
    assert(pos[0].key[0] == pos_0.x && pos[0].key[1] == pos_0.y &&
           pos[0].key[2] == pos_0.z);
    assert(pos[1].key[0] == pos_1.x && pos[1].key[1] == pos_1.y &&
           pos[1].key[2] == pos_1.z);
    assert(ang[0].key[0] == ang_0 && ang[1].key[0] == ang_1);
}

/* a position of three equal coordinates */
static NJS_POINT3 even(Float n)
{
    NJS_POINT3 pos = {n, n, n};

    return pos;
}

int main(void)
{
    NJS_POINT3 sole = {1.0F, 2.0F, 3.0F};
    NJS_MDATA3 *out;

    model_table[1].object = (NJS_CNK_OBJECT *)&nodes[0];
    motion_table[SAME].motion = &motion;
    motion_table[SAME].nodes = 1;
    motion_table[TWO].motion = &two;
    motion_table[TWO].nodes = 2;
    motion_table[THREE].motion = &three;
    motion_table[THREE].nodes = 2;
    /* between the angles at 4 and 8, half way. the sole position holds */
    check(blend(SAME, SAME, 6.0F, 6.0F), sole, 0x180, sole, 0x180);
    /* past the last angle, half way back to the first across the wrap */
    check(blend(SAME, SAME, 9.0F, 9.0F), sole, 0x100, sole, 0x100);
    /* two lists at frame 6, three quarters of 0 to 8, into three at start 2,
     * half of 0 to 4 */
    out = blend(TWO, THREE, 6.0F, 2.0F);
    check(&out[0], even(2.5F), 0x280, even(6.0F), 0xa00);
    check(&out[1], even(2.0F), 0x1000, even(6.0F), 0x2000);
    /* and back */
    out = blend(THREE, TWO, 2.0F, 6.0F);
    check(&out[0], even(6.0F), 0xa00, even(2.5F), 0x280);
    check(&out[1], even(6.0F), 0x2000, even(2.0F), 0x1000);
    return 0;
}
