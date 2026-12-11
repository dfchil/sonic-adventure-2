/* the simple chunk drawer's motion draws. njCnkMotionE.c compiles this text
 * again for the easy chunk drawer, with the parameters below */
#include <nj_cnk.h>
#include <nj_cnk_shape.h>
#include <nj_km.h>
#include <nj_motion.h>
#include <ninja.h>
#include <sg_xpt.h>

/* the interpolations and the shape point function a draw sets. the
 * interpolations follow its motion's spline count, and the point function its
 * shape motion's. the simple drawer looks each up in its table */
#ifndef MOTION_INT_F
#define MOTION_INT_F(spline) _nj_cnk_motion_int_f_func_table_[spline]
#endif
#ifndef MOTION_INT_A
#define MOTION_INT_A(spline) _nj_cnk_motion_int_a_func_table_[spline]
#endif
#ifndef MOTION_INT_A_OLD
#define MOTION_INT_A_OLD(spline) _nj_cnk_motion_int_a_func_table_old_[spline]
#endif
#ifndef SHAPE_INT
#define SHAPE_INT(spline) _nj_cnk_s_shape_int_func_table_[spline]
#endif

/* pose and draw object, its children and its siblings. a node with
 * NJD_EVAL_SKIP takes its own pos, ang and scl. _nj_cnk_motion_data_func_
 * poses any other */
#ifdef NONMATCHING
/* this side's walk returns whether it drew the whole tree. where the stack is
 * full, it abandons the rest of the draw and unwinds the pushes that succeeded.
 * motion keys follow depth-first object order, so going on at a sibling would
 * give it the rejected node's keys. on Dreamcast, sibling lists push once and
 * reload the parent matrix from the stack top instead of popping and pushing
 * per sibling, and when no motion callback is registered, single-child chains
 * mutate XMTRX in place with no push/pop */
static void apply_object_transform(NJS_CNK_OBJECT *object)
{
    if (object->pos[0] != 0.0F || object->pos[1] != 0.0F ||
        object->pos[2] != 0.0F) {
        njTranslateEx((NJS_VECTOR *)object->pos);
    }
    njRotateEx(object->ang, object->evalflags & NJD_EVAL_ZXY_ANG);
    if (object->scl[0] != 1.0F || object->scl[1] != 1.0F ||
        object->scl[2] != 1.0F) {
        njScaleEx((NJS_VECTOR *)object->scl);
    }
}

#ifdef DREAMCAST
static Bool draw_motion_tree(NJS_CNK_OBJECT *object);

static Bool draw_motion_children(NJS_CNK_OBJECT *object)
{
    while (object->sibling == NULL) {
        if (!(object->evalflags & NJD_EVAL_SKIP)) {
            _nj_cnk_motion_data_func_(object);
        } else {
            apply_object_transform(object);
        }
        if (object->model && !(object->evalflags & NJD_EVAL_HIDE)) {
            _njCnkSimpleDrawModel(object->model);
        }
        object = object->child;
        if (!object) {
            return TRUE;
        }
    }
    return draw_motion_tree(object);
}

static Bool draw_motion_tree(NJS_CNK_OBJECT *object)
{
    if (!njPushMatrixEx()) {
        return FALSE;
    }
    for (;;) {
        if (!(object->evalflags & NJD_EVAL_SKIP)) {
            _nj_cnk_motion_data_func_(object);
        } else {
            apply_object_transform(object);
        }
        if (_nj_cnk_motion_callback_) {
            _nj_cnk_motion_callback_(object);
        }
        if (object->model && !(object->evalflags & NJD_EVAL_HIDE)) {
            _njCnkSimpleDrawModel(object->model);
        }
        if (object->child) {
            Bool ok = _nj_cnk_motion_callback_
                          ? draw_motion_tree(object->child)
                          : draw_motion_children(object->child);

            if (!ok) {
                njPopMatrixEx();
                return FALSE;
            }
        }
        object = object->sibling;
        if (!object) {
            break;
        }
        shz_xmtrx_load_4x4((const shz_mat4x4_t *)(_nj_current_matrix_ptr_ - 1));
    }
    njPopMatrixEx();
    return TRUE;
}
#else
static Bool draw_motion_tree(NJS_CNK_OBJECT *object)
{
    do {
        if (!njPushMatrixEx()) {
            return FALSE;
        }
        if (!(object->evalflags & NJD_EVAL_SKIP)) {
            _nj_cnk_motion_data_func_(object);
        } else {
            apply_object_transform(object);
        }
        if (_nj_cnk_motion_callback_) {
            _nj_cnk_motion_callback_(object);
        }
        if (object->model && !(object->evalflags & NJD_EVAL_HIDE)) {
            _njCnkSimpleDrawModel(object->model);
        }
        if (object->child) {
            if (!draw_motion_tree(object->child)) {
                njPopMatrixEx();
                return FALSE;
            }
        }
        njPopMatrixEx();
        object = object->sibling;
    } while (object);
    return TRUE;
}
#endif
#else
static void draw_motion_tree(NJS_CNK_OBJECT *object)
{
    do {
        njPushMatrixEx();
        if (!(object->evalflags & NJD_EVAL_SKIP)) {
            _nj_cnk_motion_data_func_(object);
        } else {
            njTranslateEx((NJS_VECTOR *)object->pos);
            njRotateEx(object->ang, object->evalflags & NJD_EVAL_ZXY_ANG);
            njScaleEx((NJS_VECTOR *)object->scl);
        }
        if (_nj_cnk_motion_callback_) {
            _nj_cnk_motion_callback_(object);
        }
        if (object->model && !(object->evalflags & NJD_EVAL_HIDE)) {
            _njCnkSimpleDrawModel(object->model);
        }
        if (object->child) {
            draw_motion_tree(object->child);
        }
        njPopMatrixEx();
        object = object->sibling;
    } while (object);
}
#endif

/* pose and draw as draw_motion_tree does. a node without NJD_EVAL_SHAPE_SKIP
 * draws through _nj_cnk_shape_data_func_ instead */
#ifdef NONMATCHING
/* this side's walk returns whether it drew the whole tree, and abandons the
 * draw where the stack is full, as the motion walk above does. on Dreamcast,
 * sibling lists push once and reload from stack top between siblings, and when
 * no motion callback is registered, single-child chains mutate XMTRX in place
 * with no push/pop */
#ifdef DREAMCAST
static Bool draw_shape_tree(NJS_CNK_OBJECT *object);

static Bool draw_shape_children(NJS_CNK_OBJECT *object)
{
    while (object->sibling == NULL) {
        if (!(object->evalflags & NJD_EVAL_SKIP)) {
            _nj_cnk_motion_data_func_(object);
        } else {
            apply_object_transform(object);
        }
        if (!(object->evalflags & NJD_EVAL_SHAPE_SKIP)) {
            _nj_cnk_shape_data_func_(object);
        } else if (object->model && !(object->evalflags & NJD_EVAL_HIDE)) {
            _njCnkSimpleDrawModel(object->model);
        }
        object = object->child;
        if (!object) {
            return TRUE;
        }
    }
    return draw_shape_tree(object);
}

static Bool draw_shape_tree(NJS_CNK_OBJECT *object)
{
    if (!njPushMatrixEx()) {
        return FALSE;
    }
    for (;;) {
        if (!(object->evalflags & NJD_EVAL_SKIP)) {
            _nj_cnk_motion_data_func_(object);
        } else {
            apply_object_transform(object);
        }
        if (_nj_cnk_motion_callback_) {
            _nj_cnk_motion_callback_(object);
        }
        if (!(object->evalflags & NJD_EVAL_SHAPE_SKIP)) {
            _nj_cnk_shape_data_func_(object);
        } else if (object->model && !(object->evalflags & NJD_EVAL_HIDE)) {
            _njCnkSimpleDrawModel(object->model);
        }
        if (object->child) {
            Bool ok = _nj_cnk_motion_callback_
                          ? draw_shape_tree(object->child)
                          : draw_shape_children(object->child);

            if (!ok) {
                njPopMatrixEx();
                return FALSE;
            }
        }
        object = object->sibling;
        if (!object) {
            break;
        }
        shz_xmtrx_load_4x4((const shz_mat4x4_t *)(_nj_current_matrix_ptr_ - 1));
    }
    njPopMatrixEx();
    return TRUE;
}
#else
static Bool draw_shape_tree(NJS_CNK_OBJECT *object)
{
    do {
        if (!njPushMatrixEx()) {
            return FALSE;
        }
        if (!(object->evalflags & NJD_EVAL_SKIP)) {
            _nj_cnk_motion_data_func_(object);
        } else {
            apply_object_transform(object);
        }
        if (_nj_cnk_motion_callback_) {
            _nj_cnk_motion_callback_(object);
        }
        if (!(object->evalflags & NJD_EVAL_SHAPE_SKIP)) {
            _nj_cnk_shape_data_func_(object);
        } else if (object->model && !(object->evalflags & NJD_EVAL_HIDE)) {
            _njCnkSimpleDrawModel(object->model);
        }
        if (object->child) {
            if (!draw_shape_tree(object->child)) {
                njPopMatrixEx();
                return FALSE;
            }
        }
        njPopMatrixEx();
        object = object->sibling;
    } while (object);
    return TRUE;
}
#endif
#else
static void draw_shape_tree(NJS_CNK_OBJECT *object)
{
    do {
        njPushMatrixEx();
        if (!(object->evalflags & NJD_EVAL_SKIP)) {
            _nj_cnk_motion_data_func_(object);
        } else {
            njTranslateEx((NJS_VECTOR *)object->pos);
            njRotateEx(object->ang, object->evalflags & NJD_EVAL_ZXY_ANG);
            njScaleEx((NJS_VECTOR *)object->scl);
        }
        if (_nj_cnk_motion_callback_) {
            _nj_cnk_motion_callback_(object);
        }
        if (!(object->evalflags & NJD_EVAL_SHAPE_SKIP)) {
            _nj_cnk_shape_data_func_(object);
        } else if (object->model && !(object->evalflags & NJD_EVAL_HIDE)) {
            _njCnkSimpleDrawModel(object->model);
        }
        if (object->child) {
            draw_shape_tree(object->child);
        }
        njPopMatrixEx();
        object = object->sibling;
    } while (object);
}
#endif

void njCnkSimpleDrawMotion(NJS_CNK_OBJECT *object, NJS_MOTION *motion,
                           Float frame)
{
    if (motion) {
        if (frame >= (Float)motion->nbFrame) {
            return;
        }
        TAKE_MOTION(motion)
    } else {
        _nj_mot_data_cnt_ = 0;
        _nj_mot_spline_cnt_ = 0;
        _nj_mot_data_type_ = 0;
    }
    _nj_motion_data_info_.frame = frame;
    _nj_motion_data_info_.factor = 0;
    _nj_motion_data_info_.m = NULL;
    SET_MOTION_STEPS(object)
    _nj_motion_int_f_func_ = MOTION_INT_F(_nj_mot_spline_cnt_);
    _nj_motion_int_a_func_ = MOTION_INT_A(_nj_mot_spline_cnt_);
    njGetkmPointer();
    draw_motion_tree(object);
    njSetkmPointer();
}

void njCnkSimpleDrawShapeMotion(NJS_CNK_OBJECT *object, NJS_MOTION *motion,
                                NJS_MOTION *shape, Float frame)
{
    if (motion) {
        if (frame >= (Float)motion->nbFrame) {
            return;
        }
        TAKE_MOTION(motion)
    } else {
        _nj_mot_data_cnt_ = 0;
        _nj_mot_spline_cnt_ = 0;
        _nj_mot_data_type_ = 0;
    }
    _nj_motion_data_info_.frame = frame;
    _nj_motion_data_info_.factor = 0;
    _nj_motion_data_info_.m = NULL;
    if (shape) {
        if (frame >= (Float)shape->nbFrame) {
            return;
        }
        TAKE_SHAPE(shape)
    } else {
        _nj_mot_shape_data_type_ = 0;
        _nj_mot_shape_spline_cnt_ = 0;
        _nj_mot_shape_data_cnt_ = 0;
    }
    _nj_shape_data_info_.frame = frame;
    _nj_shape_data_info_.factor = 0;
    _nj_shape_data_info_.m = NULL;
    _nj_cnk_shape_data_func_ =
        _nj_cnk_shape_data_func_table_[_nj_mot_shape_data_cnt_];
    _nj_cnk_shape_ = SHAPE_INT(_nj_mot_shape_spline_cnt_);
    SET_MOTION_STEPS(object)
    _nj_motion_int_f_func_ = MOTION_INT_F(_nj_mot_spline_cnt_);
    _nj_motion_int_a_func_ = MOTION_INT_A(_nj_mot_spline_cnt_);
    _nj_cnk_draw_model_ = _njCnkSimpleDrawModel;
    njGetkmPointer();
    draw_shape_tree(object);
    njSetkmPointer();
}

void njCnkSimpleDrawMotionOld(NJS_CNK_OBJECT *object, NJS_MOTION *motion,
                              Float frame)
{
    if (motion) {
        if (frame >= (Float)motion->nbFrame) {
            return;
        }
        TAKE_MOTION(motion)
    } else {
        _nj_mot_data_cnt_ = 0;
        _nj_mot_spline_cnt_ = 0;
        _nj_mot_data_type_ = 0;
    }
    _nj_motion_data_info_.frame = frame;
    _nj_motion_data_info_.factor = 0;
    _nj_motion_data_info_.m = NULL;
    SET_MOTION_STEPS(object)
    _nj_motion_int_f_func_ = MOTION_INT_F(_nj_mot_spline_cnt_);
    _nj_motion_int_a_func_ = MOTION_INT_A_OLD(_nj_mot_spline_cnt_);
    njGetkmPointer();
    draw_motion_tree(object);
    njSetkmPointer();
}

void njCnkSimpleDrawShapeMotionOld(NJS_CNK_OBJECT *object, NJS_MOTION *motion,
                                   NJS_MOTION *shape, Float frame)
{
    if (motion) {
        if (frame >= (Float)motion->nbFrame) {
            return;
        }
        TAKE_MOTION(motion)
    } else {
        _nj_mot_data_cnt_ = 0;
        _nj_mot_spline_cnt_ = 0;
        _nj_mot_data_type_ = 0;
    }
    _nj_motion_data_info_.frame = frame;
    _nj_motion_data_info_.factor = 0;
    _nj_motion_data_info_.m = NULL;
    if (shape) {
        if (frame >= (Float)shape->nbFrame) {
            return;
        }
        TAKE_SHAPE(shape)
    } else {
        _nj_mot_shape_data_type_ = 0;
        _nj_mot_shape_spline_cnt_ = 0;
        _nj_mot_shape_data_cnt_ = 0;
    }
    _nj_shape_data_info_.frame = frame;
    _nj_shape_data_info_.factor = 0;
    _nj_shape_data_info_.m = NULL;
    _nj_cnk_shape_data_func_ =
        _nj_cnk_shape_data_func_table_[_nj_mot_shape_data_cnt_];
    _nj_cnk_shape_ = SHAPE_INT(_nj_mot_shape_spline_cnt_);
    SET_MOTION_STEPS(object)
    _nj_motion_int_f_func_ = MOTION_INT_F(_nj_mot_spline_cnt_);
    _nj_motion_int_a_func_ = MOTION_INT_A_OLD(_nj_mot_spline_cnt_);
    _nj_cnk_draw_model_ = _njCnkSimpleDrawModel;
    njGetkmPointer();
    draw_shape_tree(object);
    njSetkmPointer();
}
