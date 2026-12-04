/* each easy multi near clip sends the part of a triangle beyond CNK_NEAR_Z as
 * a strip: each corner beyond it, and a vertex on the cut where each edge
 * crosses it, worked back from the entries and projected by the screen's
 * distance times its aspect, whatever the product's sign on each axis. given
 * no corner beyond CNK_NEAR_Z, a near clip sends nothing. the easy texture
 * near clip sends the same strips, with a corner behind the eye among its
 * triangles' corners, and its cuts' intens on the edges. given one corner
 * beyond CNK_NEAR_Z whose ooz lies just under 1, it sends that corner and a
 * cut beside it on each of its edges. */
#include <assert.h>
#include <kamui.h>
#include <nj_cnk.h>
#include <nj_global.h>
#include <ninja.h>
#include <string.h>

NJS_SCREEN _nj_screen_;
Float _nj_scr_aspect_x_;
Float _nj_scr_aspect_y_;
Uint32 _nj_control_3d_flag_;
Bool _nj_flat_model_flag_;
Int _nj_draw_polygon_;
Sint32 _nj_cnk_easy_vtype_;

static Uint32 *polygon(NJS_CNK_EASYMULTI_BUF *entries, Uint32 *sq)
{
    return njCnkEasyMultiPolygonNearClip(&entries[0], &entries[1], &entries[2],
                                         sq, 1.0F, 1.0F, 1.0F, 1.0F, 0.0F, 0.0F,
                                         0.0F);
}
static Uint32 *texture(NJS_CNK_EASYMULTI_BUF *entries, Uint32 *sq)
{
    return njCnkEasyMultiTextureNearClip(&entries[0], &entries[1], &entries[2],
                                         sq, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F,
                                         1.0F, 0.0F, 0.0F, 0.0F);
}

/* a near clip, and the words of each vertex it sends. a vertex's word 0 is
 * its control word, word 1 its x, word 2 its y and word 3 its ooz */
static const struct {
    Uint32 *(*clip)(NJS_CNK_EASYMULTI_BUF *entries, Uint32 *sq);
    Int words;
} clips[] = {
    {polygon, CNK_BLOCK_WORDS},
    {texture, CNK_VERTEX64_WORDS},
};
#define WORD_X 1
#define WORD_Y 2
#define WORD_OOZ 3

/* a point: its view x and y, as a fraction of the screen's distance times
 * its aspect, and its depth or 1 over it */
struct point {
    Float x;
    Float y;
    Float z;
};

/* triangles with corners beyond CNK_NEAR_Z, and the strips they send, each
 * vertex's x and y times its ooz. corner 0 lies at a depth of 2. the edge from
 * corner 2 to it crosses a depth of 1 a third of the way along, and the edge
 * from it to corner 1 two thirds, or where corner 1 lies at a depth of 4, the
 * edge from corner 1 to corner 2 six sevenths */
static const struct {
    struct point corners[CNK_TRI_CORNERS];
    Int sent;
    struct point strip[CNK_CLIP_VERTICES];
} cuts[] = {
    /* a corner beyond: a cut, the corner, then the other cut */
    {{{1.0F, 2.0F, 2.0F}, {-3.0F, 1.0F, 0.5F}, {2.0F, -1.0F, 0.5F}},
     CNK_TRI_CORNERS,
     {{5.0F / 3.0F, 0.0F, 1.0F},
      {0.5F, 1.0F, 0.5F},
      {-5.0F / 3.0F, 4.0F / 3.0F, 1.0F}}},
    /* two corners beyond: a cut, the first, the other cut, then the second */
    {{{1.0F, 2.0F, 2.0F}, {-3.0F, 1.0F, 4.0F}, {2.0F, -1.0F, 0.5F}},
     CNK_CLIP_VERTICES,
     {{5.0F / 3.0F, 0.0F, 1.0F},
      {0.5F, 1.0F, 0.5F},
      {9.0F / 7.0F, -5.0F / 7.0F, 1.0F},
      {-0.75F, 0.25F, 0.25F}}},
};

/* room for a strip of CNK_CLIP_VERTICES vertices and one more, which no clip
 * writes */
static Uint32 sq[(CNK_CLIP_VERTICES + 1) * CNK_VERTEX64_WORDS];
#define POISON 0xa5a5a5a5UL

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

/* set entry to point, as the easy drawer projects it */
static void place(NJS_CNK_EASYMULTI_BUF *entry, const struct point *point,
                  Float dist_x, Float dist_y)
{
    entry->z = point->z;
    entry->ooz = 1.0F / point->z;
    entry->x = _nj_screen_.cx + (dist_x * point->x * entry->ooz);
    entry->y = _nj_screen_.cy + (dist_y * point->y * entry->ooz);
    entry->a = entry->r = entry->g = entry->b = 1.0F;
}

/* clip k's strip for triangle t, with the aspect's signs sign_x and sign_y.
 * it sends cuts[t].strip, ended by its last vertex, and writes no word past
 * it */
static void projects(Int k, Int t, Float sign_x, Float sign_y)
{
    NJS_CNK_EASYMULTI_BUF entries[CNK_TRI_CORNERS];
    Float dist_x;
    Float dist_y;
    Int words = cuts[t].sent * clips[k].words;
    Int i;

    _nj_scr_aspect_x_ = 1.5F * sign_x;
    _nj_scr_aspect_y_ = 0.75F * sign_y;
    dist_x = _nj_screen_.dist * _nj_scr_aspect_x_;
    dist_y = _nj_screen_.dist * _nj_scr_aspect_y_;
    for (i = 0; i < CNK_TRI_CORNERS; i++) {
        place(&entries[i], &cuts[t].corners[i], dist_x, dist_y);
    }
    _nj_draw_polygon_ = 0;
    memset(sq, 0xa5, sizeof(sq));
    assert(clips[k].clip(entries, sq) == sq + words);
    assert(_nj_draw_polygon_ == cuts[t].sent);
    for (i = 0; i < cuts[t].sent; i++) {
        const struct point *vertex = &cuts[t].strip[i];
        Int at = i * clips[k].words;

        assert(sq[at] == (i == cuts[t].sent - 1 ? KM_VERTEXPARAM_ENDOFSTRIP
                                                : KM_VERTEXPARAM_NORMAL));
        assert(near(word(at + WORD_X), _nj_screen_.cx + (dist_x * vertex->x)));
        assert(near(word(at + WORD_Y), _nj_screen_.cy + (dist_y * vertex->y)));
        assert(word(at + WORD_OOZ) == vertex->z);
    }
    for (i = words; i < (Int)(sizeof(sq) / sizeof(sq[0])); i++) {
        assert(sq[i] == POISON);
    }
}

/* clip k for a triangle with a corner at CNK_NEAR_Z and two nearer. it
 * writes nothing, and counts nothing */
static void sends_nothing(Int k)
{
    static const struct point corners[CNK_TRI_CORNERS] = {
        {1.0F, 2.0F, CNK_NEAR_Z}, {-3.0F, 1.0F, 0.5F}, {2.0F, -1.0F, 0.5F}};
    NJS_CNK_EASYMULTI_BUF entries[CNK_TRI_CORNERS];
    Int i;

    _nj_scr_aspect_x_ = 1.0F;
    _nj_scr_aspect_y_ = 1.0F;
    for (i = 0; i < CNK_TRI_CORNERS; i++) {
        place(&entries[i], &corners[i], _nj_screen_.dist, _nj_screen_.dist);
    }
    _nj_draw_polygon_ = 0;
    memset(sq, 0xa5, sizeof(sq));
    assert(clips[k].clip(entries, sq) == sq);
    assert(_nj_draw_polygon_ == 0);
    for (i = 0; i < (Int)(sizeof(sq) / sizeof(sq[0])); i++) {
        assert(sq[i] == POISON);
    }
}

/* the easy texture near clip's triangles: cuts' two, then one whose corner 1
 * lies behind the eye, at a depth of -0.5. the edge from corner 2 to corner 0
 * crosses a depth of 1 a third of the way along, and the edge from corner 0
 * to corner 1 two fifths */
static const struct {
    struct point corners[CNK_TRI_CORNERS];
    Int sent;
    struct point strip[CNK_CLIP_VERTICES];
} easy_cuts[] = {
    {{{1.0F, 2.0F, 2.0F}, {-3.0F, 1.0F, 0.5F}, {2.0F, -1.0F, 0.5F}},
     CNK_TRI_CORNERS,
     {{5.0F / 3.0F, 0.0F, 1.0F},
      {0.5F, 1.0F, 0.5F},
      {-5.0F / 3.0F, 4.0F / 3.0F, 1.0F}}},
    {{{1.0F, 2.0F, 2.0F}, {-3.0F, 1.0F, 4.0F}, {2.0F, -1.0F, 0.5F}},
     CNK_CLIP_VERTICES,
     {{5.0F / 3.0F, 0.0F, 1.0F},
      {0.5F, 1.0F, 0.5F},
      {9.0F / 7.0F, -5.0F / 7.0F, 1.0F},
      {-0.75F, 0.25F, 0.25F}}},
    {{{1.0F, 2.0F, 2.0F}, {-3.0F, 1.0F, -0.5F}, {2.0F, -1.0F, 0.5F}},
     CNK_TRI_CORNERS,
     {{5.0F / 3.0F, 0.0F, 1.0F}, {0.5F, 1.0F, 0.5F}, {-0.6F, 1.6F, 1.0F}}},
};
/* each corner's inten, and each easy_cuts strip vertex's: a corner's own, or
 * on a cut the inten the same way along its edge */
static const Float easy_intens[CNK_TRI_CORNERS] = {0.25F, 1.0F, 0.75F};
static const Float easy_strip_intens[][CNK_CLIP_VERTICES] = {
    {0.75F - (0.5F / 3.0F), 0.25F, 0.25F + (0.75F * 2.0F / 3.0F)},
    {0.75F - (0.5F / 3.0F), 0.25F, 1.0F - (0.25F * 6.0F / 7.0F), 1.0F},
    {0.75F - (0.5F / 3.0F), 0.25F, 0.25F + (0.75F * 0.4F)},
};
/* the words of a vertex the easy texture near clip sends: word 6 is its
 * inten */
#define WORD_INTEN 6

/* whether a and b agree to a millionth of 1 */
static Bool near_1(Float a, Float b)
{
    Float d = a - b;

    return (d < 0.0F ? -d : d) <= 1e-6F;
}

/* whether a, a screen coordinate, lies at center plus offset, to a millionth
 * of the two's magnitudes summed: the sum may cancel most of center */
static Bool near_screen(Float a, Float center, Float offset)
{
    Float d = a - (center + offset);
    Float m =
        (center < 0.0F ? -center : center) + (offset < 0.0F ? -offset : offset);

    return (d < 0.0F ? -d : d) <= m * 1e-6F;
}

/* the easy texture near clip's strip for easy_cuts[t], with the aspect's
 * signs sign_x and sign_y. it sends the strip, ended by its last vertex, each
 * vertex with its inten, and writes no word past it */
static void easy_projects(Int t, Float sign_x, Float sign_y)
{
    NJS_CNK_EASY_BUF entries[CNK_TRI_CORNERS];
    Float dist_x;
    Float dist_y;
    Int words = easy_cuts[t].sent * CNK_BLOCK_WORDS;
    Int i;

    _nj_scr_aspect_x_ = 1.5F * sign_x;
    _nj_scr_aspect_y_ = 0.75F * sign_y;
    dist_x = _nj_screen_.dist * _nj_scr_aspect_x_;
    dist_y = _nj_screen_.dist * _nj_scr_aspect_y_;
    for (i = 0; i < CNK_TRI_CORNERS; i++) {
        const struct point *point = &easy_cuts[t].corners[i];

        entries[i].ooz = 1.0F / point->z;
        entries[i].x = _nj_screen_.cx + (dist_x * point->x * entries[i].ooz);
        entries[i].y = _nj_screen_.cy + (dist_y * point->y * entries[i].ooz);
        entries[i].inten = easy_intens[i];
    }
    _nj_draw_polygon_ = 0;
    memset(sq, 0xa5, sizeof(sq));
    assert(njCnkEasyTextureNearClip(&entries[0], &entries[1], &entries[2], sq,
                                    0.0F, 0.0F, 0.0F, 0.0F, 0.0F,
                                    0.0F) == sq + words);
    assert(_nj_draw_polygon_ == easy_cuts[t].sent);
    for (i = 0; i < easy_cuts[t].sent; i++) {
        const struct point *vertex = &easy_cuts[t].strip[i];
        Int at = i * CNK_BLOCK_WORDS;

        assert(sq[at] == (i == easy_cuts[t].sent - 1 ? KM_VERTEXPARAM_ENDOFSTRIP
                                                     : KM_VERTEXPARAM_NORMAL));
        assert(
            near_screen(word(at + WORD_X), _nj_screen_.cx, dist_x * vertex->x));
        assert(
            near_screen(word(at + WORD_Y), _nj_screen_.cy, dist_y * vertex->y));
        assert(near(word(at + WORD_OOZ), vertex->z));
        assert(near_1(word(at + WORD_INTEN), easy_strip_intens[t][i]));
    }
    for (i = words; i < (Int)(sizeof(sq) / sizeof(sq[0])); i++) {
        assert(sq[i] == POISON);
    }
}

/* oozs just under 1: the largest float below 1, and the next below it. 1
 * over either, rounded to nearest, lies past CNK_NEAR_Z */
static const Float edge_oozs[] = {1.0F - (1.0F / 16777216.0F),
                                  1.0F - (1.0F / 8388608.0F)};

/* the easy texture near clip for easy_cuts[0]'s corners, corner 0's ooz
 * ooz, one of edge_oozs, and the others' 2, with the aspect's signs sign_x
 * and sign_y. corner 0 alone lies beyond CNK_NEAR_Z, so the clip sends the
 * cut on the edge from corner 2, corner 0, then the cut on the edge to
 * corner 1, each cut a few millionths of its edge from corner 0. it ends the
 * strip on the last, and writes no word past it */
static void easy_edge(Float ooz, Float sign_x, Float sign_y)
{
    NJS_CNK_EASY_BUF entries[CNK_TRI_CORNERS];
    const struct point *corner = &easy_cuts[0].corners[0];
    Float dist_x;
    Float dist_y;
    Int words = CNK_TRI_CORNERS * CNK_BLOCK_WORDS;
    Int i;

    _nj_scr_aspect_x_ = 1.5F * sign_x;
    _nj_scr_aspect_y_ = 0.75F * sign_y;
    dist_x = _nj_screen_.dist * _nj_scr_aspect_x_;
    dist_y = _nj_screen_.dist * _nj_scr_aspect_y_;
    for (i = 0; i < CNK_TRI_CORNERS; i++) {
        const struct point *point = &easy_cuts[0].corners[i];

        entries[i].ooz = i == 0 ? ooz : 2.0F;
        entries[i].x = _nj_screen_.cx + (dist_x * point->x * entries[i].ooz);
        entries[i].y = _nj_screen_.cy + (dist_y * point->y * entries[i].ooz);
        entries[i].inten = easy_intens[i];
    }
    _nj_draw_polygon_ = 0;
    memset(sq, 0xa5, sizeof(sq));
    assert(njCnkEasyTextureNearClip(&entries[0], &entries[1], &entries[2], sq,
                                    0.0F, 0.0F, 0.0F, 0.0F, 0.0F,
                                    0.0F) == sq + words);
    assert(_nj_draw_polygon_ == CNK_TRI_CORNERS);
    for (i = 0; i < CNK_TRI_CORNERS; i++) {
        Int at = i * CNK_BLOCK_WORDS;

        assert(sq[at] == (i == CNK_TRI_CORNERS - 1 ? KM_VERTEXPARAM_ENDOFSTRIP
                                                   : KM_VERTEXPARAM_NORMAL));
        assert(
            near_screen(word(at + WORD_X), _nj_screen_.cx, dist_x * corner->x));
        assert(
            near_screen(word(at + WORD_Y), _nj_screen_.cy, dist_y * corner->y));
        assert(word(at + WORD_OOZ) == (i == 1 ? ooz : CNK_NEAR_OOZ));
        assert(near_1(word(at + WORD_INTEN), easy_intens[0]));
    }
    for (i = words; i < (Int)(sizeof(sq) / sizeof(sq[0])); i++) {
        assert(sq[i] == POISON);
    }
}

int main(void)
{
    Int k;
    Int t;

    _nj_screen_.dist = 400.0F;
    _nj_screen_.cx = 320.0F;
    _nj_screen_.cy = 240.0F;
    for (k = 0; k < (Int)(sizeof(clips) / sizeof(clips[0])); k++) {
        for (t = 0; t < (Int)(sizeof(cuts) / sizeof(cuts[0])); t++) {
            projects(k, t, 1.0F, 1.0F);
            projects(k, t, -1.0F, 1.0F);
            projects(k, t, 1.0F, -1.0F);
            projects(k, t, -1.0F, -1.0F);
        }
        sends_nothing(k);
    }
    for (t = 0; t < (Int)(sizeof(easy_cuts) / sizeof(easy_cuts[0])); t++) {
        easy_projects(t, 1.0F, 1.0F);
        easy_projects(t, -1.0F, 1.0F);
        easy_projects(t, 1.0F, -1.0F);
        easy_projects(t, -1.0F, -1.0F);
    }
    for (t = 0; t < (Int)(sizeof(edge_oozs) / sizeof(edge_oozs[0])); t++) {
        easy_edge(edge_oozs[t], 1.0F, 1.0F);
        easy_edge(edge_oozs[t], -1.0F, 1.0F);
        easy_edge(edge_oozs[t], 1.0F, -1.0F);
        easy_edge(edge_oozs[t], -1.0F, -1.0F);
    }
    return 0;
}
