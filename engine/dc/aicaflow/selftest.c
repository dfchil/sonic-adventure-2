/* the AICAflow layer's hardware self-test, which dc.mk's AICAFLOW builds and
 * src/main.c runs at boot, before the SDK's sound library starts.
 *
 * it plays AICAflow's console stream check through the layer: four seconds
 * of PCM16 stereo (441 Hz left, 882 Hz right) with a bank upload every
 * quarter second beside it, then three seconds of ADPCM mono (441 Hz). it
 * then shuts AICAflow down and gives the sound processor back, so the SDK's
 * sound library starts as it would without the test.
 *
 * under kos-tool's GD resident, it reports on the host's console through the
 * resident's write. the report is held while AICAflow runs, so the network
 * adapter, which shares the G2 bus, stays idle during the test. otherwise
 * only the tones show what happened, and the counts stay in
 * aicaflow_selftest_result for a debugger */
#include <engine/dc/aicaflow/aicaflow_shinobi.h>

#include <aicaflow/bank.h>
#include <aicaflow/host.h>
#include <aicaflow/stream.h>
#include <platform_shim.h>

#include <stddef.h>
#include <stdint.h>

/* clang-format, which doesn't know #embed, would split its file names */
/* clang-format off */
static const uint8_t firmware[] = {
#embed <aicaflow.drv>
};
static const uint8_t bank_file[] = {
#embed <long.afb>
};
/* clang-format on */

enum { CHUNK = 1024, PCM_MS = 4000, ADPCM_MS = 3000, UPLOAD_MS = 250 };

/* kos-tool's GD resident (include/kosload/gd_resident.h in kos-tool) keeps a
 * header at 0x8c004000: its magic, its version, the GD vector, then a write
 * to the host's console */
#define RESIDENT ((volatile uint32_t *)0x8c004000)
#define RESIDENT_MAGIC 0x53524447U
/* the system bus's level 4 mask of external sources, whose sound bit the
 * layer sets */
#define LEVEL4_EXTERNAL (*(volatile uint32_t *)0xa05f6924)

typedef int (*resident_write_t)(int fd, const void *buffer, unsigned count);

struct aicaflow_selftest_result {
    int init;
    uint32_t init_ms;
    int failures;
    uint32_t played[2];
    uint32_t expected[2];
    uint32_t underruns[2];
    uint32_t uploads;
};
struct aicaflow_selftest_result aicaflow_selftest_result;

/* the report, sent a line at a time: the resident sends small packets */
static char held[2048];
static unsigned held_length;

static void put_text(const char *text)
{
    while (*text != '\0' && held_length < sizeof(held) - 1) {
        held[held_length++] = *text++;
    }
}

static void put_number(int32_t value)
{
    char digits[12];
    unsigned count = 0;
    uint32_t magnitude = value < 0 ? 0U - (uint32_t)value : (uint32_t)value;

    if (value < 0) {
        put_text("-");
    }
    do {
        digits[count++] = (char)('0' + magnitude % 10);
        magnitude /= 10;
    } while (magnitude != 0);
    while (count != 0 && held_length < sizeof(held) - 1) {
        held[held_length++] = digits[--count];
    }
}

static void report_value(const char *text, int32_t value)
{
    put_text("AFX_SELFTEST ");
    put_text(text);
    put_number(value);
    put_text("\n");
}

static void report(const char *text)
{
    put_text("AFX_SELFTEST ");
    put_text(text);
    put_text("\n");
}

/* send the held lines, if the resident is there, and empty the hold */
static void send_held(void)
{
    resident_write_t write = NULL;
    unsigned from = 0;
    unsigned i;

    if (RESIDENT[0] == RESIDENT_MAGIC) {
        write = (resident_write_t)RESIDENT[3];
    }
    for (i = 0; write != NULL && i < held_length; i++) {
        if (held[i] == '\n') {
            write(1, held + from, i + 1 - from);
            from = i + 1;
        }
    }
    held_length = 0;
}

static int16_t tone(uint32_t frame, uint32_t period)
{
    int32_t x = (int32_t)(frame % period) * 4000 / (int32_t)period;
    int32_t half = x % 2000;
    int32_t y = half * (2000 - half) / 125;

    return (int16_t)(x < 2000 ? y : -y);
}

/* the AICA's 4-bit ADPCM, as AICAflow's check encodes it */
typedef struct {
    int32_t signal;
    int32_t quant;
} adpcm_t;

static uint8_t adpcm_encode(adpcm_t *state, int32_t sample)
{
    static const int32_t table[8] = {230, 230, 230, 230, 307, 409, 512, 614};
    int32_t diff = sample - state->signal;
    uint8_t code = diff < 0 ? 8 : 0;
    int32_t magnitude = (diff < 0 ? -diff : diff) * 4 / state->quant;
    int32_t x;
    int32_t quant;

    code |= (uint8_t)(magnitude > 7 ? 7 : magnitude);
    x = state->quant * ((code & 7) * 2 + 1) / 8;
    x = state->signal + (code & 8 ? -x : x);
    state->signal = x < -32768 ? -32768 : x > 32767 ? 32767 : x;
    quant = (state->quant * table[code & 7]) >> 8;
    state->quant = quant < 0x7f ? 0x7f : quant > 0x6000 ? 0x6000 : quant;
    return code;
}

static int play(int part, uint32_t format, uint32_t channels, uint32_t rate,
                uint32_t milliseconds)
{
    static int16_t pcm[2][CHUNK];
    static uint8_t packed[CHUNK / 2];
    adpcm_t encoder = {0, 0x7f};
    afx_stream_config_t config = {0};
    afx_stream_t *stream;
    uint32_t period = rate / 441U;
    uint32_t frame = 0;
    uint64_t end = 0;
    uint64_t upload = 0;
    uint64_t now;
    int failures = 0;
    int result;
    uint32_t i;

    config.channels = channels;
    config.rate_hz = rate;
    config.format = format;
    result = afx_stream_open(&config, &stream);
    if (result != 0) {
        report_value("FAIL open=", result);
        return 1;
    }
    for (;;) {
        while (afx_stream_space(stream) >= CHUNK) {
            const void *data[2] = {pcm[0], pcm[1]};

            for (i = 0; i < CHUNK; i++) {
                pcm[0][i] = tone(frame + i, period);
                pcm[1][i] = tone(frame + i, period / 2U);
            }
            if (format == AFX_STREAM_ADPCM) {
                for (i = 0; i < CHUNK; i += 2) {
                    uint8_t low = adpcm_encode(&encoder, pcm[0][i]);

                    packed[i / 2] =
                        (uint8_t)(low | adpcm_encode(&encoder, pcm[0][i + 1])
                                            << 4);
                }
                data[0] = packed;
            }
            if (afx_stream_write(stream, data, CHUNK) != CHUNK) {
                report_value("FAIL write at frame ", (int32_t)frame);
                failures++;
            }
            frame += CHUNK;
        }
        (void)afx_stream_poll(stream);
        afx_shinobi_poll();
        if (end == 0) {
            result = afx_stream_start(stream);
            if (result != 0) {
                report_value("FAIL start=", result);
                failures++;
                break;
            }
            end = afx_host_timer_ms_gettime64() + milliseconds;
        }
        now = afx_host_timer_ms_gettime64();
        if (now >= end) {
            break;
        }
        if (format == AFX_STREAM_PCM16 && now >= upload) {
            afx_bank_t bank = {0};

            result = afx_bank_load_memory(&bank, bank_file, sizeof(bank_file));
            if (result == 0) {
                result = afx_bank_release(&bank);
            }
            if (result != 0) {
                report_value("FAIL upload=", result);
                failures++;
            } else {
                aicaflow_selftest_result.uploads++;
            }
            upload = now + UPLOAD_MS;
        }
    }
    aicaflow_selftest_result.played[part] = (uint32_t)afx_stream_played(stream);
    aicaflow_selftest_result.expected[part] = rate * milliseconds / 1000U;
    aicaflow_selftest_result.underruns[part] = afx_stream_underruns(stream);
    report_value("played=", (int32_t)aicaflow_selftest_result.played[part]);
    report_value("expected=", (int32_t)aicaflow_selftest_result.expected[part]);
    report_value("underruns=",
                 (int32_t)aicaflow_selftest_result.underruns[part]);
    /* the played count is good to a few milliseconds: allow 100 */
    if (aicaflow_selftest_result.played[part] + rate / 10U <
            aicaflow_selftest_result.expected[part] ||
        aicaflow_selftest_result.played[part] >
            aicaflow_selftest_result.expected[part] + rate / 10U) {
        report("FAIL played");
        failures++;
    }
    if (aicaflow_selftest_result.underruns[part] != 0) {
        report("FAIL underruns");
        failures++;
    }
    result = afx_stream_close(stream);
    if (result != 0) {
        report_value("FAIL close=", result);
        failures++;
    }
    return failures;
}

void aicaflow_selftest(void)
{
    uint32_t level4 = LEVEL4_EXTERNAL;
    uint64_t start;
    int failures = 0;
    int result;

    report("start");
    send_held();
    start = afx_host_timer_ms_gettime64();
    result = afx_shinobi_init();
    if (result == 0) {
        result = afx_init(firmware, sizeof(firmware));
        if (result != 0) {
            afx_shinobi_exit();
        }
    }
    aicaflow_selftest_result.init = result;
    aicaflow_selftest_result.init_ms =
        (uint32_t)(afx_host_timer_ms_gettime64() - start);
    report_value("init=", result);
    report_value("init_ms=", (int32_t)aicaflow_selftest_result.init_ms);
    if (result == 0) {
        report("pcm16 stereo 44100");
        failures += play(0, AFX_STREAM_PCM16, 2, 44100, PCM_MS);
        report_value("uploads=", (int32_t)aicaflow_selftest_result.uploads);
        report("adpcm mono 22050");
        failures += play(1, AFX_STREAM_ADPCM, 1, 22050, ADPCM_MS);
        afx_shutdown();
        afx_shinobi_exit();
    } else {
        failures++;
    }
    /* the sound interrupt's bit as the SDK had it */
    LEVEL4_EXTERNAL = level4;
    aicaflow_selftest_result.failures = failures;
    report_value(failures != 0 ? "FAIL failures=" : "PASS failures=", failures);
    send_held();
}
