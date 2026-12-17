/* Selecting a moving entity's drawer must leave the same Ninja entry
 * as asking for its root position, down to the two key arrays. */
#include <assert.h>
#include <string.h>

#include <nj_motion.h>
#include "event/mirror.h"

struct nj_motion_info _nj_motion_data_info_;
Uint16 _nj_mot_data_cnt_;
Uint16 _nj_mot_data_type_;
Uint16 _nj_mot_spline_cnt_;

static NJS_MOTION motion;
static int depth;
static int queries;

Bool njPushMatrix(NJS_MATRIX *m)
{
    assert(!depth && !m);
    depth++;
    return TRUE;
}

Bool njPopMatrix(Uint32 count)
{
    assert(depth == 1 && count == 1);
    depth--;
    return TRUE;
}

void njSetCnkCurrentMotion(NJS_MOTION *m, Float frame)
{
    TAKE_MOTION(m)
    _nj_motion_data_info_.frame = frame;
}

#define njSetCnkCurrentMotion unused_set_motion
#include "sdk/ninja/njCnkMotInt.c"
#undef njSetCnkCurrentMotion

static void interpolate(NJS_MKEY_F *keys, Uint32 index, Uint32 nb, Float *pos)
{
    assert(depth && nb == 1 && index == 0 && pos);
    queries++;
    pos[0] = 12.0F;
    pos[1] = 13.0F;
    pos[2] = 14.0F;
}

void (*_nj_cnk_motion_int_f_func_table_[INTERPOLATIONS])(NJS_MKEY_F *, Uint32,
                                                         Uint32, Float *) = {
    interpolate};

static void entry(int factors, void *data, void **lists, Uint32 *counts)
{
    NJS_POINT3 pos;
    int i;
    static int frames[] = {-1, 0, 1, 7, 8, 100};
    static int expected[] = {7, 0, 1, 7, 7, 7};

    motion.inp_fn = factors | NJD_MTYPE_MASK;
    motion.nbFrame = 8;
    motion.mdata = data;
    lists[0] = NULL;
    assert(!event_motion_position(&motion, 4, NULL));
    assert(_nj_motion_data_info_.mdata == NULL);
    lists[0] = &pos;
    counts[0] = 1;
    for (i = 0; i < 6; i++) {
        assert(event_motion_position(&motion, frames[i], NULL));
        assert(_nj_motion_data_info_.p == lists);
        assert(_nj_motion_data_info_.nb == counts);
        assert(_nj_motion_data_info_.frame == expected[i]);
        assert(!depth && !queries);
    }
    assert(event_motion_position(&motion, 3, &pos));
    assert(!depth && queries == 1 && pos.x == 12.0F);
    memset(&_nj_motion_data_info_, 0, sizeof(_nj_motion_data_info_));
    queries = 0;
}

int main(void)
{
    NJS_MDATA1 one;
    NJS_MDATA2 two;
    NJS_MDATA3 three;
    NJS_MDATA4 four;

    entry(1, &one, one.p, one.nb);
    entry(2, &two, two.p, two.nb);
    entry(3, &three, three.p, three.nb);
    entry(4, &four, four.p, four.nb);
    return 0;
}
