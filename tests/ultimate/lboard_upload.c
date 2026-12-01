/* the leaderboards' uploads (engine/dc/ultimate/lboard/upload.c): which of
 * the save's bests go to which board, the tainted ones held back, the
 * LB_SUBMIT frame, and the resend after a dropped submit */
#include <assert.h>
#include <string.h>

#include "engine/dc/ultimate/lboard/upload.c"

struct save_data save_data;
static Bool ready = TRUE;
static int sends;
static Uint8 last[512];
static int last_size;
static Uint32 tainted_stages;

Bool online_leaderboards_ready(void)
{
    return ready;
}

void online_send(int kind, const void *bytes, int size)
{
    assert(kind == LB_SUBMIT && size <= (int)sizeof(last));
    memcpy(last, bytes, (size_t)size);
    last_size = size;
    sends++;
}

Sint32 save_record_score(const struct save_record *record)
{
    return (Sint32)(record->score_low | (Uint32)record->score_high << 16);
}

Bool ultimate_tainted(enum ultimate_taint kind, int index)
{
    return kind == TAINT_STAGE && index < 32 && (tainted_stages >> index & 1);
}

static Uint32 get32(const Uint8 *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (Uint32)p[3] << 24;
}

static void set_time(struct save_time *t, int minute, int second, int hundredths)
{
    t->minute = (Sint8)minute;
    t->second = (Sint8)second;
    t->hundredths = (Sint8)hundredths;
}

int main(void)
{
    struct lb_entry out[LB_BOARDS];
    struct save_record *ce = &save_data.stages[13].records[0][0];
    int count;

    /* City Escape (board 0): 1:02.50, 12345 points; Green Hill (board 30,
     * stage 34) tainted; a kart time (board 31) */
    set_time(&ce->time, 1, 2, 50);
    ce->score_low = 12345;
    set_time(&save_data.stages[34].records[0][0].time, 0, 50, 0);
    set_time(&save_data.kart_records[0].best[0].time, 2, 0, 1);
    /* a new save's empty time (30:00.00) never goes */
    set_time(&save_data.stages[16].records[0][0].time, 30, 0, 0);
    tainted_stages = 0;
    count = lb_entries(out);
    assert(count == 3);
    assert(out[0].board == 0 && out[0].score == 12345 && out[0].time == 6250);
    assert(out[1].board == 30 && out[2].board == 31 && out[2].score == 12001);
    assert(!lb_time_board(0) && lb_time_board(31) && lb_time_board(8));

    /* a GAMEPLAY-tainted best is held back (stage index 34 is past the stub's
     * 32 bits: taint City Escape instead) */
    tainted_stages = 1u << 13;
    count = lb_entries(out);
    assert(count == 2 && out[0].board == 30);
    tainted_stages = 0;

    /* the submit: console id, count, then board, score, time per entry */
    memcpy(save_data.console_id, "\1\2\3\4\5\6", 6);
    lb_upload_reset();
    lb_upload_arm();
    assert(lb_upload_busy());
    lb_upload_poll();
    assert(sends == 1 && last_size == 7 + 9 * 3);
    assert(memcmp(last, "\1\2\3\4\5\6", 6) == 0 && last[6] == 3);
    assert(last[7] == 0 && get32(last + 8) == 12345 && get32(last + 12) == 6250);
    /* no answer yet: nothing more goes */
    lb_upload_poll();
    assert(sends == 1);
    /* dropped: sent again after the wait */
    lb_upload_stored((const Uint8 *)"\0\0", 2);
    for (count = 0; count < RETRY_WAIT; count++) {
        lb_upload_poll();
    }
    assert(sends == 1);
    lb_upload_poll();
    assert(sends == 2);
    /* stored: nothing is sent again until a best changes */
    lb_upload_stored((const Uint8 *)"\1\3", 2);
    assert(!lb_upload_busy());
    lb_upload_poll();
    assert(sends == 2);
    set_time(&ce->time, 1, 1, 0);
    lb_upload_poll();
    assert(sends == 3 && last[6] == 1 && last[7] == 0 && get32(last + 12) == 6100);
    /* offline: nothing */
    lb_upload_stored((const Uint8 *)"\1\1", 2);
    set_time(&ce->time, 1, 0, 0);
    ready = FALSE;
    lb_upload_poll();
    assert(sends == 3);
    return 0;
}
