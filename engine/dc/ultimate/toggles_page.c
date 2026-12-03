#include "engine/dc/ultimate/toggles_page.h"
#include "system/pad.h"
#include "sound/sound.h"
#include "advertise/menus.h"
/* Same 30-frame fade and sounds as options_draw. */
#define SHOWN 6
static struct ultimate_page_view view;
static Bool shown;
void ultimate_page_open(void)
{
    int t;
    ultimate_toggles_menu_entered();
    view.count = view.top = view.cursor = 0;
    view.fade = 0;
    for (t = 0; t < TOGGLE_COUNT; ++t) {
        if (ultimate_toggle_unlocked(t)) {
            view.rows[view.count++] = t;
        }
    }
    shown = TRUE;
}
void ultimate_page_close(void)
{
    shown = FALSE;
}
void ultimate_page_reset(void)
{
    shown = FALSE;
    view.fade = 0;
    view.count = view.top = view.cursor = 0;
}
Bool ultimate_page_shown(void)
{
    return shown;
}
const struct ultimate_page_view *ultimate_page_view(void)
{
    return &view;
}
void ultimate_page_animate(void)
{
    if (shown && view.fade < 1) {
        view.fade += 1.0F / 30;
        if (view.fade > 1) {
            view.fade = 1;
        }
    } else if (!shown && view.fade > 0) {
        view.fade -= 1.0F / 30;
        if (view.fade < 0) {
            view.fade = 0;
        }
    }
}
int ultimate_page_step(void)
{
    Uint32 buttons = pad_press_repeat[0];
    int t, value, direction;
    if (view.fade < 1) {
        return 0;
    }
    if (buttons & pad_cancel_buttons) {
        ultimate_page_close();
        ultimate_toggles_latch();
        sound_play(MENU_SOUND_BACK, 0, 0, 0);
        return -1;
    }
    if (!view.count) {
        return 0;
    }
    if (buttons & (PDD_DGT_KU | PDD_DGT_KD)) {
        view.cursor =
            (view.cursor + view.count + ((buttons & PDD_DGT_KU) ? -1 : 1)) %
            view.count;
        if (view.cursor < view.top) {
            view.top = view.cursor;
        }
        if (view.cursor >= view.top + SHOWN) {
            view.top = view.cursor - SHOWN + 1;
        }
        sound_play(SOUND_CURSOR_ID, 0, 0, 0);
    } else if (buttons & (PDD_DGT_KL | PDD_DGT_KR | pad_choose_buttons)) {
        t = view.rows[view.cursor];
        direction = (buttons & PDD_DGT_KL) ? -1 : 1;
        value = (ultimate_toggle_live(t) + ultimate_toggle_info[t].values +
                 direction) %
                ultimate_toggle_info[t].values;
        if (!ultimate_toggle_set(t, value)) {
            sound_play(MENU_SOUND_REFUSED, 0, 0, 0);
        } else {
            sound_play(SOUND_CURSOR_ID, 0, 0, 0);
            return 1;
        }
    }
    return 0;
}
