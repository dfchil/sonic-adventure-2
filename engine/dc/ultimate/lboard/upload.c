/* the leaderboard's uploads: each board's best from the save, sent where it
 * differs from what the server last stored (the PC's batch at the main
 * menu, and any record bettered while online). PROTOCOL.md: LB_SUBMIT */
#include <sg_xpt.h>
#include <string.h>

#include "engine/dc/online/online.h"
#include "engine/dc/ultimate/lboard/blob.h"
#include "engine/dc/ultimate/toggles.h"
#include "save/save.h"

/* an entry is sent only for 0 < time < 30:00.00, a new save's empty time */
#define TIME_LIMIT 180000
/* a LB_STORED not heard in this many frames: the pass is over */
#define STORED_WAIT 300
/* a submit the server dropped (one a second): try again this much later */
#define RETRY_WAIT 120

enum source { STAGE, CART, KART, BOSS };
struct board {
    Uint8 source, index;
};
/* the PC/360's 37 boards, in its order (LBBOARD_HERO1 on) */
static const struct board boards[LB_BOARDS] = {
    {STAGE, 13},
    {STAGE, 16},
    {STAGE, 9},
    {STAGE, 10},
    {STAGE, 3},
    {STAGE, 5},
    {STAGE, 17},
    {STAGE, 7},
    {CART, SAVE_CART_OTHERS},
    {STAGE, 23},
    {STAGE, 28},
    {STAGE, 25},
    {STAGE, 24},
    {STAGE, 32},
    {STAGE, 22},
    {STAGE, 30},
    {STAGE, 11},
    {STAGE, 18},
    {STAGE, 21},
    {STAGE, 14},
    {STAGE, 26},
    {STAGE, 27},
    {STAGE, 12},
    {STAGE, 8},
    {STAGE, 4},
    {CART, SAVE_CART_ROUGE},
    {STAGE, 6},
    {STAGE, 44},
    {STAGE, 43},
    {STAGE, 40},
    {STAGE, 34},
    {KART, 0},
    {KART, 1},
    {KART, 2},
    {BOSS, 0},
    {BOSS, 1},
    {BOSS, 2},
};

static struct {
    Uint32 score, time;
} sent[LB_BOARDS];
static struct lb_entry pending[LB_BOARDS];
static int pending_count;
static Bool armed, waiting;
static int wait_frames, retry_frames;

static Uint32 hundredths(const struct save_time *t)
{
    return ((Uint32)t->minute * 60 + (Uint32)t->second) * 100 +
           (Uint32)t->hundredths;
}

Bool lb_time_board(int board)
{
    return board >= 0 && board < LB_BOARDS && boards[board].source != STAGE;
}

int lb_entries(struct lb_entry *out)
{
    const struct save_record *record;
    Uint32 time, score;
    int i, count = 0;

    for (i = 0; i < LB_BOARDS; i++) {
        record = NULL;
        switch (boards[i].source) {
        case STAGE:
            record = &save_data.stages[boards[i].index].records[0][0];
            time = hundredths(&record->time);
            score = (Uint32)save_record_score(record);
            break;
        case CART:
            time = hundredths(
                &save_data.cart_stage[boards[i].index].records[0][0].time);
            score = time;
            break;
        case KART:
            time = hundredths(
                &save_data.kart_records[boards[i].index].best[0].time);
            score = time;
            break;
        default:
            time = hundredths(
                &save_data.boss_totals[boards[i].index].records[0][0].time);
            score = time;
            break;
        }
        (void)record;
        /* a best set with a GAMEPLAY toggle off its default never reaches
         * the boards (ULTIMATE.md, Overlays and toggles) */
        if (time == 0 || time >= TIME_LIMIT || score > SAVE_SCORE_MAX ||
            ultimate_tainted((enum ultimate_taint)boards[i].source,
                             boards[i].index)) {
            continue;
        }
        out[count].board = (Uint8)i;
        out[count].score = score;
        out[count].time = time;
        count++;
    }
    return count;
}

void lb_upload_reset(void)
{
    memset(sent, 0, sizeof(sent));
    pending_count = 0;
    armed = waiting = FALSE;
    wait_frames = retry_frames = 0;
}

void lb_upload_arm(void)
{
    armed = TRUE;
}

Bool lb_upload_busy(void)
{
    return armed || waiting;
}

static void put32(Uint8 *at, Uint32 v)
{
    at[0] = (Uint8)v;
    at[1] = (Uint8)(v >> 8);
    at[2] = (Uint8)(v >> 16);
    at[3] = (Uint8)(v >> 24);
}

void lb_upload_poll(void)
{
    static struct lb_entry now[LB_BOARDS];
    static Uint8 frame[7 + 9 * LB_BOARDS];
    int count, i;

    if (!online_leaderboards_ready()) {
        return;
    }
    if (waiting) {
        if (++wait_frames > STORED_WAIT) {
            waiting = FALSE;
            armed = FALSE;
        }
        return;
    }
    if (retry_frames > 0) {
        retry_frames--;
        return;
    }
    count = lb_entries(now);
    pending_count = 0;
    for (i = 0; i < count; i++) {
        if (sent[now[i].board].score != now[i].score ||
            sent[now[i].board].time != now[i].time) {
            pending[pending_count++] = now[i];
        }
    }
    if (pending_count == 0) {
        armed = FALSE;
        return;
    }
    memcpy(frame, save_data.console_id, 6);
    frame[6] = (Uint8)pending_count;
    for (i = 0; i < pending_count; i++) {
        frame[7 + i * 9] = pending[i].board;
        put32(frame + 8 + i * 9, pending[i].score);
        put32(frame + 12 + i * 9, pending[i].time);
    }
    online_send(LB_SUBMIT, frame, 7 + 9 * pending_count);
    waiting = TRUE;
    wait_frames = 0;
}

void lb_upload_stored(const Uint8 *bytes, int size)
{
    int i;

    if (!waiting || size < 2) {
        return;
    }
    waiting = FALSE;
    if (bytes[0] == 0) {
        /* dropped (one a second): again shortly */
        retry_frames = RETRY_WAIT;
        return;
    }
    for (i = 0; i < pending_count; i++) {
        sent[pending[i].board].score = pending[i].score;
        sent[pending[i].board].time = pending[i].time;
    }
    pending_count = 0;
    armed = FALSE;
}
