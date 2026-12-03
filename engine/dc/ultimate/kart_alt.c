/* Battle's hidden karts (kart_alt.h). Every value is Battle's: CartD's
 * tunings (data 0x36CC, records 9 to 14), driver sounds (data 0x3AD4) and
 * race voices (fn_80_82C8, fn_80_5C38), advertiseD's preview stats (data
 * 0x81D4) and HIDE portraits (kartRace's kartrace_sprx, data 0x72CB0);
 * ~/.local/state/sa2-ultimate/extras/handoff/HANDOFF_kart_alt_drivers.md */
#include <ninja.h>
#include <sg_xpt.h>
#include <string.h>

#include "cart/course.h"
#include "engine/dc/pvm.h"
#include "engine/dc/ultimate/kart_alt.h"
#include "engine/dc/ultimate/land_blob.h"
#include "save/save.h"
#include "system/areas.h"
#include "system/flags.h"
#include "system/loader.h"

#define KART_TEXTURES 68
/* the blob's root: a count, then (object, 0) by kart */
#define BLOB_ROOT (4 + KART_ALT_KARTS * 8)
/* the record bits' bytes in save_data.unk_2c (emblems.c holds 0 to 8) */
#define RECORD_BYTE 9

static const struct cart_tuning tunings[KART_ALT_KARTS] = {
    {0.07F, -0.02F, -0.01F, 16.0F, 0.25F, 1.7F, 1.05F, 8.0F, 0.5F,
     16.0F}, /* Sonic */
    {0.15F, -0.03F, -0.02F, 13.0F, 0.25F, 1.2F, 1.05F, 7.0F, 1.5F,
     16.0F}, /* Knuckles */
    {0.07F, -0.03F, -0.02F, 14.0F, 0.15F, 1.2F, 1.05F, 7.0F, 1.5F,
     16.0F}, /* Tails */
    {0.055F, -0.08F, -0.05F, 15.5F, 0.7F, 1.0F, 1.05F, 7.0F, 1.8F,
     16.0F}, /* Eggman */
    {0.03F, -0.03F, -0.02F, 20.0F, 0.25F, 1.2F, 1.05F, 7.0F, 1.5F,
     20.0F}, /* Shadow */
    {0.085F, -0.08F, -0.05F, 15.5F, 0.3F, 3.0F, 1.05F, 7.0F, 1.8F,
     16.0F}, /* Rouge */
};
/* launch and boost, -1 none */
static const Sint8 sounds[KART_ALT_KARTS][2] = {
    {0, 1}, {4, 5}, {-1, -1}, {10, 11}, {2, 3}, {-1, -1},
};
/* goal, first place, last place, by kart */
static const Sint16 voices[KART_ALT_KARTS][3] = {
    {0x639, 0x62b, 0x62d}, {0x520, 0x522, 0x524}, {0x6a7, 0x697, 0x699},
    {0x694, 0x696, 0x698}, {0x60e, 0x624, 0x622}, {0x521, 0x523, 0x525},
};
/* by menu driver: its kart, and the hidden kart's preview stats */
static const Sint8 driver_karts[KART_ALT_DRIVERS] = {0, 2, 1, 4, 3, 5};
static const Sint32 driver_stats[KART_ALT_DRIVERS][4] = {
    {20, 11, 3, 7}, {18, 10, 4, 6},  {15, 18, 6, 9},
    {22, 5, 4, 8},  {17, 8, 10, 20}, {17, 14, 10, 10},
};
/* the HIDE portraits: Sonic, Tails (a Chao), Shadow, Eggman, Knuckles,
 * Rouge (a robot), and the cell of each character code */
NJS_TEXANIM kart_alt_portrait_cells[KART_ALT_KARTS] = {
    {37, 37, 18, 18, 100, 0, 174, 74, 0, 0},
    {38, 37, 19, 18, 178, 0, 254, 74, 0, 0},
    {37, 37, 18, 18, 100, 78, 174, 152, 0, 0},
    {37, 37, 18, 18, 178, 78, 252, 152, 0, 0},
    {37, 37, 18, 18, 100, 156, 174, 230, 0, 0},
    {37, 37, 18, 18, 178, 156, 252, 230, 0, 0},
};
static const Sint8 character_cells[8] = {0, 2, 1, 3, 4, 5, 1, 3};

static Uint32 *blob;
static NJS_TEXNAME texture_names[KART_TEXTURES];
static NJS_TEXLIST textures = {texture_names, KART_TEXTURES};
static NJS_TEXNAME portrait_names[1];
static NJS_TEXLIST portraits = {portrait_names, 1};
static Bool textures_ready, portraits_ready;
static Uint8 slots; /* kart_alt_set_slot's karts, a bit by kart */

static Bool load_pvm(const char *name, NJS_TEXLIST *list)
{
    Sint32 size =
        loader_read_prs_buffer(name, WORK_AREA, WORK_AREA_END - WORK_AREA);

    return size >= 0 && texture_load_pvm_memory(WORK_AREA, (Uint32)size, list);
}

void kart_alt_release(void)
{
    if (textures_ready) {
        njReleaseTexture(&textures);
    }
    if (portraits_ready) {
        njReleaseTexture(&portraits);
    }
    textures_ready = FALSE;
    portraits_ready = FALSE;
    if (blob != NULL) {
        ultimate_land_free((struct land_table *)blob);
        blob = NULL;
    }
    slots = 0;
}

Bool kart_alt_load(Bool with_portraits)
{
    if (kart_alt_ready() && (!with_portraits || portraits_ready)) {
        return TRUE;
    }
    kart_alt_release();
    blob = (Uint32 *)ultimate_blob_load("BT_KART_ALT.PRS", BLOB_ROOT);
    if (blob == NULL || blob[0] != KART_ALT_KARTS) {
        kart_alt_release();
        return FALSE;
    }
    textures_ready = load_pvm("BT_KARTEX_TEX.PRS", &textures);
    if (textures_ready && with_portraits) {
        portraits_ready = load_pvm("BT_KARTRACE_SPRX.PRS", &portraits);
    }
    if (!textures_ready || (with_portraits && !portraits_ready)) {
        kart_alt_release();
        return FALSE;
    }
    return TRUE;
}

Bool kart_alt_ready(void)
{
    return blob != NULL && textures_ready;
}

NJS_CNK_OBJECT *kart_alt_object(int kart)
{
    if (!kart_alt_ready() || kart < 0 || kart >= KART_ALT_KARTS) {
        return NULL;
    }
    return (NJS_CNK_OBJECT *)blob[1 + kart * 2];
}

NJS_TEXLIST *kart_alt_textures(void)
{
    return textures_ready ? &textures : NULL;
}

NJS_TEXLIST *kart_alt_portraits(void)
{
    return portraits_ready ? &portraits : NULL;
}

int kart_alt_character_cell(int character)
{
    return character >= 0 && character < 8 ? character_cells[character] : 0;
}

Bool kart_alt_open(int driver)
{
    return driver >= 0 && driver < KART_ALT_DRIVERS && kart_alt_ready() &&
           game_flags[FLAG_RANKED(driver + 1)] != 0;
}

int kart_alt_driver_kart(int driver)
{
    return driver >= 0 && driver < KART_ALT_DRIVERS ? driver_karts[driver] : 0;
}

const Sint32 *kart_alt_driver_stats(int driver)
{
    return driver_stats[driver >= 0 && driver < KART_ALT_DRIVERS ? driver : 0];
}

const struct cart_tuning *kart_alt_tuning(int kart)
{
    return &tunings[kart >= 0 && kart < KART_ALT_KARTS ? kart : 0];
}

void kart_alt_set_slot(int model, Bool on)
{
    int kart = model - CART_MODEL_SONIC;

    if (kart < 0 || kart >= KART_ALT_KARTS) {
        return;
    }
    if (on) {
        slots |= (Uint8)(1 << kart);
    } else {
        slots &= (Uint8) ~(1 << kart);
    }
}

Bool kart_alt_slot(int model)
{
    int kart = model - CART_MODEL_SONIC;

    return kart >= 0 && kart < KART_ALT_KARTS && (slots & (1 << kart)) != 0;
}

int kart_alt_sound(int kart, int which)
{
    if (kart < 0 || kart >= KART_ALT_KARTS || which < 0 || which > 1) {
        return -1;
    }
    return sounds[kart][which];
}

static Uint16 record_bits(void)
{
    return (Uint16)(save_data.unk_2c[RECORD_BYTE] |
                    save_data.unk_2c[RECORD_BYTE + 1] << 8);
}

static void set_record_bits(Uint16 bits)
{
    save_data.unk_2c[RECORD_BYTE] = (Uint8)bits;
    save_data.unk_2c[RECORD_BYTE + 1] = (Uint8)(bits >> 8);
}

Bool kart_alt_record_bit(int course, int place)
{
    if (course < 0 || course >= SAVE_KART_RECORDS || place < 0 ||
        place >= SAVE_BEST) {
        return FALSE;
    }
    return (record_bits() >> (course * SAVE_BEST + place) & 1) != 0;
}

void kart_alt_record(int course, const struct save_kart_record *before)
{
    const struct save_kart_record *now;
    Uint16 bits;
    int place, i, base;

    if (course < 0 || course >= SAVE_KART_RECORDS) {
        return;
    }
    now = &save_data.kart_records[course];
    for (place = 0; place < SAVE_BEST; place++) {
        if (memcmp(&now->best[place], &before->best[place],
                   sizeof(now->best[place])) != 0) {
            break;
        }
    }
    if (place == SAVE_BEST) {
        return;
    }
    bits = record_bits();
    base = course * SAVE_BEST;
    for (i = SAVE_BEST - 1; i > place; i--) {
        if (bits >> (base + i - 1) & 1) {
            bits |= (Uint16)(1 << (base + i));
        } else {
            bits &= (Uint16) ~(1 << (base + i));
        }
    }
    if (KART_ALT_BITS & 1) {
        bits |= (Uint16)(1 << (base + place));
    } else {
        bits &= (Uint16) ~(1 << (base + place));
    }
    set_record_bits(bits);
}

/* a voice needs the race this far on, and this long since the racer's last */
#define VOICE_STEPS 700
#define VOICE_SINCE 300
#define VOICE_HOLD 15
#define LAST_PLACE 6

int kart_alt_voice_step(struct kart_alt_voices *v, int old, int new_place,
                        Bool player, Uint32 steps)
{
    int voice = -1;

    if (player) {
        if (old == 1 || new_place != 1) {
            if (old == 1 && new_place == 1) {
                if (++v->first == VOICE_HOLD && steps > VOICE_STEPS &&
                    v->since > VOICE_SINCE) {
                    voice = 1;
                    v->since = 0;
                }
            } else if (old == LAST_PLACE || new_place != LAST_PLACE) {
                if (old == LAST_PLACE && new_place == LAST_PLACE &&
                    ++v->last == VOICE_HOLD && steps > VOICE_STEPS &&
                    v->since > VOICE_SINCE) {
                    voice = 2;
                    v->since = 0;
                }
            } else {
                v->last = 0;
            }
        } else {
            v->first = 0;
        }
    }
    /* every racer counts each pass, a voice's included */
    if (v->since < 0x7fff) {
        v->since++;
    }
    return voice;
}

int kart_alt_voice_id(int model, Bool hidden, int which)
{
    int kart = model - CART_MODEL_SONIC;

    if (kart < 0 || kart >= KART_ALT_KARTS || which < 0 || which > 2) {
        return -1;
    }
    /* the hidden Chao kart and robot craft have none */
    if (hidden && (kart == CART_MODEL_TAILS - CART_MODEL_SONIC ||
                   kart == CART_MODEL_ROUGE - CART_MODEL_SONIC)) {
        return -1;
    }
    return voices[kart][which];
}
