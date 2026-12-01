/* Battle's hidden karts (engine/dc/ultimate/kart_alt.c): the records' hidden
 * bits as times go in and shift, the race voices' counters, and the voice
 * table */
#include <assert.h>
#include <string.h>

#include "engine/dc/ultimate/kart_alt.c"

struct game_state game_state;
struct save_data save_data;
Uint8 game_flags[GAME_FLAGS];

static void put(int course, int place, int minute, int character)
{
    struct save_kart_time *t = &save_data.kart_records[course].best[place];

    t->time.minute = (Sint8)minute;
    t->time.second = 0;
    t->time.hundredths = 0;
    t->character = (Sint8)character;
}

/* insert a time at place on course, the slower ones moving down, as
 * save_record_kart_time does, with the hidden bit hidden */
static void insert(int course, int place, int minute, Bool hidden)
{
    struct save_kart_record before = save_data.kart_records[course];
    int i;

    for (i = SAVE_BEST - 1; i > place; i--) {
        save_data.kart_records[course].best[i] = save_data.kart_records[course].best[i - 1];
    }
    put(course, place, minute, 0);
    KART_ALT_BITS = (Uint8)(hidden ? 1 : 0);
    kart_alt_record(course, &before);
}

static void record_bits_shift(void)
{
    memset(&save_data, 0, sizeof(save_data));
    put(0, 0, 3, 0);
    put(0, 1, 4, 0);
    put(0, 2, 5, 0);
    /* a hidden time at 0 */
    insert(0, 0, 2, TRUE);
    assert(kart_alt_record_bit(0, 0) && !kart_alt_record_bit(0, 1) && !kart_alt_record_bit(0, 2));
    /* then a plain one at 0: the hidden one moves to 1 */
    insert(0, 0, 1, FALSE);
    assert(!kart_alt_record_bit(0, 0) && kart_alt_record_bit(0, 1) && !kart_alt_record_bit(0, 2));
    /* a hidden one at 2: the old 2 drops */
    insert(0, 2, 2, TRUE);
    assert(!kart_alt_record_bit(0, 0) && kart_alt_record_bit(0, 1) && kart_alt_record_bit(0, 2));
    /* a plain one at 1: bit 1 moves to 2, bit 2 drops */
    insert(0, 1, 1, FALSE);
    assert(!kart_alt_record_bit(0, 0) && !kart_alt_record_bit(0, 1) && kart_alt_record_bit(0, 2));
    /* no change: nothing */
    {
        struct save_kart_record before = save_data.kart_records[0];

        KART_ALT_BITS = 1;
        kart_alt_record(0, &before);
        assert(!kart_alt_record_bit(0, 0) && kart_alt_record_bit(0, 2));
    }
    /* the other courses keep theirs */
    insert(1, 0, 2, TRUE);
    assert(kart_alt_record_bit(1, 0) && !kart_alt_record_bit(2, 0) && kart_alt_record_bit(0, 2));
    /* the bits sit in unk_2c 9 and 10 alone */
    assert(save_data.unk_2c[8] == 0 && save_data.unk_2c[11] == 0);
}

static void voices_hold(int place, int voice)
{
    struct kart_alt_voices v;
    int i, got = -1, count = 0;

    memset(&v, 0, sizeof(v));
    v.since = 301;
    for (i = 0; i < 20; i++) {
        int r = kart_alt_voice_step(&v, place, place, TRUE, 701);

        if (r >= 0) {
            got = r;
            count++;
        }
    }
    assert(got == voice && count == 1);
    /* too early in the race, or too soon after the last: none */
    memset(&v, 0, sizeof(v));
    v.since = 301;
    for (i = 0; i < 20; i++) {
        assert(kart_alt_voice_step(&v, place, place, TRUE, 700) < 0);
    }
    memset(&v, 0, sizeof(v));
    for (i = 0; i < 20; i++) {
        assert(kart_alt_voice_step(&v, place, place, TRUE, 701) < 0);
    }
}

static void voice_counts(void)
{
    struct kart_alt_voices v;
    int i;

    voices_hold(1, 1);
    voices_hold(6, 2);
    /* a drop from 1st resets the count */
    memset(&v, 0, sizeof(v));
    v.since = 301;
    for (i = 0; i < 10; i++) {
        kart_alt_voice_step(&v, 1, 1, TRUE, 701);
    }
    kart_alt_voice_step(&v, 1, 2, TRUE, 701);
    kart_alt_voice_step(&v, 2, 1, TRUE, 701);
    assert(v.first == 0);
    /* a CPU kart: none, but its since counts */
    memset(&v, 0, sizeof(v));
    for (i = 0; i < 20; i++) {
        assert(kart_alt_voice_step(&v, 1, 1, FALSE, 701) < 0);
    }
    assert(v.since == 20);
    /* the table */
    assert(kart_alt_voice_id(CART_MODEL_SONIC, FALSE, 0) == 0x639);
    assert(kart_alt_voice_id(CART_MODEL_SHADOW, TRUE, 1) == 0x624);
    assert(kart_alt_voice_id(CART_MODEL_ROUGE, FALSE, 2) == 0x525);
    assert(kart_alt_voice_id(CART_MODEL_TAILS, TRUE, 0) < 0);
    assert(kart_alt_voice_id(CART_MODEL_ROUGE, TRUE, 1) < 0);
    assert(kart_alt_voice_id(CART_MODEL_TAILS_STORY, FALSE, 0) < 0);
    assert(kart_alt_voice_id(CART_MODEL_DOWNLOAD, FALSE, 0) < 0);
}

static void opening(void)
{
    /* nothing loaded: no driver's hidden kart is open, flag or not */
    memset(game_flags, 0, sizeof(game_flags));
    game_flags[FLAG_RANKED(1)] = 1;
    assert(!kart_alt_open(0));
    assert(kart_alt_driver_kart(1) == CART_MODEL_TAILS - CART_MODEL_SONIC);
    assert(kart_alt_driver_kart(2) == CART_MODEL_KNUCKLES - CART_MODEL_SONIC);
    assert(kart_alt_driver_stats(5)[0] == 17 && kart_alt_driver_stats(3)[1] == 5);
    assert(kart_alt_character_cell(6) == 1 && kart_alt_character_cell(4) == 4);
    assert(kart_alt_sound(2, 0) < 0 && kart_alt_sound(3, 1) == 11);
    assert(kart_alt_tuning(4)->max_speed == 20.0F);
}

int main(void)
{
    record_bits_shift();
    voice_counts();
    opening();
    return 0;
}
