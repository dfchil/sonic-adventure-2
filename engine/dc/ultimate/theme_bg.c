/* Battle's menu theme pictures (theme_bg.h): BT_BG_<THEME>[_E].PRS, each
 * Battle's BG_<theme>[_e] (its advertiseD's 11 records at data 0x96CD0),
 * eight tiles laid as the Dreamcast's backdrop lays its own (four of 256
 * and four of 128). the Dreamcast's default theme and its two costume
 * themes, which Battle hasn't, keep the Dreamcast's backdrop */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "engine/dc/pvm.h"
#include "engine/dc/ultimate/theme_bg.h"
#include "system/areas.h"
#include "system/game_state.h"
#include "system/loader.h"
#include "system/text.h"

#define TILES 8
#define THEMES 13

/* the picture of each of the Dreamcast's themes (game_state.theme) */
static const char *const pictures[THEMES] = {
    NULL,    "AMY",    "OMOCHAO",   "EGGMAN", NULL,    "KNUCKLES", "MARIA",
    "ROUGE", "SHADOW", "SECRETARY", "SONIC",  "TAILS", NULL};

static NJS_TEXNAME names[TILES];
static NJS_TEXLIST texlist = {names, TILES};
static Bool loaded;
static int loaded_theme = -1;
static int loaded_language = -1;

void theme_bg_release(void)
{
    if (loaded) {
        njReleaseTexture(&texlist);
    }
    loaded = FALSE;
    loaded_theme = -1;
    loaded_language = -1;
}

NJS_TEXLIST *theme_bg_texlist(void)
{
    int theme = game_state.theme;
    Bool english = game_state.text_language != TEXT_JAPANESE;
    char path[32];
    Sint32 size;

    if (theme < 0 || theme >= THEMES || pictures[theme] == NULL) {
        return NULL;
    }
    if (theme != loaded_theme || english != loaded_language) {
        theme_bg_release();
        loaded_theme = theme;
        loaded_language = english;
        strcpy(path, "BT_BG_");
        strcat(path, pictures[theme]);
        strcat(path, english ? "_E.PRS" : ".PRS");
        size =
            loader_read_prs_buffer(path, WORK_AREA, WORK_AREA_END - WORK_AREA);
        loaded = size >= 0 &&
                 texture_load_pvm_memory(WORK_AREA, (Uint32)size, &texlist);
    }
    return loaded ? &texlist : NULL;
}
