/* njCalcLine3DNearClip writes a line cut at the near plane as one sprite at
 * line_cursor, and moves line_cursor a vertex on. the sprite reaches
 * line_half_width to each side of the line, and a line whose ends project to
 * one point gets no width, as njCalcLine3D gives one. */
#include <assert.h>
#include <kamui.h>
#include <ninja.h>
#include <nj_line.h>
#include <string.h>

NJS_SCREEN _nj_screen_;
Float _nj_scr_aspect_x_;
Float _nj_scr_aspect_y_;
Float line_half_width;
Uint32 *line_cursor;

/* a vertex's words, and those of the sprite the call writes: its control
 * word, then corners A to D. a corner's x is word CORNER(n), its y the word
 * after, and corners A to C have a 1/z after that */
#define VERTEX_WORDS 16
#define WRITTEN_WORDS 12
#define CORNER(n) (1 + (3 * (n)))
#define POISON 0xa5a5a5a5UL

static Uint32 sq[2 * VERTEX_WORDS];

static Float word(Int at)
{
    union {
        Uint32 bits;
        Float value;
    } w;

    w.bits = sq[at];
    return w.value;
}

/* whether a and b agree to a millionth of b's magnitude */
static Bool near(Float a, Float b)
{
    Float d = a - b;
    Float m = b < 0.0F ? -b : b;

    return (d < 0.0F ? -d : d) <= m * 1e-6F;
}

/* send the line from start, at depth 0.5, to end, at depth end_z. the
 * sprite's words are finite, and no word past them changes */
static void send(Float start_x, Float start_y, Float end_x, Float end_y,
                 Float end_z)
{
    struct line_point points[2];
    Int i;

    points[0].screen_x = start_x;
    points[0].screen_y = start_y;
    points[0].depth = 0.5F;
    points[0].inverse_depth = 2.0F;
    points[1].screen_x = end_x;
    points[1].screen_y = end_y;
    points[1].depth = end_z;
    points[1].inverse_depth = 1.0F / end_z;
    memset(sq, 0xa5, sizeof(sq));
    line_cursor = sq;
    njCalcLine3DNearClip((const Float *)points);
    assert(line_cursor == sq + VERTEX_WORDS);
    assert(sq[0] == KM_VERTEXPARAM_ENDOFSTRIP);
    /* a float is finite where its exponent's bits aren't all set */
    for (i = 1; i < WRITTEN_WORDS; i++) {
        assert((sq[i] & 0x7f800000UL) != 0x7f800000UL);
    }
    for (i = WRITTEN_WORDS; i < 2 * VERTEX_WORDS; i++) {
        assert(sq[i] == POISON);
    }
    /* the cut lies at the near plane, and the far end keeps its depth */
    assert(word(CORNER(0) + 2) == 1.0F);
    assert(word(CORNER(1) + 2) == points[1].inverse_depth);
    assert(word(CORNER(2) + 2) == points[1].inverse_depth);
}

int main(void)
{
    Int i;

    _nj_screen_.dist = 400.0F;
    _nj_screen_.cx = 320.0F;
    _nj_screen_.cy = 240.0F;
    _nj_scr_aspect_x_ = 1.0F;
    _nj_scr_aspect_y_ = 1.0F;
    line_half_width = 2.0F;

    /* a line through the eye: both ends project to the screen's center, and
     * the sprite has no width */
    send(320.0F, 240.0F, 320.0F, 240.0F, 4.0F);
    for (i = 0; i < 4; i++) {
        assert(word(CORNER(i)) == 320.0F && word(CORNER(i) + 1) == 240.0F);
    }

    /* a level line stays level, with its width across it */
    send(220.0F, 240.0F, 420.0F, 240.0F, 2.0F);
    assert(word(CORNER(0)) < word(CORNER(1)));
    assert(word(CORNER(0)) == word(CORNER(3)));
    assert(word(CORNER(1)) == word(CORNER(2)));
    assert(near(word(CORNER(0) + 1), 238.0F));
    assert(near(word(CORNER(1) + 1), 238.0F));
    assert(near(word(CORNER(2) + 1), 242.0F));
    assert(near(word(CORNER(3) + 1), 242.0F));
    return 0;
}
