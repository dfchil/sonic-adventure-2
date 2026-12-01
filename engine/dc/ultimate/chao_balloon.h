/* Battle's stats balloon (ULTIMATE.md, step 5): ParamFukidasiExecutor, the
 * window over a Chao the player picks up in a garden, with each skill's
 * level, experience and points */
#ifndef ENGINE_DC_ULTIMATE_CHAO_BALLOON_H
#define ENGINE_DC_ULTIMATE_CHAO_BALLOON_H
#include <sg_xpt.h>

struct task;

/* read the balloon's sprites and art at the Chao world's start: the
 * balloon stays off on a disc without them */
void chao_balloon_load(void);
void chao_balloon_release(void);
/* each Chao's step: opens the balloon when the player picks chao up in a
 * garden (Battle's fn_59_614C), and starts it closing when it's put down */
void chao_balloon_watch(struct task *chao);
/* chao's task goes: the balloon lets it go */
void chao_balloon_forget(struct task *chao);
/* close chao's balloon, as Battle's fn_59_46994: NULL closes any */
void chao_balloon_close(struct task *chao);

#endif
