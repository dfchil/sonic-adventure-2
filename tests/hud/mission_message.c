/* The title card prepares and measures a caption before the rasterizer uses
 * the disc workspace as its pixel buffer. The message's task then owns the
 * sprite it shows, on the real task scheduler. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "camera/camera.h"
#include "collision/collision.h"
#include "sound/sound.h"
#include "system/areas.h"
#include "system/timer.h"

#define TABLE_ENTRIES (50 * 5)
static Sint32 work[4096];
static Sint32 catalog[4096];

#undef WORK_AREA
#undef WORK_AREA_END
#define WORK_AREA ((Uint8 *)work)
#define WORK_AREA_END (WORK_AREA + sizeof(work))
#include "hud/mission_message.c"

struct game_state game_state;
struct time_limit_table time_limits = {{{STAGE_NONE, {0, 0}}}, STAGE_NONE};
struct stage_time cart_time_limits[CART_LIMITS] = {{4, 5}, {3, 0}};
NJS_TEXLIST missiontex_texlist;
int camera_current_index;

/* two sprites, which text_sprite_create hands out in turn, so a sprite one
 * load freed is never the next load's */
#define SPRITES 2
#define SPRITE_TEXTURE 1000
static struct text_sprite sprites[SPRITES];
static Bool live[SPRITES];
static int created;
static int text_draws;
static const char *expected;
static const char *filename;
static Sint32 file_size;
static int stage = STAGE_CART_1;
static int driver = PLAYER_TAILS;
static int reads;
static int allocations;
static int load_base;
static Bool heap_full;
static int callocs;
static int calloc_fails_at;
#define FREED_BLOCKS 256
static size_t *freed[FREED_BLOCKS];
static int freed_count;
static Uint16 width = 320;

int stage_current_id(void)
{
    return stage;
}

int stage_character(int player)
{
    assert(player == 0);
    return driver;
}

Sint32 loader_read_prs_buffer(const char *name, void *dest, Uint32 capacity)
{
    assert(strcmp(name, filename) == 0);
    assert(dest == WORK_AREA && capacity == sizeof(work));
    reads++;
    if (file_size > 0) {
        assert((size_t)file_size <= capacity);
        memcpy(dest, catalog, (size_t)file_size);
    }
    return file_size;
}

/* each block keeps its size before it. a freed block is filled with 0xa5 and
 * kept, so a read through a pointer to it finds no task, and check_freed
 * finds a write through one */
void *syMalloc(Uint32 size)
{
    size_t *block = heap_full ? NULL : malloc(sizeof(size_t) + size);

    if (block == NULL) {
        return NULL;
    }
    allocations++;
    *block = size;
    return block + 1;
}

void *syCalloc(Uint32 count, Uint32 size)
{
    void *block;

    if (++callocs == calloc_fails_at) {
        return NULL;
    }
    block = syMalloc(count * size);
    if (block != NULL) {
        memset(block, 0, count * size);
    }
    return block;
}

void syFree(void *block)
{
    size_t *head = (size_t *)block - 1;

    assert(block != NULL && allocations > 0 && freed_count < FREED_BLOCKS);
    allocations--;
    memset(block, 0xa5, *head);
    freed[freed_count++] = head;
}

static void check_freed(void)
{
    const Uint8 *bytes;
    size_t i;
    int block;

    for (block = 0; block < freed_count; block++) {
        bytes = (const Uint8 *)(freed[block] + 1);
        for (i = 0; i < *freed[block]; i++) {
            assert(bytes[i] == 0xa5);
        }
    }
}

void collision_free(struct task *task)
{
    abort();
}

void sound_detach_task(const struct task *task)
{
}

void profile_step_start(void (*step)(struct task *task), const char *name)
{
}

void profile_step_end(void (*step)(struct task *task))
{
}

void profile_draw_start(void (*draw)(struct task *task))
{
}

void profile_draw_end(void (*draw)(struct task *task))
{
}

void text_sprite_measure(struct text_sprite *owner, const char *text,
                         int language, Uint16 *w, Uint16 *h)
{
    assert(owner->pitch_x == TEXT_PITCH_X && owner->pitch_y == TEXT_PITCH_Y);
    assert(language == game_state.text_language &&
           allocations == load_base + 1);
    assert(strcmp(text, expected) == 0);
    *w = width;
    *h = 3 * (GLYPH_SIZE + TEXT_PITCH_Y);
}

struct text_sprite *text_sprite_create(const char *text, int language)
{
    struct text_sprite *sprite = &sprites[created % SPRITES];

    memset(work, 0, sizeof(work));
    assert(language == game_state.text_language && strcmp(text, expected) == 0);
    assert(!live[sprite - sprites]);
    live[sprite - sprites] = TRUE;
    created++;
    sprite->width = width;
    sprite->height = 3 * (GLYPH_SIZE + TEXT_PITCH_Y);
    sprite->texture_width = 512;
    sprite->texture_height = 64;
    sprite->texture = SPRITE_TEXTURE + (Sint32)(sprite - sprites);
    return sprite;
}

void text_sprite_destroy(struct text_sprite *owner)
{
    assert(owner >= sprites && owner < sprites + SPRITES);
    assert(live[owner - sprites]);
    live[owner - sprites] = FALSE;
}

Float float_approach(Float value, Float target, Float step)
{
    (void)step;
    return target;
}

void njFogDisable(void)
{
}

void njFogEnable(void)
{
}

void njColorBlendingMode(Int target, Int mode)
{
    (void)target;
    (void)mode;
}

Sint32 njSetTexture(NJS_TEXLIST *list)
{
    assert(list != NULL);
    return 0;
}

Sint32 njSetTextureNum(Uint32 index)
{
    (void)index;
    return 0;
}

Int njGetTextureNumG(void)
{
    return 7;
}

/* a quad of a message's text draws a sprite no destructor has freed */
void njDrawTexture(NJS_TEXTURE_VTX *quad, Int count, Int texture, Int flags)
{
    assert(quad != NULL && count == 4 && flags == 1);
    if (texture >= SPRITE_TEXTURE) {
        assert(texture < SPRITE_TEXTURE + SPRITES);
        assert(live[texture - SPRITE_TEXTURE]);
        text_draws++;
    }
}

static void set_text(int row, const char *text)
{
    Sint32 start = (TABLE_ENTRIES + 1) * sizeof(Sint32);

    memset(catalog, 0, sizeof(catalog));
    catalog[TABLE_ENTRIES] = -1;
    catalog[row] = start;
    catalog[row + 1] = start;
    strcpy((char *)catalog + start, text);
    file_size = start + (Sint32)strlen(text) + 4;
    memset((char *)catalog + file_size - 3, ' ', 3);
}

static void expect_load(Bool present)
{
    load_base = allocations;
    mission_message_load();
    if (present) {
        assert(message_sprite != NULL && live[message_sprite - sprites]);
    } else {
        assert(message_sprite == NULL);
    }
    assert(allocations == load_base);
}

/* the tasks at level */
static int level_tasks(int level)
{
    struct task *task = task_levels[level];
    int count = 0;

    if (task != NULL) {
        do {
            count++;
            task = task->next;
        } while (task != task_levels[level]);
    }
    return count;
}

/* step and draw until the message ends, as the stage does */
static void run_to_end(void)
{
    int steps;

    for (steps = 0; task_levels[MESSAGE_LEVEL] != NULL; steps++) {
        assert(steps < 400);
        task_step_all();
        task_draw_all();
    }
    task_step_all();
    assert(task_levels[WINDOW_LEVEL] == NULL);
    check_freed();
}

/* the message's task owns the sprite it shows from its start to its end */
static void lifetimes(void)
{
    struct text_sprite *shown;
    int before;

    stage = STAGE_CITY_ESCAPE;
    game_state.text_language = TEXT_ENGLISH;
    game_state.mission = MISSION_FIRST;
    game_state.unk_0b = 1;
    filename = "MISSIONE.PRS";
    expected = "Escape from the city.";
    set_text(stage * MISSIONS, expected);
    task_init();

    /* a load without a start, and a second load that frees its sprite */
    expect_load(TRUE);
    shown = message_sprite;
    expect_load(TRUE);
    assert(!live[shown - sprites]);

    /* a start, a second start and a load while the message shows. none
     * makes a task or touches the shown sprite */
    shown = message_sprite;
    mission_message_start();
    assert(level_tasks(MESSAGE_LEVEL) == 1 && level_tasks(WINDOW_LEVEL) == 1);
    mission_message_start();
    assert(level_tasks(MESSAGE_LEVEL) == 1 && level_tasks(WINDOW_LEVEL) == 1);
    before = reads;
    expect_load(TRUE);
    assert(message_sprite == shown && reads == before);
    text_draws = 0;
    run_to_end();
    assert(text_draws > 0 && !live[shown - sprites] && message_sprite == NULL);
    assert(allocations == 0);

    /* a load after the end makes a new sprite */
    expect_load(TRUE);
    assert(message_sprite != shown);

    /* a start whose task can't be made frees the sprite */
    shown = message_sprite;
    heap_full = TRUE;
    mission_message_start();
    heap_full = FALSE;
    assert(task_levels[MESSAGE_LEVEL] == NULL && message_sprite == NULL);
    assert(!live[shown - sprites] && allocations == 0);

    /* a message without its window: one whose record can't be made, and
     * one whose window the stage destroys first, as play_stop does */
    expect_load(TRUE);
    shown = message_sprite;
    calloc_fails_at = callocs + 2;
    mission_message_start();
    assert(level_tasks(MESSAGE_LEVEL) == 1 &&
           task_levels[WINDOW_LEVEL] == NULL);
    assert(task_levels[MESSAGE_LEVEL]->extra.task == NULL);
    run_to_end();
    assert(!live[shown - sprites] && allocations == 0);
    expect_load(TRUE);
    shown = message_sprite;
    mission_message_start();
    task_destroy_levels_2_to_5();
    assert(task_levels[MESSAGE_LEVEL]->extra.task == NULL);
    run_to_end();
    assert(!live[shown - sprites] && allocations == 0);

    /* the message destroyed first, as a destroyed level 0 does. its window
     * ends at the next step */
    expect_load(TRUE);
    shown = message_sprite;
    mission_message_start();
    task_destroy_level(MESSAGE_LEVEL);
    assert(!live[shown - sprites] && level_tasks(WINDOW_LEVEL) == 1);
    task_step_all();
    assert(task_levels[WINDOW_LEVEL] == NULL && allocations == 0);
    check_freed();

    /* a load and a start after the last end */
    expect_load(TRUE);
    shown = message_sprite;
    mission_message_start();
    task_destroy_all();
    assert(!live[shown - sprites] && message_sprite == NULL);
    assert(allocations == 0);
    check_freed();
}

/* a row past the directory reads no offset from the texts after it, and a
 * text ends inside the file's size */
static void directory_bounds(void)
{
    const Sint32 start = (TABLE_ENTRIES + 1) * sizeof(Sint32);
    const char *text;

    set_text(TABLE_ENTRIES - 2, "The last row.");
    text = mission_text_entry(catalog, file_size, TABLE_ENTRIES - 1);
    assert(text != NULL && strcmp(text, "The last row.") == 0);
    /* the texts' first word holds the offset of a text */
    catalog[TABLE_ENTRIES + 1] = start;
    assert(mission_text_entry(catalog, file_size, TABLE_ENTRIES + 1) == NULL);
    assert(mission_text_entry(catalog, file_size, -1) == NULL);

    /* the terminator lies just past the size the read gave, where the
     * workspace holds zeros */
    stage = STAGE_CITY_ESCAPE;
    game_state.text_language = TEXT_ENGLISH;
    game_state.mission = MISSION_FIRST;
    filename = "MISSIONE.PRS";
    expected = "Unended.";
    set_text(stage * MISSIONS, expected);
    file_size = start + (Sint32)strlen(expected);
    memset(work, 0, sizeof(work));
    expect_load(FALSE);
    file_size++;
    expect_load(TRUE);
    mission_message_free();
}

int main(void)
{
    static const char translation[] =
        "A translated title-card caption can use more than sixty-four bytes.\n"
        "The next line can be shorter.\nThe last one fits as well.";

    game_state.text_language = TEXT_ENGLISH;
    game_state.mission = MISSION_TIMED;
    expect_load(FALSE);
    assert(reads == 0);
    mission_letters[TEXT_ENGLISH] = "E";
    filename = "MISSIONE.PRS";
    set_text(CART_TEXTS_TAILS * MISSIONS + MISSION_TIMED, "%1d min %2d sec");
    expected = "4 min  5 sec";
    expect_load(TRUE);
    file_size = -1;
    expect_load(FALSE);

    game_state.text_language = TEXT_JAPANESE;
    driver = PLAYER_ROUGE;
    mission_letters[TEXT_JAPANESE] = "J";
    filename = "MISSIONJ.PRS";
    set_text(CART_TEXTS_ROUGE * MISSIONS + MISSION_TIMED, "%1d:%02d");
    expected = "3:00";
    expect_load(TRUE);
    file_size = sizeof(Sint32);
    expect_load(FALSE);
    set_text(CART_TEXTS_ROUGE * MISSIONS + MISSION_TIMED, "Time: %1d");
    expect_load(FALSE);
    set_text(CART_TEXTS_ROUGE * MISSIONS + MISSION_TIMED, "\x83");
    expect_load(FALSE);

    stage = STAGE_CITY_ESCAPE;
    game_state.text_language = TEXT_FRENCH;
    mission_letters[TEXT_FRENCH] = "F";
    filename = "MISSIONF.PRS";
    game_state.mission = MISSION_FIRST;
    expected = translation;
    set_text(stage * MISSIONS, expected);
    heap_full = TRUE;
    expect_load(FALSE);
    heap_full = FALSE;
    expect_load(TRUE);
    width = 1025;
    expect_load(FALSE);
    width = 320;
    expect_load(TRUE);
    catalog[stage * MISSIONS + 1] = catalog[stage * MISSIONS] + 5;
    expect_load(FALSE);
    game_state.text_language = -1;
    game_state.mission = -1;
    reads = 0;
    expect_load(FALSE);
    assert(reads == 0);

    directory_bounds();
    lifetimes();
    return 0;
}
