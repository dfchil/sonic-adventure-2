/* Battle's name entry (engine/dc/ultimate/kinder_naming.c) */
#ifndef ENGINE_DC_ULTIMATE_KINDER_NAMING_H
#define ENGINE_DC_ULTIMATE_KINDER_NAMING_H
#include <sg_xpt.h>

enum kinder_naming_result {
    KINDER_NAMING_OPEN,
    KINDER_NAMING_OK,
    KINDER_NAMING_CANCEL
};

/* load the window's art and layout from the disc: FALSE where they aren't
 * there, and the entry can't open */
Bool kinder_naming_load(void);
void kinder_naming_release(void);
/* open the entry on start, a name in the Chao names' code. parent owns
 * the label that shows the name */
struct task;
void kinder_naming_open(struct task *parent, const char *start);
/* a step of the entry: KINDER_NAMING_OPEN while it runs */
int kinder_naming_step(void);
void kinder_naming_draw(void);
/* the name the entry took, once it closes with KINDER_NAMING_OK */
const char *kinder_naming_name(void);

#endif
