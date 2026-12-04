/* the action window's draw in a split frame's first picture and in an
 * ordinary one. the first picture keeps nothing: it counts no timer, grows no
 * width, makes and frees no sprite and clears no window. it draws the icon
 * half a FADE_STEP short of the ordinary picture after it, and the text half
 * a WIDTH_STEP narrower. test_hud.py builds it with the source's data
 * stubbed */
#include <assert.h>
#include <string.h>

#include "hud/action_window.c"

int present_first;
struct game_state game_state;
struct stage_hooks stage_hooks;
struct task *player_tasks[PLAYER_SLOTS];
struct player *player_records[PLAYER_SLOTS];
PDS_PERIPHERAL player_pad_records[PAD_PLAYERS];
Uint32 pad_action_buttons;
Uint32 pad_next_action_buttons;
int camera_current_index;
NJS_TEXLIST console_texlist;
Sint32 *text_file;

/* each text's offset is 0, so each text is the empty one that the table's
 * first byte opens */
static Sint32 texts[64];
/* the one sprite the window gets, the sprites made and freed, and the size
 * each text measures */
static struct text_sprite sprite;
static int made;
static int freed;
#define MEASURED_WIDTH 200
#define MEASURED_HEIGHT 24
/* what a draw drew: the icons, with the last one's alpha, the text's passes
 * in TEXT_COLOR, with the last one's width, and the frame's pieces */
static int icons;
static Uint32 icon_alpha;
static int text_passes;
static Float text_width;
static int frame_pieces;

int stage_current_id(void)
{
    return STAGE_GREEN_FOREST;
}

struct text_sprite *text_sprite_create_styled(const char *text, int language,
                                              int color, Sint16 pitch_x,
                                              Sint16 pitch_y)
{
    (void)text, (void)language, (void)color, (void)pitch_x, (void)pitch_y;
    made++;
    memset(&sprite, 0, sizeof(sprite));
    sprite.texture_width = 256;
    sprite.texture_height = 32;
    sprite.texture = TEXT_TEXTURE_FIRST;
    return &sprite;
}

void text_sprite_measure(struct text_sprite *measured, const char *text,
                         int language, Uint16 *width, Uint16 *height)
{
    (void)measured, (void)text, (void)language;
    *width = MEASURED_WIDTH;
    *height = MEASURED_HEIGHT;
}

void text_sprite_destroy(struct text_sprite *destroyed)
{
    assert(destroyed == &sprite);
    freed++;
}

Sint32 njSetTexture(NJS_TEXLIST *texlist)
{
    (void)texlist;
    return 1;
}

void njTextureFilterMode(Int mode)
{
    (void)mode;
}

void njFogDisable(void)
{
}

void njFogEnable(void)
{
}

void njDrawTexture(NJS_TEXTURE_VTX *polygon, Int count, Int tex, Int flag)
{
    (void)count, (void)flag;
    if (tex == ICON_TEXTURE) {
        icons++;
        icon_alpha = polygon[0].col >> 24;
    } else if (tex == FRAME_TEXTURE) {
        frame_pieces++;
    } else if (tex == TEXT_TEXTURE_FIRST && polygon[0].col == TEXT_COLOR) {
        text_passes++;
        text_width = polygon[2].x - polygon[0].x;
    }
}

static void player_step(struct task *task)
{
    (void)task;
}

static struct task task;
static struct action_window window;

/* draw the window in a picture first says, with what it draws counted */
static void draw(int first)
{
    present_first = first;
    icons = text_passes = frame_pieces = 0;
    action_window_draw(&task);
}

/* draw a first picture, and check that it kept nothing */
static void draw_first(void)
{
    struct action_window before = window;
    int made_before = made;
    int freed_before = freed;

    draw(TRUE);
    assert(memcmp(&window, &before, sizeof(window)) == 0);
    assert(made == made_before);
    assert(freed == freed_before);
}

int main(void)
{
    static struct task player_task;
    static struct player record;

    game_state.unk_0b = 1;
    game_state.two_players = 1;
    game_state.split_screen = 1;
    text_file = texts;
    player_task.step = player_step;
    player_tasks[0] = &player_task;
    player_records[0] = &record;
    record.character = PLAYER_SONIC;
    record.actions[0] = PLAYER_MODE_PICK_UP;
    record.actions[1] = PLAYER_MODE_THROW;
    record.action_count = 2;
    record.action = PLAYER_MODE_PICK_UP;
    task.extra.p = &window;

    /* no sprite yet: the first picture draws the icon alone, as the ordinary
     * picture that makes the sprite does */
    draw_first();
    assert(icons == 1 && icon_alpha == 0 && text_passes == 0);
    draw(FALSE);
    assert(made == 1 && window.sprite == &sprite && window.timer == 1);
    assert(icons == 1 && icon_alpha == 0 && text_passes == 0);

    /* the fade stands half a FADE_STEP short of the next ordinary picture */
    draw_first();
    assert(icons == 1 && icon_alpha == FADE_STEP / 2);
    draw(FALSE);
    assert(icon_alpha == FADE_STEP && window.timer == 2);

    /* past TEXT_DELAY the text grows, by half a WIDTH_STEP in the first
     * picture */
    while (window.timer <= TEXT_DELAY) {
        draw(FALSE);
    }
    assert(window.width == 0 && text_passes == 0);
    draw_first();
    assert(icon_alpha == ALPHA_MAX && text_passes == 1 && frame_pieces >= 1);
    assert(text_width == WIDTH_STEP / 2);
    draw(FALSE);
    assert(text_passes == 1 && window.width == WIDTH_STEP);
    assert(text_width == WIDTH_STEP);
    draw_first();
    assert(text_width == WIDTH_STEP + WIDTH_STEP / 2);

    /* a new text: the first picture draws nothing and leaves the old
     * sprite, which the ordinary picture frees */
    record.action = PLAYER_MODE_THROW;
    draw_first();
    assert(icons == 0 && text_passes == 0 && frame_pieces == 0);
    draw(FALSE);
    assert(freed == 1 && window.sprite == NULL && window.timer == 0);
    assert(icons == 0);

    /* after a press, both pictures show the new text's icon unfaded */
    window.pressed = 1;
    draw_first();
    assert(icons == 1 && icon_alpha == ALPHA_MAX && text_passes == 0);
    draw(FALSE);
    assert(made == 2 && window.pressed == 0);
    assert(window.timer == TEXT_DELAY + 1);
    assert(icons == 1 && icon_alpha == ALPHA_MAX && text_passes == 0);

    /* nothing to show: the first picture leaves the timer, which the
     * ordinary picture clears */
    record.action_count = 0;
    draw_first();
    assert(icons == 0);
    draw(FALSE);
    assert(window.timer == 0 && window.width == 0);
    return 0;
}
