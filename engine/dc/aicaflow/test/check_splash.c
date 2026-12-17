/* AICAflow's splash (splash.h), on the PC over AICAflow's software sound
 * chip, a frame at a time as the logos' task runs it: its sound loads, plays
 * and rings out, and gives back all of sound memory it took; its strips
 * reach a stand-in for Ninja's njDrawPolygon, on the screen; and Start cuts
 * it short. aicaflow.mk's check goal builds it with its main() renamed to
 * check_main() */
#include <engine/dc/aicaflow/aicaflow_shinobi.h>
#include <engine/dc/aicaflow/splash.h>

#include <aica.h>
#include <aicaflow/host.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the stand-ins, by their paths */
#include "include/kos.h"
#include "include/ninja.h"

/* AICAflow's software sound chip */
#include "host_chip.h"

/* AICAflow's timeline, which splash.c follows */
#include "splash_timeline.h"

/* clang-format, which doesn't know #embed, would split its file name */
/* clang-format off */
static const uint8_t firmware[] = {
#embed <aicaflow.drv>
};
/* clang-format on */

/* a frame, about as long as the game's */
#define FRAME_MS 16
#define SCREEN_WIDTH 640.0F
#define SCREEN_HEIGHT 480.0F
/* the delay ring of the splash's DSP program */
#define RING_BYTES (128U * 1024U)
/* the splash's picture, and the most its sound's tail adds (splash.c's
 * SOUND_TAIL_MAX) */
#define PICTURE_MS ((uint32_t)(SPLASH_SECONDS * 1000.0F))
#define TAIL_MOST_MS 2000U
/* the chip alone is close, until the name comes in */
#define CLOSE_FROM_MS ((uint32_t)(splash_moves[0].t1 * 1000.0F))
#define NAME_FROM_MS ((uint32_t)(NAME_FROM * 1000.0F))
/* "flow", the name's last word, is drawn black until the chord lands */
#define WORD_FROM_MS ((uint32_t)(WORD_FADE_FROM * 1000.0F))
/* the close chip's centre lines fill most of the screen's height */
#define CLOSE_LEAST 400.0F
/* the logo has landed half a second after its last move ends, until it
 * fades */
#define LAST_MOVE (sizeof(splash_moves) / sizeof(splash_moves[0]) - 1U)
#define LANDED_FROM_MS ((uint32_t)(splash_moves[LAST_MOVE].t1 * 1000.0F) + 500U)
#define LANDED_UNTIL_MS ((uint32_t)(FADE_OUT_START * 1000.0F))
/* how many screens from the screen's middle a vertex may lie: the close-up on
 * the chip draws the name past the screen's right edge, which the PVR clips */
#define FAR_OFF 4.0F
/* splash.c's most vertices a polygon */
#define STRIP_VERTICES 128
/* the landed logo: its centre lines span 746 of the view's 817 units, which
 * zoom 1 draws 600 pixels wide, so 548 pixels, and the strokes add their
 * width; it holds still at zoom 1 while it rings */
#define LANDED_LEAST 540.0F
#define LANDED_MOST 600.0F
/* the DSP's output, on a scale of 32768, that says the sound rings: the
 * fanfare's landing sends its brass into the DSP's resonators, which ring it
 * on for seconds */
#define RINGING 256

static int failures;

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        failures++;
    }
}

/* what a frame drew. off counts each vertex far off the screen or at no depth,
 * each opaque one not opaque, and each polygon drawn with the fog on, under
 * other blending, or of fewer than three vertices */
static struct {
    int opaque, translucent, vertices, longest, off;
    int black; /* the opaque cores' vertices drawn black */
    float left, right, top, bottom;
} drawn;

/* njColorBlendingMode's source and destination factors */
static Int source_factor, destination_factor;
static int fog_off;

void njColorBlendingMode(Int target, Int mode)
{
    if (target == NJD_SOURCE_COLOR) {
        source_factor = mode;
    } else if (target == NJD_DESTINATION_COLOR) {
        destination_factor = mode;
    }
}

void njFogDisable(void)
{
    fog_off = 1;
}

void njFogEnable(void)
{
    fog_off = 0;
}

void njDrawPolygon(NJS_POLYGON_VTX *polygon, Int count, Int trans)
{
    int i;

    if (trans) {
        drawn.translucent++;
    } else {
        drawn.opaque++;
    }
    drawn.vertices += count;
    if (count > drawn.longest) {
        drawn.longest = count;
    }
    if (count < 3 || !fog_off || source_factor != NJD_COLOR_BLENDING_SRCALPHA ||
        destination_factor != NJD_COLOR_BLENDING_INVSRCALPHA) {
        drawn.off++;
    }
    for (i = 0; i < count; i++) {
        const NJS_POLYGON_VTX *v = &polygon[i];

        if (v->z <= 0.0F ||
            fabsf(v->x - SCREEN_WIDTH * 0.5F) > SCREEN_WIDTH * FAR_OFF ||
            fabsf(v->y - SCREEN_HEIGHT * 0.5F) > SCREEN_HEIGHT * FAR_OFF ||
            (!trans && v->col >> 24 != 0xffU)) {
            drawn.off++;
        }
        if (!trans && (v->col & 0xffffffU) == 0) {
            drawn.black++;
        }
        drawn.left = v->x < drawn.left ? v->x : drawn.left;
        drawn.right = v->x > drawn.right ? v->x : drawn.right;
        drawn.top = v->y < drawn.top ? v->y : drawn.top;
        drawn.bottom = v->y > drawn.bottom ? v->y : drawn.bottom;
    }
}

/* the larger of the DSP's two outputs, as they stand */
static int dsp_output(void)
{
    const aica_t *chip = afx_host_debug_chip();
    int left = abs(chip->dsp.efreg[0]);
    int right = abs(chip->dsp.efreg[1]);

    return left > right ? left : right;
}

/* the chip's channels sounding */
static int channels_sounding(void)
{
    const aica_t *chip = afx_host_debug_chip();
    int count = 0;
    int channel;

    for (channel = 0; channel < AICA_VOICES; channel++) {
        count += chip->voice[channel].active;
    }
    return count;
}

static uint32_t used_bytes(void)
{
    afx_mem_stats_t stats;

    return afx_mem_stats(&stats) == 0 ? stats.used_bytes : 0;
}

/* a frame of the logos' task: AICAflow's work for the frame, as the main
 * loop does it, the splash's step and its draw */
static int frame(Bool skip)
{
    int running;

    afx_shinobi_poll();
    running = aicaflow_splash_update(skip);
    memset(&drawn, 0, sizeof(drawn));
    drawn.left = drawn.top = 1e9F;
    drawn.right = drawn.bottom = -1e9F;
    aicaflow_splash_draw();
    thd_sleep(FRAME_MS);
    return running;
}

/* the main loop's frames, for what the end gave back to settle */
static void settle(void)
{
    uint64_t start = timer_ms_gettime64();

    do {
        afx_shinobi_poll();
        thd_sleep(2);
    } while (timer_ms_gettime64() - start < 200U);
}

int main(void)
{
    uint32_t before, loaded, ms = 0;
    uint64_t start;
    int running, ringing = 0, off = 0, landed = 0, close_polygons = 0;
    int word_dark = 0;

    check(afx_init(firmware, sizeof(firmware)) == 0, "afx_init");
    before = used_bytes();

    /* the whole splash */
    aicaflow_splash_begin();
    loaded = used_bytes();
    check(loaded >= before + RING_BYTES,
          "the sound loads its DSP program's ring, its bank and its flow");
    start = timer_ms_gettime64();
    running = frame(FALSE);
    check(drawn.vertices == 0, "the first frame fades in from black");
    while (running && ms < PICTURE_MS + TAIL_MOST_MS + 1000U) {
        running = frame(FALSE);
        ms = (uint32_t)(timer_ms_gettime64() - start);
        off += drawn.off;
        if (dsp_output() > ringing) {
            ringing = dsp_output();
        }
        /* close on the chip, before the name comes in */
        if (close_polygons == 0 && ms >= CLOSE_FROM_MS && ms < NAME_FROM_MS) {
            close_polygons = drawn.opaque;
            check(drawn.bottom - drawn.top > CLOSE_LEAST,
                  "the close chip fills most of the screen's height");
        }
        /* the name in, the chord not yet landed */
        if (!word_dark && ms >= (NAME_FROM_MS + WORD_FROM_MS) / 2U &&
            ms < WORD_FROM_MS) {
            word_dark = 1;
            check(drawn.black > 0, "\"flow\" is dark until the chord lands");
        }
        /* landed, at full colour, out of the fog */
        if (!landed && ms >= LANDED_FROM_MS && ms < LANDED_UNTIL_MS) {
            landed = 1;
            check(drawn.black == 0,
                  "\"flow\" has faded in once the logo lands");
            check(drawn.opaque > close_polygons,
                  "the name comes in after the chip");
            check(drawn.opaque > 0 && drawn.translucent > 0,
                  "the landed logo draws cores and edges");
            check(drawn.longest <= STRIP_VERTICES,
                  "a long stroke goes to njDrawPolygon in pieces");
            check(drawn.right - drawn.left > LANDED_LEAST &&
                      drawn.right - drawn.left < LANDED_MOST,
                  "the landed logo is as wide as AICAflow's");
            check(drawn.left + drawn.right > 620.0F &&
                      drawn.left + drawn.right < 660.0F,
                  "the landed logo is in the screen's middle");
        }
    }
    printf("== the splash ran %u ms, the DSP rang %d at most, %u bytes of "
           "sound memory\n",
           ms, ringing, loaded - before);
    check(close_polygons > 0, "the splash comes close on the chip");
    check(landed, "the splash reaches its landing");
    check(word_dark, "the splash draws the name before the chord lands");
    check(!running, "the splash ends");
    check(ms >= PICTURE_MS && ms <= PICTURE_MS + TAIL_MOST_MS + 200U,
          "the splash ends after its picture, once its sound rings out");
    check(ringing > RINGING, "the sound rings the chip's DSP");
    check(off == 0, "every strip lies on the screen, drawn as it should be");
    check(drawn.vertices == 0, "the last frame draws nothing");
    aicaflow_splash_end();
    settle();
    check(used_bytes() == before, "the end gives back the sound memory");
    check(dsp_output() == 0, "the end silences the DSP");
    check(afx_dsp_scene_disable() != 0, "the end turns the DSP program off");

    /* Start at one second */
    aicaflow_splash_begin();
    start = timer_ms_gettime64();
    ms = 0;
    running = frame(FALSE);
    while (running && ms < 5000U) {
        running = frame(ms >= 1000U);
        ms = (uint32_t)(timer_ms_gettime64() - start);
    }
    printf("== Start at 1000 ms ended the splash at %u ms\n", ms);
    check(ms >= 1000U && ms <= 1700U,
          "Start fades the splash out over half a second");
    aicaflow_splash_end();
    settle();
    check(channels_sounding() == 0 && dsp_output() == 0,
          "a skip's end silences the sound");
    /* the stopped flow holds its bank until AICAflow recycles its instance */
    check(used_bytes() == before, "a skip's end gives back the sound memory");

    /* an end with nothing begun, and twice */
    aicaflow_splash_end();
    aicaflow_splash_end();
    check(!aicaflow_splash_update(FALSE), "an ended splash runs no more");

    afx_shutdown();
    printf(failures == 0 ? "splash: passed\n" : "splash: %d failed\n",
           failures);
    return failures != 0;
}
