/* the leaderboards' entry points (engine/dc/ultimate/lboard.h): the online
 * session's hooks, the uploads and the screen */
#include <sg_xpt.h>

#include "engine/dc/online/online.h"
#include "engine/dc/ultimate/lboard.h"
#include "engine/dc/ultimate/lboard/blob.h"
#include "system/text.h"

/* the PC's own words for the pause row, in the Dreamcast's encodings */
static const char *const pause_labels[TEXT_LANGUAGES] = {
    "\x83\x89\x83\x93\x83\x4c\x83\x93\x83\x4f", /* ranking, Shift JIS */
    "LEADERBOARDS", "CLASSEMENTS", "MARCADORES", "BESTENLISTEN"};

static void on_frame(int kind, const Uint8 *bytes, int size)
{
    switch (kind) {
    case LB_STORED:
        lb_upload_stored(bytes, size);
        break;
    case LB_PAGE:
        lb_screen_page(bytes, size);
        break;
    }
}

static void hook(void)
{
    online_frame_hook = on_frame;
    online_poll_hook = lb_upload_poll;
}

Bool lboard_available(void)
{
    return lb_screen_available();
}

void lboard_menu_entered(void)
{
    hook();
    lb_upload_arm();
}

void lboard_enter(int from_pause)
{
    hook();
    lb_screen_enter(from_pause);
}

Bool lboard_frame(void)
{
    return lb_screen_frame();
}

const char *lboard_pause_label(int language)
{
    return pause_labels[language >= 0 && language < TEXT_LANGUAGES
                            ? language
                            : TEXT_ENGLISH];
}
