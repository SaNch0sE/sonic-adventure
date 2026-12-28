/* the settings panel's Debug tab (debug.h) */
#include <ninja.h>
#include <shinobi.h>
#include <stdio.h>

#include "debug.h"
#include "native.h"
#include "player/player.h"
#include "stage/stage.h"
#include "system/pad.h"
#include "system/task.h"

/* a moment of the log, each STEP vsyncs. KEPT of them are 5 seconds */
#define STEP 2
#define KEPT 150
#define SAY_VSYNCS 60

struct spot {
    int act; /* the stage and act, or -1 with no spot */
    float x, y, z;
    int turned;
};

struct moment {
    unsigned long at;
    float x, y, z, ahead, up, aside, level, stroke;
    unsigned mode, flags, turned, held, stick;
};

int sa1_debug_on;

static const char *spot_file;
static struct spot spot = {.act = -1};
static struct moment moments[KEPT];
static unsigned long moment_count;
static int logging = 1, fell;

/* the start of a task_work as the SH-4 lays it out, whose pointers are 32
 * bits, where this source's own on a PC are not (trace.c) */
struct place {
    uint8_t mode, rest[3];
    uint16_t flags, more;
    char skipped[16];
    int32_t turned;
    int32_t tilt;
    float x, y, z;
};

static struct place *place(void)
{
    return (struct place *)player_work[0];
}

static int playing(void)
{
    return player_work[0] != NULL && player_records[0] != NULL;
}

static int act_now(void)
{
    return stage_get_stage_act() & 0xffff;
}

void sa1_debug_open(const char *file)
{
    FILE *from = fopen(file, "r");

    sa1_debug_on = 1;
    spot_file = file;
    if (from) {
        struct spot read;

        if (fscanf(from, "%x %f %f %f %x", (unsigned *)&read.act, &read.x, &read.y, &read.z,
                   (unsigned *)&read.turned) == 5) {
            spot = read;
        }
        fclose(from);
    }
}

static void say(const char *what)
{
    struct place *work = place();

    fprintf(stderr, "debug: %s, vsync %lu, act %04x at %.3f %.3f %.3f turned %x\n", what, native_vsyncs,
            (unsigned)act_now(), (double)work->x, (double)work->y, (double)work->z,
            (unsigned)work->turned & 0xffff);
}

static void save_spot(void)
{
    struct place *work = place();
    FILE *to = fopen(spot_file, "w");

    spot = (struct spot){act_now(), work->x, work->y, work->z, work->turned & 0xffff};
    if (to) {
        fprintf(to, "%x %.4f %.4f %.4f %x\n", (unsigned)spot.act, (double)spot.x, (double)spot.y, (double)spot.z,
                (unsigned)spot.turned);
        fclose(to);
    }
    say(to ? "spot saved" : "spot kept for this run alone");
}

static void go_back(void)
{
    struct place *work = place();

    work->x = spot.x;
    work->y = spot.y;
    work->z = spot.z;
    work->turned = spot.turned;
    player_clear_speed(player_motion[0], player_records[0]);
    say("back at the spot");
}

int sa1_debug_do(int row)
{
    uint32_t game;
    int close = 0;

    if (row == DEBUG_LOG) {
        sa1_debug_change(row);
        return 0;
    }
    if (!playing()) {
        return 0;
    }
    game = native_fpu_host();
    if (row == DEBUG_SAVE) {
        save_spot();
    } else if (row == DEBUG_BACK && spot.act == act_now()) {
        go_back();
        close = 1;
    }
    native_fpu_game(game);
    return close;
}

void sa1_debug_change(int row)
{
    if (row == DEBUG_LOG) {
        logging = !logging;
    }
}

void sa1_debug_row(int row, const char **label, const char **value)
{
    static const char *const labels[DEBUG_ROWS] = {SA_UI("Save this spot", "Mémoriser"), SA_UI("Go to the spot", "Retour"), SA_UI("Sonic is at", "Position"), SA_UI("Log position", "Journal")};
    static char texts[DEBUG_ROWS][40];
    uint32_t game = native_fpu_host();

    *label = labels[row];
    *value = texts[row];
    switch (row) {
    case DEBUG_SAVE:
    case DEBUG_BACK:
        if (spot.act < 0) {
            snprintf(texts[row], sizeof texts[row], SA_UI("none yet", "aucun"));
        } else if (row == DEBUG_BACK && playing() && spot.act != act_now()) {
            snprintf(texts[row], sizeof texts[row], SA_UI("in stage %d act %d", "zone %d acte %d"), spot.act >> 8, spot.act & 0xff);
        } else {
            snprintf(texts[row], sizeof texts[row], "%.0f %.0f %.0f", (double)spot.x, (double)spot.y, (double)spot.z);
        }
        break;
    case DEBUG_PLACE:
        if (playing()) {
            snprintf(texts[row], sizeof texts[row], "%.0f %.0f %.0f", (double)place()->x,
                     (double)place()->y, (double)place()->z);
        } else {
            snprintf(texts[row], sizeof texts[row], SA_UI("not in a level", "hors niveau"));
        }
        break;
    default:
        snprintf(texts[row], sizeof texts[row], "%s", logging ? SA_UI("On", "Oui") : SA_UI("Off", "Non"));
    }
    native_fpu_game(game);
}

void sa1_debug_fell(int player)
{
    if (player == 0) {
        fell = 1;
    }
}

static void keep_moment(void)
{
    struct place *work = place();
    struct player *record = player_records[0];

    moments[moment_count++ % KEPT] = (struct moment){
        .at = native_vsyncs,
        .x = work->x, .y = work->y, .z = work->z,
        .ahead = record->speed.x, .up = record->speed.y, .aside = record->speed.z,
        .level = record->level,
        .stroke = pad_sticks_read[0].stroke,
        .mode = work->mode,
        .flags = work->flags,
        .turned = (unsigned)work->turned & 0xffff,
        .held = (unsigned)pad_held[0],
        .stick = (unsigned)pad_sticks_read[0].ang & 0xffff,
    };
}

static void say_fall(void)
{
    say("fell out of the stage");
    for (unsigned long n = moment_count > KEPT ? moment_count - KEPT : 0; n < moment_count; n++) {
        const struct moment *m = &moments[n % KEPT];

        fprintf(stderr,
                "debug: fall %lu at %.2f %.2f %.2f speed %.2f %.2f %.2f level %.2f turned %x mode %u flags %04x pad %x "
                "stick %x %.2f\n",
                m->at, (double)m->x, (double)m->y, (double)m->z, (double)m->ahead, (double)m->up, (double)m->aside,
                (double)m->level, m->turned, m->mode, m->flags, m->held, m->stick, (double)m->stroke);
    }
}

void sa1_debug_vsync(void)
{
    uint32_t game;

    if (!sa1_debug_on) {
        return;
    }
    if (!playing()) {
        fell = 0;
        moment_count = 0;
        return;
    }
    game = native_fpu_host();
    if (fell || native_vsyncs % STEP == 0) {
        keep_moment();
    }
    if (logging && fell) {
        say_fall();
    } else if (logging && native_vsyncs % SAY_VSYNCS == 0) {
        say("here");
    }
    fell = 0;
    native_fpu_game(game);
}
