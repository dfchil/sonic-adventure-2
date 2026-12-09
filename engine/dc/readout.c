/* the port's readout, its on-screen timing display, and the note that names
 * a toggle as the chord sets it. both draw over each frame's picture. make
 * dc links this into 1ST_READ.BIN after the image's sources */
#include <ninja.h>
#include <sg_xpt.h>
#include <shinobi.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "engine/dc/port.h"
#ifdef AICAFLOW_SOUND
/* afx_mw_counts, what AICAflow's sound counted in dc.mk's AICAFLOW builds */
#include "engine/dc/aicaflow/aicaflow_sound.h"
/* the counts of ADX's server passes, in the main loop's waits and in the
 * blank's interrupt */
#include <cri_adxt.h>
#endif
#include "system/frame.h"
#include "system/game_state.h"

/* the readout prints in cells of CELL pixels, COLUMNS across. the title-safe
 * area is the middle 80 percent, 4 columns in from each side. a line ends at
 * RIGHT_END, a cell inside it, and TOP_ROW lies a cell inside it too */
#define CELL 16
#define COLUMNS 40
#define RIGHT_END 35
#define LINE_CHARS (RIGHT_END - COLUMNS / 10)
#define TOP_ROW 4
#define TIMES_LINES 4
/* the tasks page lists the rate, then the TASK_DRAWS costliest draws and the
 * TASK_STEPS costliest steps, each a kind's word, its name in TASK_NAME_CHARS
 * and its milliseconds */
#define TASK_DRAWS 4
#define TASK_STEPS 3
#define TASK_NAME_CHARS 18
#define TASKS_LINES (1 + TASK_DRAWS + TASK_STEPS)
/* the sound page: the rate, ADX's server, the G2 reads, and the transfers and
 * the wait of the last load */
#define SOUND_LINES 5
/* each of the tasks page's two tables holds TASK_ROWS rows. a task finds its
 * row within TASK_PROBES rows on from its key's slot, or sums into OTHER */
#define TASK_ROWS 64
#define TASK_PROBES 8
/* the blanks the note fades in and out over, and the seconds it shows for
 * in all */
#define NOTE_FADE 15
#define NOTE_SECONDS 2
/* the alpha of the dark band under the text, out of 255 */
#define BAND_ALPHA 0xa0
/* the pixels the band reaches past its text, across and down */
#define BAND_PAD_X 8
#define BAND_PAD_Y 4
/* the blanks the readout sums before it writes its lines, half a second */
#define SAMPLE_BLANKS ((Uint32)port_blank_rate() / 2)
/* a frame this many blanks late, a second, held a load or a movie. a movie
 * plays in a loop of its own inside one frame, and shows no picture of the
 * game's */
#define STALL_BLANKS port_blank_rate()
/* game_state's times count 60 to a millisecond under every display: a
 * thousand to a blank at 60 Hz, and 1,200 at 50. a tenth of a millisecond is
 * TIME_TENTH of them, and a second TIME_SECOND */
#define TIME_TENTH 6
#define TIME_SECOND 60000

/* the note's text, its blanks left, and the blanks it has faded in */
static struct {
    char text[16];
    int left;
    int level;
} note;
static enum readout_page readout;
/* the blanks since boot, which port_blank counts */
static volatile Uint32 blanks;
/* the half second the readout sums: its first blank, and its frames, the
 * pictures they showed, the frames the game held at HELD_BLANKS, those that
 * showed two pictures, their steps, those that ran late, the sums of
 * game_state's three times, and the worst color of a frame's time against
 * its own blanks: 0 for green, 1 for amber and 2 for red */
static struct {
    int started;
    Uint32 blank;
    int frames;
    int pictures;
    int held;
    int split;
    int steps;
    int late;
    Float busy, draw, render;
    int worst;
} sample;
static char fps_line[sizeof("999 FPS")] = "-- FPS";
static Uint32 fps_color = 0xffffff;
static char times_lines[TIMES_LINES][LINE_CHARS + 1];
static char tasks_lines[TASKS_LINES][LINE_CHARS + 1];
static int tasks_count = 1;
/* a row of the tasks page: the counts its tasks' calls ran over the half
 * second. its key is the tasks' name, or for a task with a null name its
 * call, and 0 in a row no task holds yet. its name is what the page prints
 * for it, as its first call gave it */
struct task_row {
    uintptr_t key;
    Uint32 counts;
    char name[TASK_NAME_CHARS + 1];
};
/* the rows of the draws or the steps, and the counts of those that found no
 * row */
struct task_table {
    struct task_row rows[TASK_ROWS];
    Uint32 other;
};
static struct task_table task_draws;
static struct task_table task_steps;
int readout_timing;
/* the sound page's totals since boot: the counts of ADX's server passes, the
 * G2 reads, and the transfers' counts and bytes and the waits' microseconds.
 * the hooks only add to them, and the page takes their growth. the longest
 * pass is the one total the page clears, at each half second's start, so a
 * pass that ends as it clears can go unseen */
static volatile struct {
    Uint32 server;
    Uint32 server_most;
    Uint32 g2_reads;
    Uint32 transfer_counts;
    Uint32 transfer_bytes;
    Uint32 wait_micro;
} sound;
/* the totals as the half second started, and as the page last showed a load:
 * its transfers and its wait are what grew after that */
static struct {
    Uint32 server;
    Uint32 g2_reads;
#ifdef AICAFLOW_SOUND
    Uint32 idle_passes;
    Uint32 blank_passes;
#endif
    Uint32 transfer_counts;
    Uint32 transfer_bytes;
    Uint32 wait_micro;
} sound_seen;
static char sound_lines[SOUND_LINES][LINE_CHARS + 1];

void port_blank(void)
{
    blanks++;
}

void readout_sound_server(Uint32 counts)
{
    sound.server += counts;
    if (counts > sound.server_most) {
        sound.server_most = counts;
    }
}

void readout_sound_transfer(Uint32 counts, Sint32 bytes)
{
    sound.transfer_counts += counts;
    sound.transfer_bytes += (Uint32)bytes;
}

void readout_sound_wait(Uint32 micro)
{
    sound.wait_micro += micro;
}

void readout_g2_read(void)
{
    sound.g2_reads++;
}

/* value, or most where value passes it. sprintf checks no length, so a
 * figure that could outgrow its place in a line passes through this */
static Uint32 at_most(Uint32 value, Uint32 most)
{
    return value < most ? value : most;
}

/* a sum of game_state's times as its mean over the half second's frames, in
 * tenths of a millisecond up to 99.9 */
static Uint32 mean_tenths(Float sum)
{
    return at_most((Uint32)(sum / sample.frames) / TIME_TENTH, 999);
}

/* counts of syTmrGetCount, each 1.28 microseconds, in hundredths of a
 * millisecond: 125 counts are 16 of them */
static Uint32 counts_hundredths(Uint32 counts)
{
    return counts * 16 / 125;
}

/* ON where the game applies a mode, HELD where only its toggle asks it, and
 * else OFF */
static const char *mode_name(int asked, int applied)
{
    return applied ? "ON" : asked ? "HELD" : "OFF";
}

/* write a row's name for the task named name, whose row's key is key: the
 * name's first TASK_NAME_CHARS characters, each outside printable ASCII as
 * ?, or where the name is null, the key, its call's address, in 8 hex
 * digits. a task's first call in the half second writes it, in the task
 * walk, so it writes the digits without sprintf */
static void row_name_write(char *row_name, const char *name, uintptr_t key)
{
    static const char digits[] = "0123456789ABCDEF";
    int i;

    if (name == NULL) {
        for (i = 0; i < 8; i++) {
            row_name[i] = digits[(key >> (28 - (4 * i))) & 15];
        }
        row_name[i] = 0;
        return;
    }
    for (i = 0; i < TASK_NAME_CHARS && name[i] != 0; i++) {
        row_name[i] = name[i] >= ' ' && name[i] <= '~' ? name[i] : '?';
    }
    row_name[i] = 0;
}

void readout_task_time(void (*call)(struct task *task), const char *name,
                       Uint32 began, int draw)
{
    Uint32 counts = syTmrGetCount() - began;
    struct task_table *table = draw ? &task_draws : &task_steps;
    uintptr_t key = name != NULL ? (uintptr_t)name : (uintptr_t)call;
    struct task_row *row;
    int i;

    for (i = 0; i < TASK_PROBES; i++) {
        row = &table->rows[((key >> 2) + i) % TASK_ROWS];
        if (row->key == key) {
            row->counts += counts;
            return;
        }
        if (row->key == 0) {
            row->key = key;
            row->counts = counts;
            row_name_write(row->name, name, key);
            return;
        }
    }
    table->other += counts;
}

/* write line, a tasks page's line of kind, a word, for the row of table that
 * holds the most counts, OTHER among them, and take that row's counts out of
 * the ranking. the line gives the row's name and its mean over the half
 * second's frames, in milliseconds. it returns FALSE, and writes nothing,
 * where no row holds a count */
static int task_line_write(char *line, struct task_table *table,
                           const char *kind)
{
    struct task_row *most = NULL;
    Uint32 counts = table->other;
    const char *name = "OTHER";
    Uint32 mean;
    int i;

    for (i = 0; i < TASK_ROWS; i++) {
        if (table->rows[i].counts > counts) {
            most = &table->rows[i];
            counts = most->counts;
        }
    }
    if (counts == 0) {
        return FALSE;
    }
    if (most == NULL) {
        table->other = 0;
    } else {
        name = most->name;
        most->counts = 0;
    }
    mean = at_most(counts_hundredths(counts / sample.frames), 9999);
    sprintf(line, "%s %-*s %2u.%02u", kind, TASK_NAME_CHARS, name,
            (unsigned)(mean / 100), (unsigned)(mean % 100));
    return TRUE;
}

/* write the tasks page's lines: the rate, then the costliest draws and
 * steps */
static void tasks_write(void)
{
    int i;

    strcpy(tasks_lines[0], fps_line);
    tasks_count = 1;
    for (i = 0; i < TASK_DRAWS &&
                task_line_write(tasks_lines[tasks_count], &task_draws, "DRAW");
         i++) {
        tasks_count++;
    }
    for (i = 0; i < TASK_STEPS &&
                task_line_write(tasks_lines[tasks_count], &task_steps, "STEP");
         i++) {
        tasks_count++;
    }
}

/* write the sound page's lines: the rate, the mean milliseconds of ADX's
 * server a frame with its longest pass, and the G2 reads a frame. then the
 * last load's transfers to sound memory, in kilobytes and the milliseconds
 * they held interrupts masked, and the milliseconds ports_set_up waited.
 * the load lines hold until transfers or a wait come again */
static void sound_write(void)
{
    Uint32 server = sound.server - sound_seen.server;
    Uint32 reads = sound.g2_reads - sound_seen.g2_reads;
    Uint32 mean = at_most(counts_hundredths(server / sample.frames), 9999);
    Uint32 most = at_most(counts_hundredths(sound.server_most), 9999);
    Uint32 counts = sound.transfer_counts - sound_seen.transfer_counts;
    Uint32 bytes = sound.transfer_bytes - sound_seen.transfer_bytes;
    Uint32 wait = sound.wait_micro - sound_seen.wait_micro;
    Uint32 masked;

    strcpy(sound_lines[0], fps_line);
    sprintf(sound_lines[1], "ADX %2u.%02u MS  MOST %2u.%02u",
            (unsigned)(mean / 100), (unsigned)(mean % 100),
            (unsigned)(most / 100), (unsigned)(most % 100));
#ifdef AICAFLOW_SOUND
    {
        /* with AICAflow's sound, the percent of the server's passes that
         * ran in a wait of the main loop's, not in the blank's interrupt */
        Uint32 idle = adxt_idle_passes - sound_seen.idle_passes;
        Uint32 passes = idle + adxt_blank_passes - sound_seen.blank_passes;

        sprintf(sound_lines[1] + strlen(sound_lines[1]), " I%3u",
                (unsigned)(passes == 0 ? 0 : idle * 100 / passes));
    }
#endif
#ifdef AICAFLOW_SOUND
    /* with AICAflow's sound, the streams' underruns, skips and refused calls
     * since boot follow */
    sprintf(sound_lines[2], "G2 %u UND %u SKP %u REF %u",
            (unsigned)at_most(reads / sample.frames, 99),
            (unsigned)at_most(afx_mw_counts.underruns, 999),
            (unsigned)at_most(afx_mw_counts.skips, 999),
            (unsigned)at_most(afx_mw_counts.refused, 999));
#else
    sprintf(sound_lines[2], "G2 READS %u",
            (unsigned)at_most(reads / sample.frames, 9999));
#endif
    if (counts == 0 && wait == 0) {
        return;
    }
    masked = at_most(counts_hundredths(counts) / 100, 99999);
    sprintf(sound_lines[3], "LOAD %uK %u MS",
            (unsigned)at_most(bytes / 1024, 99999), (unsigned)masked);
#ifdef AICAFLOW_SOUND
    /* with AICAflow's sound, the port's wait is none: AICAflow's start-up,
     * and the banks uploaded and failed since boot, take its line */
    sprintf(sound_lines[4], "AFX %u MS BANKS %u FAIL %u",
            (unsigned)at_most(afx_mw_counts.init_ms, 9999),
            (unsigned)at_most(afx_mw_counts.uploads, 999),
            (unsigned)at_most(afx_mw_counts.upload_failures, 999));
#else
    sprintf(sound_lines[4], "PORT WAIT %u MS",
            (unsigned)at_most(wait / 1000, 99999));
#endif
    sound_seen.transfer_counts = sound.transfer_counts;
    sound_seen.transfer_bytes = sound.transfer_bytes;
    sound_seen.wait_micro = sound.wait_micro;
}

/* write the readout's lines for the half second ending at now. the rate is
 * its pictures over its blanks, as pictures a second on this display. 60 fps
 * shows ON where each frame the game held showed two pictures. the times
 * page adds the mean of the frame's time up to its wait, colored by the
 * frame that ran furthest into its own blanks: green, amber past 90 percent
 * of them, red past all of them. then come the modes, the mean steps a frame
 * with the frames that ran late, and the means of the two times stage_run
 * picks its steps from. the tasks page ranks the tasks' draws and steps
 * under the rate */
static void readout_write(Uint32 now)
{
    static const Uint32 colors[3] = {0x60e080, 0xffc040, 0xff5050};
    Uint32 span = now - sample.blank;
    Uint32 fps = (sample.pictures * port_blank_rate() + span / 2) / span;
    Uint32 busy;
    Uint32 draw;
    Uint32 render;
    Uint32 steps;

    sprintf(fps_line, "%2u FPS", (unsigned)at_most(fps, 999));
    if (readout == READOUT_TASKS) {
        tasks_write();
        return;
    }
    if (readout == READOUT_SOUND) {
        sound_write();
        return;
    }
    if (readout != READOUT_TIMES) {
        return;
    }
    busy = mean_tenths(sample.busy);
    draw = mean_tenths(sample.draw);
    render = mean_tenths(sample.render);
    steps = at_most(sample.steps * 10 / sample.frames, 99);
    fps_color = colors[sample.worst];
    sprintf(times_lines[0], "%s %2u.%u MS", fps_line, (unsigned)(busy / 10),
            (unsigned)(busy % 10));
    sprintf(
        times_lines[1], "16:9 %s  60 FPS %s",
        mode_name(port_toggles[TOGGLE_WIDE], port_wide),
        mode_name(port_toggles[TOGGLE_FAST],
                  port_toggles[TOGGLE_FAST] && sample.split == sample.held));
    sprintf(times_lines[2], "STEPS %u.%u  LATE %u", (unsigned)(steps / 10),
            (unsigned)(steps % 10), (unsigned)at_most(sample.late, 99));
    sprintf(times_lines[3], "DRAW %2u.%u  RENDER %2u.%u", (unsigned)(draw / 10),
            (unsigned)(draw % 10), (unsigned)(render / 10),
            (unsigned)(render % 10));
}

/* start the half second at blank, with nothing summed */
static void sample_start(Uint32 blank)
{
    memset(&sample, 0, sizeof(sample));
    memset(&task_draws, 0, sizeof(task_draws));
    memset(&task_steps, 0, sizeof(task_steps));
    sample.started = TRUE;
    sample.blank = blank;
    sound_seen.server = sound.server;
    sound_seen.g2_reads = sound.g2_reads;
#ifdef AICAFLOW_SOUND
    sound_seen.idle_passes = adxt_idle_passes;
    sound_seen.blank_passes = adxt_blank_passes;
#endif
    sound.server_most = 0;
}

void readout_frame(int late, int pictures)
{
    Uint32 now = blanks;
    int spent = frame_interval + late;
    Float budget;
    int color;
    int most;

    note.left = note.left > spent ? note.left - spent : 0;
    most = note.left > NOTE_FADE ? NOTE_FADE : note.left;
    note.level += spent;
    if (note.level > most) {
        note.level = most;
    }
    if (readout == READOUT_OFF) {
        return;
    }
    /* the half second starts again after a load or a movie, so that the
     * rate is of the frames the game paces */
    if (late >= STALL_BLANKS) {
        sample.started = FALSE;
        return;
    }
    /* a frame that showed no picture adds its blanks to the half second and
     * nothing more */
    if (pictures == 0) {
        return;
    }
    /* after a page change, a load or a movie, the half second starts at the
     * frame's end, and what the frame timed stays out of it */
    if (!sample.started) {
        sample_start(now);
        return;
    }
    sample.frames++;
    sample.pictures += pictures;
    sample.held += frame_interval == HELD_BLANKS;
    sample.split += pictures > 1;
    sample.steps += frame_step_count;
    sample.late += late != 0;
    sample.busy += game_state.frame_time;
    sample.draw += game_state.draw_time;
    sample.render += game_state.render_time;
    budget = (Float)(frame_interval * TIME_SECOND / port_blank_rate());
    color = (game_state.frame_time * 10.0F > budget * 9.0F) +
            (game_state.frame_time > budget);
    if (color > sample.worst) {
        sample.worst = color;
    }
    if (now - sample.blank >= SAMPLE_BLANKS) {
        readout_write(now);
        sample_start(now);
    }
}

/* a dark band of the alpha given, out of 255, from cell (col, row) across
 * width cells and down lines. it keeps x under 16:9, as the prints do */
static void band_draw(int col, int row, int width, int lines, int alpha)
{
    NJS_POINT2 points[4];
    NJS_COLOR colors[4];
    NJS_POINT2COL band;
    int i;

    points[0].x = points[3].x = (Float)(col * CELL - BAND_PAD_X);
    points[1].x = points[2].x = (Float)((col + width) * CELL + BAND_PAD_X);
    points[0].y = points[1].y = (Float)(row * CELL - BAND_PAD_Y);
    points[2].y = points[3].y = (Float)((row + lines) * CELL + BAND_PAD_Y);
    for (i = 0; i < 4; i++) {
        colors[i].color = (Uint32)alpha << 24;
    }
    band.p = points;
    band.col = colors;
    band.tex = NULL;
    band.num = 4;
    port_wide_cover = TRUE;
    njDrawPolygon2D(&band, 4, -1.0F, NJD_FILL | NJD_TRANSPARENT);
    port_wide_cover = FALSE;
}

/* text at col and row in the rgb color given. alpha, out of 255, fades it */
static void text_draw(int col, int row, const char *text, Uint32 color,
                      int alpha)
{
    readout_print(NJM_LOCATION(col, row), text, CELL,
                  (Uint32)alpha << 24 | color);
}

/* draw a page of count lines at the top right on one dark band. the first
 * line, the rate, takes fps_color */
static void page_draw(char (*lines)[LINE_CHARS + 1], int count)
{
    int width = 0;
    int length;
    int i;

    for (i = 0; i < count; i++) {
        length = (int)strlen(lines[i]);
        width = length > width ? length : width;
    }
    band_draw(RIGHT_END - width, TOP_ROW, width, count, BAND_ALPHA);
    for (i = 0; i < count; i++) {
        text_draw(RIGHT_END - (int)strlen(lines[i]), TOP_ROW + i, lines[i],
                  i == 0 ? fps_color : 0xffffff, 255);
    }
}

void readout_draw(void)
{
    int length;
    int lines = 0;
    int alpha;

    if (readout == READOUT_FPS) {
        length = (int)strlen(fps_line);
        lines = 1;
        band_draw(RIGHT_END - length, TOP_ROW, length, 1, BAND_ALPHA);
        text_draw(RIGHT_END - length, TOP_ROW, fps_line, 0xffffff, 255);
    } else if (readout == READOUT_TIMES) {
        lines = TIMES_LINES;
        page_draw(times_lines, lines);
    } else if (readout == READOUT_TASKS) {
        lines = tasks_count;
        page_draw(tasks_lines, lines);
    } else if (readout == READOUT_SOUND) {
        /* the rate alone until the first half second ends, and the load's
         * two lines once the page has seen a load */
        lines = sound_lines[SOUND_LINES - 1][0] != 0 ? SOUND_LINES
                : sound_lines[1][0] != 0             ? SOUND_LINES - 2
                                                     : 1;
        page_draw(sound_lines, lines);
    }
    if (note.level > 0) {
        length = (int)strlen(note.text);
        alpha = note.level * 255 / NOTE_FADE;
        band_draw((COLUMNS - length) / 2, TOP_ROW + lines + 1, length, 1,
                  alpha * BAND_ALPHA / 255);
        text_draw((COLUMNS - length) / 2, TOP_ROW + lines + 1, note.text,
                  0xffffff, alpha);
    }
}

int readout_step(void)
{
    int i;

    readout = readout == READOUT_SOUND ? READOUT_OFF : readout + 1;
    readout_timing = readout == READOUT_TASKS;
    sample.started = FALSE;
    strcpy(fps_line, "-- FPS");
    fps_color = 0xffffff;
    strcpy(times_lines[0], fps_line);
    for (i = 1; i < TIMES_LINES; i++) {
        times_lines[i][0] = 0;
    }
    strcpy(tasks_lines[0], fps_line);
    tasks_count = 1;
    strcpy(sound_lines[0], fps_line);
    for (i = 1; i < SOUND_LINES; i++) {
        sound_lines[i][0] = 0;
    }
    /* the load lines count from the page's step on, not from boot */
    sound_seen.transfer_counts = sound.transfer_counts;
    sound_seen.transfer_bytes = sound.transfer_bytes;
    sound_seen.wait_micro = sound.wait_micro;
    memset(&task_draws, 0, sizeof(task_draws));
    memset(&task_steps, 0, sizeof(task_steps));
    return readout != READOUT_OFF;
}

void readout_note(int toggle)
{
    static const char *const names[TOGGLES] = {"READOUT", "16:9", "60 FPS"};
    static const char *const pages[READOUTS] = {"OFF", "FPS", "TIMES", "TASKS",
                                                "SOUND"};

    sprintf(note.text, "%s %s", names[toggle],
            toggle == TOGGLE_READOUT ? pages[readout]
            : port_toggles[toggle]   ? "ON"
                                     : "OFF");
    note.left = NOTE_SECONDS * port_blank_rate();
}
