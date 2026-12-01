/* Battle's menu theme pictures (ULTIMATE.md, menu themes): where a menu
 * draws its backdrop tinted by the theme, a theme with a Battle picture
 * draws that picture instead, untinted */
#ifndef ENGINE_DC_ULTIMATE_THEME_BG_H
#define ENGINE_DC_ULTIMATE_THEME_BG_H
#include <ninja.h>

/* the current theme's picture as eight tiles in the backdrop's order (read
 * from the disc on first use, and again when the theme or the language
 * changes), or NULL for a theme without one or where it didn't load */
NJS_TEXLIST *theme_bg_texlist(void);
/* free the picture: the menus are closing */
void theme_bg_release(void);

#endif
