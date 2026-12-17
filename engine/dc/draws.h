/* the three of Ninja's draws whose calls reroute through the port's 16:9
 * (port.h). ninja.h includes this header under DREAMCAST and NONMATCHING, after
 * its own prototypes, so each call takes the port's way without its source
 * naming the port. it stands apart from port.h because nearly every source
 * reads it */
#ifndef DC_DRAWS_H
#define DC_DRAWS_H

#include <ninja.h>
#include <sg_xpt.h>

/* njDrawSprite2D under the squeeze: the cell's point lands where port_wide_x
 * puts p.x, and each corner's x scales about that point by WIDE_ASPECT.
 * sdk/ninja/njSprite.src holds the draw itself, which both builds assemble
 * as it stands and which draws every sprite outside the squeeze. so the
 * game's calls reach this by the macro */
void wide_draw_sprite_2d(NJS_SPRITE *sp, Int n, Float pri, Uint32 attr);
#define njDrawSprite2D(sp, n, pri, attr) wide_draw_sprite_2d(sp, n, pri, attr)
/* njProjectScreen at an x aspect of 1, whatever the picture's.
 * sdk/ninja/njProjectScreen.c holds the projection itself, an inline body
 * the port runs as it stands. so the game's calls reach this by the macro */
void wide_project_screen(NJS_MATRIX *m, NJS_POINT3 *p3, NJS_POINT2 *p2);
#define njProjectScreen(m, p3, p2) wide_project_screen(m, p3, p2)
/* njPtclDrawSprite scales a sprite's centre by the x aspect, and leaves it
 * out of the sprite's width. so the game's calls give the width the aspect
 * here, which is 1 but under 16:9. sdk/ninja/njPtclSprite.c holds the draw,
 * an inline body the port runs as it stands */
#define njPtclDrawSprite(p, n, w, h)                                           \
    njPtclDrawSprite(p, n, (w) * _nj_scr_aspect_x_, h)

#endif
