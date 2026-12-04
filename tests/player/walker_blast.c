/* Draw each walker's blast parts at full alpha, and check the mesh, the scale,
 * the colors and the radius put back, where the original image gives the
 * parts. Then draw a mesh of the test's own twice at an even alpha, the faint
 * alpha a fading blast reaches: a vertex with BLAST_FULL_ALPHA keeps it, and
 * the whole alpha, on the second draw too, as the port's repair gives, where
 * the image's would clear it on the first and halve the alpha on the second. */
#include <assert.h>
#include <string.h>
#include <ninja.h>
#include "draw/color.h"
#include "player/walker_lock_assets.h"
#include "player/player.h"
#include "system/game_state.h"
#include "blast-draw.inc"

static int depth;
static int draws;
static Float factor;
static NJS_CNK_MODEL *selected;

Bool njPushMatrixEx(void)
{
    assert(depth == 0);
    depth = 1;
    return TRUE;
}

Bool njPopMatrixEx(void)
{
    assert(depth == 1);
    depth = 0;
    return TRUE;
}

void njScale(NJS_MATRIX *matrix, Float x, Float y, Float z)
{
    assert(matrix == NULL && depth == 1);
    assert(x == factor && y == x && z == x);
}

void njCnkEasyDrawModel(NJS_CNK_MODEL *model)
{
    assert(depth == 1 && model == selected && model->r == 30.0F);
    draws++;
}

/* the test's mesh: a header word, the count of vertices, and three vertices
 * of VERTEX_WORDS words. the first takes the whole alpha, the second half of
 * it, and the third, of alpha 0, none */
static Sint32 vertices[2 + 3 * VERTEX_WORDS] = {0, 3 << 16,
                                                0, 0,
                                                0, (Sint32)0xff123456,
                                                0, 0,
                                                0, (Sint32)0x80654321,
                                                0, 0,
                                                0, 0x00abcdef};
static NJS_CNK_MODEL mesh = {vertices, NULL, {0.0F, 0.0F, 0.0F}, 15.0F};

/* draw the test's mesh at the faint alpha, and check its colors */
static void draw_faint(void)
{
    Uint32 *words = (Uint32 *)vertices;

    lock_blast_draw_part(20.0F, 1.0F, 0, PLAYER_EGGMAN_MECH);
    assert(!depth && mesh.r == 15.0F);
    assert(words[5] ==
           (0x00123456 | ((Uint32)BLAST_ALPHA_FAINT << ALPHA_SHIFT) |
            BLAST_FULL_ALPHA));
    assert(words[9] ==
           (0x00654321 | ((Uint32)(BLAST_ALPHA_FAINT / 2) << ALPHA_SHIFT)));
    assert(words[13] == 0x00abcdef);
}

int main(int argc, char **argv)
{
    int i, j;
    int available;

    assert(argc == 2);
    available = strcmp(argv[1], "optical") == 0;
    for (i = 0; i < 8; i++) {
        Float radius;
        Uint32 before[27];
        Uint32 *words;
        selected = walker_blast_parts[i];
        radius = selected->r;
        words = (Uint32 *)selected->vlist;
        assert(words);
        if (available) {
            assert(radius > 0.0F && (words[1] >> 16) == 27);
            factor = 20.0F / radius;
            for (j = 0; j < 27; j++) {
                before[j] = words[5 + j * 4];
            }
        } else {
            assert(radius == 0.0F);
        }
        lock_blast_draw_part(20.0F, 0.0F, i,
                             i < 4 ? PLAYER_EGGMAN_MECH : PLAYER_TAILS_MECH);
        assert(!depth && selected->r == radius);
        assert(draws == (available ? i + 1 : 0));
        if (available) {
            for (j = 0; j < 27; j++) {
                Uint32 alpha = (Uint32)BLAST_ALPHA_FULL << ALPHA_SHIFT;
                Uint32 expected = before[j];

                if (expected & COLOR_ALPHA) {
                    alpha =
                        expected & BLAST_FULL_ALPHA
                            ? alpha | BLAST_FULL_ALPHA
                            : (alpha >> 1) & (COLOR_ALPHA & ~BLAST_FULL_ALPHA);
                    expected = (expected & COLOR_RGB) | alpha;
                }
                assert(words[5 + j * 4] == expected);
            }
        }
    }
    /* the faint alpha is even, so the image's blue bit would leave the first
     * vertex unmarked after the first draw */
    assert((BLAST_ALPHA_FAINT & 1) == 0);
    walker_blast_parts[0] = &mesh;
    selected = &mesh;
    factor = 20.0F / 15.0F;
    draw_faint();
    draw_faint();
    assert(draws == (available ? 10 : 2));
    return 0;
}
