/* Hooks never outlive their owning overlay. ULTSTAGE loading is deferred. */
#include "engine/dc/ultimate/toggles.h"
#include "engine/dc/ultimate/super_form.h"
#define HOOKS 8
static struct {
    void (*started)(void);
    void (*stopping)(void);
} hooks[HOOKS];
static int count;
static Bool active, pending;
void ultimate_stage_starting(void)
{
    ultimate_toggles_latch();
    if (!active) {
        count = 0;
    }
    pending = TRUE;
}
Bool ultimate_stage_hook_add(void (*started)(void), void (*stopping)(void))
{
    if (!pending || active || count == HOOKS) {
        return FALSE;
    }
    hooks[count].started = started;
    hooks[count++].stopping = stopping;
    return TRUE;
}
void ultimate_overlay_started(void)
{
    int i;
    if (!pending) {
        return;
    }
    pending = FALSE;
    if (active) {
        return; /* retry keeps the installed overlay's hooks */
    }
    active = TRUE;
    /* Resident feature callbacks belong here, before overlay callbacks. */
    ultimate_super_started();
    for (i = 0; i < count; ++i) {
        if (hooks[i].started) {
            hooks[i].started();
        }
    }
}
void ultimate_overlay_stopping(void)
{
    int i;
    if (!active) {
        return;
    }
    if (active) {
        for (i = count - 1; i >= 0; --i) {
            if (hooks[i].stopping) {
                hooks[i].stopping();
            }
        }
    }
    ultimate_super_stopping();
    count = 0;
    active = FALSE;
}
void ultimate_stage_reset(void)
{
    ultimate_overlay_stopping();
    count = 0;
    pending = FALSE;
}
