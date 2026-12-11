/* Operand-cache control and the parent of Ninja's current matrix. */
#ifndef SYSTEM_CACHE_H
#define SYSTEM_CACHE_H
#include <sg_xpt.h>

/* each returns at once */
void fun_8c0187a0(void);
void fun_8c0187b4(void);
void fun_8c018818(void);

/* Write back and invalidate both halves of the operand cache through P2. */
void cache_empty(void);

/* load the matrix below Ninja's current one on its matrix stack into
 * XMTRX, the FPU's back bank, and return TRUE. the stack stays as it is */
Bool matrix_load_parent(void);

#ifdef DREAMCAST
#ifdef NONMATCHING
/* faster: inline SH4ZAM load of the parent matrix slot below
 * _nj_current_matrix_ptr_, avoiding an out-of-line call to cache.c */
#include <ninja.h>

ZAM_INLINE Bool zam_matrix_load_parent(void)
{
    shz_xmtrx_load_4x4((const shz_mat4x4_t *)(_nj_current_matrix_ptr_ - 1));
    return TRUE;
}
ZAM_ASSERT_COMPATIBLE(matrix_load_parent);
#define matrix_load_parent() zam_matrix_load_parent()
#endif
#endif

#endif
