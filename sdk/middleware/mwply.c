/* the player's calls on the whole middleware. each calls the manager's
 * call of the same work: mwPlyInitSystem calls mwMngInit, and
 * mwPlyExitSystem mwMngFinish */
#include <sg_mw.h>
#include <sg_mwply.h>

#ifdef NONMATCHING
#ifdef AICAFLOW_SOUND
/* aicaflow_sound_frame, the streams' work, in dc.mk's AICAFLOW builds */
#include "engine/dc/aicaflow/aicaflow_sound.h"
#endif
#endif

/* the member exports these names, though no header of the SDK declares
 * them */
/* NOLINTBEGIN(misc-use-internal-linkage) */
void mwPlyInitSystem(void);
void mwPlyExitSystem(void);

char *mwg_ply_build = "\nmwPly Ver.2.05 Build:Jan 19 2001 18:50:59\n";
/* NOLINTEND(misc-use-internal-linkage) */

void mwPlyStartFrame(void)
{
    mwMngStartFrame();
}

void mwPlyEntryErrFunc(MW_PLY_ERRFN errfn, void *obj)
{
    mwMngEntryErrFn(errfn, obj);
}

void mwPlyExecServer(void)
{
    mwMngExecServer();
#ifdef NONMATCHING
    /* in dc.mk's AICAFLOW builds, AICAflow starts and feeds the movie's
     * streams: a full-screen movie's loop calls this, and no frame_wait */
#ifdef AICAFLOW_SOUND
    afx_movie_drain();
    aicaflow_sound_frame();
#endif
#endif
}

void mwPlyInitSystem(void)
{
    mwMngInit();
}

void mwPlyExitSystem(void)
{
    mwMngFinish();
}
