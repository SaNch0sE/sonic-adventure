/* the native slice on the PlayStation Vita, as engine/native/runner.c runs it on a PC. DIRECTORY/run.txt gives a test
 * run, a line to each setting, and the run deletes it once read. with none the game is played: from its start, drawn,
 * heard and paced, from the Vita's own pad, with the memory card in DIRECTORY/card.bin. DIRECTORY/log.txt takes what
 * the run says:
 *
 *   disc=FILE      the disc's data track, raw, whose first sector is the disc's 45000
 *   vsyncs=N       how many vsyncs to run, 0 for no end
 *   stage=N act=N character=N   where the run begins after the opening
 *   keys=FILE      a script of pads, as play's --keys
 *   cpu=N          the processor's clock in MHz, 444 unless given
 *   card=FILE      the memory card's image, made where none lies
 *   trace=N        play's place and seed each N vsyncs
 *   say=N          the run's state each N vsyncs. it takes tens of ms, so a run that is timed goes without
 *   draw=1         make each picture's records, which a renderer would take, and drop them
 *   draw=2         draw them
 *   hold=N         keep the last picture on the screen for N seconds
 *   sound=1        mix the sound and play it
 *   echo=0         without what the sound chip's DSP adds
 *   wav=FILE       keep the sound played in FILE
 *   pace=1         each vsync waits for its time, as the console's: 59.94 a second
 *   math=1         first count the results that differ from play math's library
 *   wide=1         16:9, over what settings gives
 *   settings=PATH  the settings.ini 16:9 starts from; a played game has DIRECTORY/settings.ini
 *   language=N     the player's language in place of the Vita's, by its number: 0 Japanese, 1 English, 2 French,
 *                  3 Spanish, 4 German (each file of translations/ gives its own, "vita")
 *   pad=1          the Vita's own pad, as a played game reads it, where no keys are given
 *   movie=N        story movie list N, 1 to 8, once in the opening's place
 *   dolphin=V      from vsync V, the dolphin trigger's sound every 2 vsyncs, as Sonic standing in it asks
 *   soundlog=1     each sound command, with its vsync, in DIRECTORY/sound_log.txt, written every 300 vsyncs
 *   filter=KEY     the screen filter, by its settings.ini name (off, trinitron, slot-mask, shadow-mask, sharp), at its
 *                  defaults
 *   scanlines=N mask=N curve=N brightness=N   that filter's tuning, 0 to 100, over its defaults
 *   lines=N        that filter's line count, 240 or 480
 *   vmu=20         the VMU alone for 20 seconds, on card='s card, without the game
 *   gputime=1      after each picture's swap wait for the GPU and log the wait, a line each 120 pictures. it holds the
 *                  draw thread, so it perturbs the pace: for GPU timing alone
 *
 * nothing waits for a vsync and nothing is drawn, so the time between two frames' ends is the game's own work on its
 * core, less the disc's reads, which are told apart */
#include <psp2/appmgr.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>
#include <psp2/power.h>
#include <psp2/vshbridge.h>
#include <kubridge.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>

#include "audio.h"
#include "disc.h"
#include "filter.h"
#include "gamedata.h"
#include "loading.h"
#include "gxm.h"
#include "image.h"
#include "keyboard.h"
#include "language.h"
#include "notice.h"
#include "saves.h"
#include "stopped.h"
#include "vmu_play.h"
#include "about.h"
#include "pad.h"
#include "pace.h"
#include "sa_engine.h"
#include "../sa1/debug.h"
#include "../sa1/panel.h"
#include "../sa1/settings_ini.h"
#include "../sa1/words.h"
#include "native.h"
#include "play_math.h"

/* movie.c: stop the playing movie's threads */
void sa1_movie_stop(void);

#define DIRECTORY "ux0:data/sonicadventure"
#define RAM 0x8c000000U
/* main RAM, then the window engine/tools/vita.py gives the console's hardware */
#define RAM_SIZE 0x01000000U
#define WINDOW_SIZE 0x00420000U

unsigned int _newlib_heap_size_user = 104 * 1024 * 1024;
/* the game runs on one thread of the Vita's, whose stack holds the stacks of the game's own threads (threads.c), then
 * its main's, then the runner's */
#define THREADS_STACKS 0x861000U
#define GAME_STACK 0x100000U
#define RUNNER_STACK 0x40000U
char *vita_stacks;

const char *native_disc = "";
int native_target_stage = -1, native_target_act;
int native_target_character = -1;
struct sa_engine *native_engine;
unsigned long native_vsyncs;
void (*native_pace)(void);
static unsigned long frames_wanted, trace_every, say_every;
static void (*vsync_function)(void);
static int cpu = 444, check_math, draw, hold, audible, echo = 1, pace, wide, live_pad, sound_log;
static unsigned long dolphin_from;
static char disc[256], keys[256], card[256], wav[256], gamedata[256], settings_file[256];
/* wide= in run.txt, which wins over the settings file */
static int wide_given;
/* fast= likewise: 60 fps */
static int fast, fast_given;
/* filter= in run.txt: the filter's index, -1 where none was given */
static int filter_given = -1;
/* the picture goes to the screen through gxm, so a filter can apply */
static int filter_drawn;
/* the settings file's filter, once it was read */
static struct filter_choice file_filter;
static int have_file;
/* scanlines=, mask=, curve=, brightness=, lines=: the given filter's tuning by row, -1 where not given */
static int tune_given[TUNES] = {-1, -1, -1, -1, -1};
/* the settings file the runner loaded, or NULL where a test run gave none */
const char *vita_settings_path;
/* no run.txt: the game is played */
static int playing;
static unsigned long long waited, vsync_due;
static unsigned long vsyncs_late;
static unsigned long long drawn_bytes;

static void drop_picture(const uint8_t *records, size_t bytes)
{
    (void)records;
    drawn_bytes += bytes;
}

/* main RAM at its own address, taken before the C library's heap, which would lie there */
static int ram = -1;
/* kubridge's kernel module is loaded. without it a call into kubridge ends the app, so the first one asks before */
static int kubridge;
void __real__init_vita_heap(void);
void __wrap__init_vita_heap(void);
void __wrap__init_vita_heap(void)
{
    SceKernelAllocMemBlockKernelOpt at = {.size = sizeof at, .attr = 1, .field_C = RAM};

    kubridge = _vshKernelSearchModuleByName("kubridge", (int[2]){0}) >= 0;
    if (kubridge) {
        ram = kuKernelAllocMemBlock("game ram", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, RAM_SIZE + WINDOW_SIZE, &at);
    }
    __real__init_vita_heap();
}

/* ---- the log: each line is on the card before the next, so a run that dies leaves what it said ---- */
static int log_to = -1;

static int log_write(void *cookie, const char *from, int size)
{
    (void)cookie;
    /* the Vita's sleep ends the handle, as image.c's read_raw has it */
    if (sceIoWrite(log_to, from, (SceSize)size) < 0) {
        sceIoClose(log_to);
        log_to = sceIoOpen(DIRECTORY "/log.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
        sceIoWrite(log_to, from, (SceSize)size);
    }
    sceIoSyncByFd(log_to, 0);
    return size;
}

static void log_open(void)
{
    static char line[1024];

    sceIoMkdir(DIRECTORY, 0777);
    log_to = sceIoOpen(DIRECTORY "/log.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    stderr = funopen(NULL, NULL, log_write, NULL, NULL);
    setvbuf(stderr, line, _IOLBF, sizeof line);
}

/* ---- the frames' times ---- */
#define FRAMES 40000
static struct {
    uint32_t work, read, reads, kb;
} times[FRAMES];
static int frame_count;
static unsigned long long frame_began, frame_read, frame_waited;
static unsigned long frame_reads, frame_bytes;

static unsigned long long now(void)
{
    return sceKernelGetSystemTimeWide();
}

void native_hook_frame_end(void)
{
    unsigned long long at = now();

    if (frame_began && frame_count < FRAMES) {
        uint32_t read = (uint32_t)(image_spent - frame_read);

        times[frame_count].work = (uint32_t)(at - frame_began) - read - (uint32_t)(waited - frame_waited);
        times[frame_count].reads = (uint32_t)(image_reads - frame_reads);
        times[frame_count].kb = (uint32_t)((image_bytes - frame_bytes) >> 10);
        times[frame_count++].read = read;
    }
    frame_reads = image_reads;
    frame_bytes = image_bytes;
    frame_read = image_spent;
    frame_waited = waited;
    frame_began = now();
}

/* a line for each 180 frames, six seconds of the game's, and the frames past 25 ms */
static void tell_times(void)
{
    double all = 0;

    for (int i = 0; i < frame_count; i += 180) {
        double sum = 0;
        uint32_t most = 0;
        int count = 0, late = 0;

        for (; count < 180 && i + count < frame_count; count++) {
            uint32_t work = times[i + count].work;

            sum += work;
            most = work > most ? work : most;
            late += work > 25000;
        }
        all += sum;
        fprintf(stderr, "time: frames %5d-%5d mean %7.3f ms, most %8.3f ms, %d past 25 ms\n", i, i + count - 1,
                sum / count / 1000, most / 1000.0, late);
    }
    for (int i = 0, told = 0; i < frame_count && told < 40; i++) {
        if (times[i].work > 33333) {
            fprintf(stderr, "time: frame %d took %.1f ms and %.1f of the disc's, %u reads of %u KB\n", i,
                    times[i].work / 1000.0, times[i].read / 1000.0, (unsigned)times[i].reads, (unsigned)times[i].kb);
            told++;
        }
    }
    if (frame_count) {
        fprintf(stderr, "time: %d frames, mean %.3f ms; %.1f KB of records a frame\n", frame_count,
                all / frame_count / 1000, (double)drawn_bytes / 1024 / frame_count);
    }
}

/* ---- the run's end ---- */
#ifdef NATIVE_RECORDS
/* LLVM's runtime, in a build that counts what runs (NATIVE_PROFILE=record) */
void __llvm_profile_set_filename(const char *name);
int __llvm_profile_write_file(void);
#endif
void native_report(const char *why)
{
    fprintf(stderr, "sa1: %s after %lu vsyncs: ", why, native_vsyncs);
    native_report_state(stderr);
    if (draw > 1) {
        gxm_report();
    }
    fflush(stderr);
}

#define STOPPED DIRECTORY "/stopped.txt"
/* what a player is told where the game stops by itself; a cause that is known has its own words */
static const char *stop_words = TR("The game stopped because of an error.\n\nTo report it, send this file:\n" DIRECTORY
                                "/log.txt\n\nCopy it before you start the game again.");

#define DISC_AGAIN "Copy your whole disc dump again to\n" DIRECTORY "/disk/\nIf it happens again, check the memory card."

/* the app's next start tells a player the words. it comes at once, in place of this process, where the Vita lets it */
static void restart_to_tell(void)
{
    int result = sceAppMgrLoadExec("app0:eboot.bin", NULL, NULL);

    if (result < 0) {
        fprintf(stderr, "stopped: no restart: %#x\n", (unsigned)result);
        return;
    }
    sceKernelDelayThread(5000000);
}

/* the run ends for another to start in its place */
static int again;

static void end_run(const char *why, int status) __attribute__((noreturn));
static void end_run(const char *why, int status)
{
    static int ending;

    if (playing && status != 0) {
        if (ending++) { /* what stopped it stops its end too */
            restart_to_tell();
            sceKernelExitProcess(status);
        }
        stopped_keep(STOPPED, tr(stop_words));
    }
    /* a stop cuts a save short with a whole card left; an end needn't */
    if (status == 0) {
        native_card_wait();
    }
    sa1_movie_stop();
    native_fpu_host();
    if (status == 0 && draw > 1) {
        gxm_wait();
        sceKernelDelayThread((SceUInt)hold * 1000000U);
    }
    audio_close();
    native_report(why);
    tell_times();
    if (pace) {
        fprintf(stderr, "pace: %lu of %lu vsyncs came late\n", vsyncs_late, native_vsyncs);
        sa1_fast_report(stderr);
    }
#ifdef NATIVE_RECORDS
    __llvm_profile_set_filename(DIRECTORY "/sa1.profraw");
    fprintf(stderr, "profile: written, %d\n", __llvm_profile_write_file());
#endif
    fprintf(stderr, "end: %d\n", status);
    fflush(stderr);
    if ((playing && status != 0) || again) {
        restart_to_tell();
    }
    fclose(stderr);
    sceKernelExitProcess(status);
    for (;;) {
    }
}

/* saves.h's sa1_restart: the card is another now */
static void restart(void)
{
    again = 1;
    end_run("another save was chosen", 0);
}

/* native_clock: the C library knows no time zone here */
static void local_time(const time_t *at, struct tm *local)
{
    SceDateTime date;
    SceRtcTick utc, here;

    memset(local, 0, sizeof *local);
    local->tm_mday = 1;
    if (sceRtcConvertTime_tToDateTime(*at, &date) < 0 || sceRtcConvertDateTimeToTick(&date, &utc) < 0 ||
        sceRtcConvertUtcToLocalTime(&utc, &here) < 0 || sceRtcConvertTickToDateTime(&here, &date) < 0) {
        return;
    }
    local->tm_year = date.year - 1900;
    local->tm_mon = date.month - 1;
    local->tm_mday = date.day;
    local->tm_hour = date.hour;
    local->tm_min = date.minute;
    local->tm_sec = date.second;
}

extern int loader_error_flag;
void syBtExit(void) __attribute__((noreturn));
void syBtExit(void)
{
    if (loader_error_flag) {
        stop_words = TR("The game couldn't read its disc.\n\n" DISC_AGAIN);
    }
    end_run(loader_error_flag ? "the game left at a disc error" : "the game left", loader_error_flag ? 2 : 0);
}

void port_stop(const char *what, const char *name, uint32_t number)
{
    static char words[256];

    fprintf(stderr, "sa1: the game stopped: %s %s 0x%x\n", what, name ? name : "", (unsigned)number);
    /* loader.c's stops alone, each at a file the game can't go on without */
    snprintf(words, sizeof words, tr("The game couldn't read a file from its disc:\n%.40s\n\n" DISC_AGAIN), name ? name : what);
    stop_words = words;
    end_run("the game stopped", 2);
}

void syCacheICI_P2_(void)
{
}

/* a vsync, by pace.h's beat */
static void wait_vsync(void)
{
    unsigned long long at = now();

    if (vsync_due && at < vsync_due) {
        sceKernelDelayThread((SceUInt)(vsync_due - at));
        waited += now() - at;
        at = vsync_due;
    } else {
        vsyncs_late += (unsigned long)pace_late(vsync_due, at);
    }
    vsync_due = pace_next(vsync_due, at);
}

/* ---- 60 fps: a frame of play may show two pictures (src/system/present.c), where its two halves and core 1's drawing
 * fit. the frame's end asks for it here, and the clock moves between the vsyncs while it does ---- */
static uint32_t count_past(void)
{
    static uint32_t last;
    static unsigned long at_vsync;
    uint32_t past = pace && sa1_fast_wanted() ? pace_past(vsync_due, now()) : 0;

    /* a beat that starts afresh after a late vsync never turns the count back */
    if (native_vsyncs != at_vsync) {
        uint32_t passed = (uint32_t)((native_vsyncs - at_vsync) * 13034);

        last = last > passed ? last - passed : 0;
        at_vsync = native_vsyncs;
    }
    if (past < last) {
        past = last;
    }
    last = past;
    return past;
}

sa_result __wrap_sa_present_mode(sa_engine *engine, const sa_mode *asked, sa_mode *applied);
sa_result __wrap_sa_present_mode(sa_engine *engine, const sa_mode *asked, sa_mode *applied)
{
    (void)engine;
    *applied = *asked;
    /* unpaced, the clock says nothing of the time */
    if (!pace) {
        applied->rate = 30;
    }
    sa1_render_took((uint32_t)(gxm_took * 25ULL / 32));
    return SA_OK;
}

/* a vsync's count, wait, reports and the run's end, with the game's vsync
 * function between the wait and the reports where game is nonzero */
static void vsync_pass(int game)
{
    native_vsyncs++;
    if (dolphin_from && native_vsyncs >= dolphin_from && native_vsyncs % 2 == 0) {
        audio_dolphin_tick();
    }
    if (sound_log && native_vsyncs % 300 == 0) {
        audio_log_flush();
    }
    if (pace) {
        wait_vsync();
    }
    if (game && vsync_function) {
        vsync_function();
    }
    if (game) {
        sa1_debug_vsync();
    }
    if (trace_every && native_vsyncs % trace_every == 0) {
        uint32_t game = native_fpu_host();

        sa1_trace(stderr);
        native_fpu_game(game);
    }
    if (say_every && native_vsyncs % say_every == 0) {
        uint32_t game = native_fpu_host();

        native_report("so far");
        native_fpu_game(game);
    }
    if (frames_wanted && native_vsyncs >= frames_wanted) {
        end_run("done", 0);
    }
}

/* frame.c's waits call it. while the settings panel holds the game
 * (panel.h), the call goes on counting vsyncs, reading the pad, feeding the
 * music and drawing the panel, and runs none of the game's code */
void native_vsync(void)
{
    uint32_t held;
    int drew = 0;

    vsync_pass(1);
    held = native_pad_held();
    while (sa1_panel_vsync(held)) {
        vsync_pass(0);
        held = native_pad_poll();
        ADXT_ExecServer();
        if (native_panel_draw) {
            uint32_t game = native_fpu_host();

            int ok = native_panel_draw(sa1_panel_view());

            native_fpu_game(game);
            drew = 1;
            if (!ok) {
                sa1_panel_abort();
                break;
            }
        }
    }
    if (drew) {
        uint32_t game = native_fpu_host();

        gxm_hold_end();
        native_fpu_game(game);
    }
}

void njSetVSyncFunction(void (*function)(void))
{
    vsync_function = function;
}

void native_map(void *at, size_t size, const char *what)
{
    fprintf(stderr, "sa1: no map of %u bytes for %s at %p\n", (unsigned)size, what, at);
    end_run("a map asked for", 2);
}

uint32_t native_narrow(void *pointer)
{
    return (uint32_t)(uintptr_t)pointer;
}

void native_survey_open(const void *at)
{
    (void)at;
}

void native_survey_close(void)
{
}

/* ---- a fault, told with where it was ---- */
static uint32_t code_at, code_size;

static void fault(KuKernelExceptionContext *c)
{
    static int again;
    static const char *const kinds[] = {"data abort", "prefetch abort", "undefined instruction"};
    const uint32_t *stack = (const uint32_t *)c->sp;

    if (!again++) {
        native_fpu_host();
        fprintf(stderr, "fault: %s at %08x, status %08x, from pc %08x lr %08x sp %08x; code %08x\n",
                kinds[c->exceptionType % 3], (unsigned)c->FAR, (unsigned)c->FSR, (unsigned)c->pc, (unsigned)c->lr,
                (unsigned)c->sp, (unsigned)code_at);
        fprintf(stderr, "fault: r0-r12 %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x\n",
                (unsigned)c->r0, (unsigned)c->r1, (unsigned)c->r2, (unsigned)c->r3, (unsigned)c->r4, (unsigned)c->r5,
                (unsigned)c->r6, (unsigned)c->r7, (unsigned)c->r8, (unsigned)c->r9, (unsigned)c->r10,
                (unsigned)c->r11, (unsigned)c->r12);
        /* the words on the stack that lie in the code, odd as Thumb's return addresses are */
        fprintf(stderr, "fault: calls");
        for (int i = 0, told = 0; c->exceptionType != 0 || i < 400; i++) {
            if (i >= 400 || told >= 24) {
                break;
            }
            if (stack[i] - code_at < code_size && stack[i] & 1) {
                fprintf(stderr, " %08x", (unsigned)stack[i]);
                told++;
            }
        }
        fprintf(stderr, "\n");
    }
    end_run("a fault", 3);
}

/* ---- the symbols, which tools/vita/pack.sh writes from the link: kind, address, size, name ---- */
#include "names.h"

int native_read_symbols(void)
{
    static int done;
    static char *text;
    SceKernelModuleInfo info = {.size = sizeof info};
    long size;
    FILE *file;

    if (done) {
        return 0;
    }
    if (!(file = fopen("app0:names.txt", "rb"))) {
        return -1;
    }
    fseek(file, 0, SEEK_END);
    size = ftell(file);
    rewind(file);
    text = native_memory(malloc((size_t)size + 1), "the program's names");
    text[fread(text, 1, (size_t)size, file)] = 0;
    fclose(file);
    sceKernelGetModuleInfo(sceKernelGetModuleIdByAddr(native_read_symbols), &info);
    code_at = (uint32_t)(uintptr_t)info.segments[0].vaddr;
    code_size = info.segments[0].memsz;
    for (char *line = text, *next; line && *line; line = next) {
        char *at;
        uint32_t address, bytes;
        int code = *line == 'T';

        if ((next = strchr(line, '\n'))) {
            *next++ = 0;
        }
        address = strtoul(line + 2, &at, 16) + (uint32_t)(uintptr_t)info.segments[code ? 0 : 1].vaddr;
        bytes = strtoul(at + 1, &at, 16);
        names_symbol_add(address, bytes, code, at + 1);
    }
    names_symbols_ready();
    done = 1;
    return 0;
}

uint32_t native_name_id(void *function)
{
    return names_name_id((uint32_t)(uintptr_t)function & ~1U);
}

char *native_symbol(const char *name)
{
    native_read_symbols();
    return (char *)(uintptr_t)names_symbol(name);
}

/* ---- the start ---- */
/* the game can't start: a player is told on the screen, a test run in the log. nothing of the game has run, so there is
 * no more to end than the log */
static void refuse(const char *words) __attribute__((noreturn));
/* the log keeps the words as they come: English, but for disc_tell's, whose files the log lists in English */
static void refuse(const char *words)
{
    fprintf(stderr, "sa1: can't start: %s\n", words);
    if (playing) {
        notice_show(tr(words));
    }
    fprintf(stderr, "end: 2\n");
    fflush(stderr);
    fclose(stderr);
    sceKernelExitProcess(2);
    for (;;) {
    }
}

/* the card is damaged, and so is the copy the game keeps: the player may have made a backup */
static void offer_backup(void)
{
    static const char *const months[] = {TR("Jan"), TR("Feb"), TR("Mar"), TR("Apr"), TR("May"), TR("Jun"),
                                         TR("Jul"), TR("Aug"), TR("Sep"), TR("Oct"), TR("Nov"), TR("Dec")};
    struct native_backup backup;
    char words[512], shown[NATIVE_BACKUP_FILE];
    time_t now = time(NULL);
    struct tm local;

    if (!native_backup_newest(&backup)) {
        return;
    }
    snprintf(words, sizeof words, tr("Your save is damaged, and so is the copy the game keeps.\n\nUse your newest backup?\n"
             "%.60s\n%d %s %d  %02d:%02d\n\nThe damaged save is kept as card.bin.damaged."),
             words_backup(backup.name, shown, sizeof shown),
             backup.when.tm_mday, tr(months[(unsigned)backup.when.tm_mon % 12]), backup.when.tm_year + 1900,
             backup.when.tm_hour, backup.when.tm_min);
    fprintf(stderr, "sa1: the player is asked: %s\n", words);
    if (!notice_ask(words)) {
        fprintf(stderr, "end: the backup was not wanted\n");
        fclose(stderr);
        sceKernelExitProcess(0);
    }
    local_time(&now, &local);
    if (native_backup_use(&backup, &local)) {
        fflush(stderr);
        restart_to_tell();
        sceKernelExitProcess(0);
    }
}

/* the app's own files are cut short, missing or of two builds */
#define BAD_PACKAGE TR("The game's own files are damaged or don't belong together.\n\nInstall the vpk again. If it stays, " \
                    "make a new vpk with the maker, from one version's files.")
#define COMPILER "ur0:data/libshacccg.suprx"
/* whether the Vita gave the program this import: it writes a call into the kernel, whose second word is svc 0, over the
 * import's stub. an older kubridge has no such function, and a call of it ends the app */
static int imported(const void *function)
{
    return ((const uint32_t *)((uintptr_t)function & ~(uintptr_t)3))[1] == 0xef000000U;
}

/* what the player has to bring, each looked for before anything needs it */
static void check_needs(void)
{
    SceIoStat stat;
    char name[256], words[512];
    enum disc_found found;

    fprintf(stderr, "start: kubridge %s\n", kubridge ? "is running" : "isn't running");
    if (!kubridge) {
        refuse(TR("The kubridge plugin isn't running.\n\nCopy kubridge.skprx to ur0:tai/ and add this line under "
               "*KERNEL in ur0:tai/config.txt:\nur0:tai/kubridge.skprx\n\nThen restart the Vita."));
    }
    fprintf(stderr, "start: kubridge allocates %d, handles faults %d\n", imported(kuKernelAllocMemBlock),
            imported(kuKernelRegisterExceptionHandler));
    if (imported(kuKernelAllocMemBlock) && !imported(kuKernelRegisterExceptionHandler)) {
        refuse(TR("The kubridge plugin is too old.\n\nThe game needs v0.3 or later. Get it from\n"
               "github.com/bythos14/kubridge/releases\nand put kubridge.skprx in place of the old file.\n\nThen restart the Vita."));
    }
    if (ram < 0) {
        fprintf(stderr, "sa1: main RAM isn't at its address: %#x\n", (unsigned)ram);
        refuse(TR("The game couldn't get its memory.\n\nRestart the Vita and try again. If it stays, update "
               "kubridge.skprx to its latest version and turn off plugins you don't need."));
    }
    if (draw > 1 && sceIoGetstat(COMPILER, &stat) < 0) {
        refuse(TR("Sony's shader compiler is missing.\n\nThe game needs " COMPILER ". The ShaRKBR33D app gets it "
               "from your own Vita."));
    }
    if (playing) {
        found = disc_find(DIRECTORY "/disk", disc, sizeof disc, name, sizeof name);
        if (found != DISC_READY) {
            disc_tell(found, name, words, sizeof words);
            refuse(words);
        }
        fprintf(stderr, "disc: %s\n", disc);
    }
}

/* a filter by its settings.ini name; an unknown name is Off */
static int filter_named(const char *name)
{
    for (int f = 0; f < FILTERS; f++) {
        if (!strcmp(name, filter_key(f))) {
            return f;
        }
    }
    fprintf(stderr, "run.txt: no filter %s, off\n", name);
    return FILTER_OFF;
}

static int vmu_alone; /* run.txt's: the VMU for so many seconds, without the game */

static void settings(void)
{
    char line[320];
    FILE *file = fopen(DIRECTORY "/run.txt", "r");

    while (file && fgets(line, sizeof line, file)) {
        char *value = strchr(line, '=');

        line[strcspn(line, "\r\n")] = 0;
        if (!value) {
            continue;
        }
        *value++ = 0;
        if (!strcmp(line, "disc")) snprintf(disc, sizeof disc, "%s", value);
        else if (!strcmp(line, "keys")) snprintf(keys, sizeof keys, "%s", value);
        else if (!strcmp(line, "vsyncs")) frames_wanted = strtoul(value, NULL, 0);
        else if (!strcmp(line, "stage")) native_target_stage = atoi(value);
        else if (!strcmp(line, "act")) native_target_act = atoi(value);
        else if (!strcmp(line, "character")) native_target_character = atoi(value);
        else if (!strcmp(line, "cpu")) cpu = atoi(value);
        else if (!strcmp(line, "card")) snprintf(card, sizeof card, "%s", value);
        else if (!strcmp(line, "trace")) trace_every = strtoul(value, NULL, 0);
        else if (!strcmp(line, "say")) say_every = strtoul(value, NULL, 0);
        else if (!strcmp(line, "draw")) draw = atoi(value);
        else if (!strcmp(line, "hold")) hold = atoi(value);
        else if (!strcmp(line, "sound")) audible = atoi(value);
        else if (!strcmp(line, "echo")) echo = atoi(value);
        else if (!strcmp(line, "wav")) snprintf(wav, sizeof wav, "%s", value);
        else if (!strcmp(line, "pace")) pace = atoi(value);
        else if (!strcmp(line, "math")) check_math = atoi(value);
        else if (!strcmp(line, "wide")) wide = atoi(value), wide_given = 1;
        else if (!strcmp(line, "fast")) fast = atoi(value), fast_given = 1;
        else if (!strcmp(line, "settings")) snprintf(settings_file, sizeof settings_file, "%s", value);
        else if (!strcmp(line, "language")) words_use(atoi(value));
        else if (!strcmp(line, "pad")) live_pad = atoi(value);
        else if (!strcmp(line, "vmu")) vmu_alone = atoi(value);
        else if (!strcmp(line, "soundlog")) sound_log = atoi(value);
        else if (!strcmp(line, "movie")) native_movie_list = atoi(value);
        else if (!strcmp(line, "gamedata")) snprintf(gamedata, sizeof gamedata, "%s", value);
        else if (!strcmp(line, "dolphin")) dolphin_from = strtoul(value, NULL, 10);
        else if (!strcmp(line, "filter")) filter_given = filter_named(value);
        else if (!strcmp(line, "gputime")) gxm_gpu_time = atoi(value);
        else if (!strcmp(line, filter_tune_key(TUNE_SCANLINES))) tune_given[TUNE_SCANLINES] = atoi(value);
        else if (!strcmp(line, filter_tune_key(TUNE_MASK))) tune_given[TUNE_MASK] = atoi(value);
        else if (!strcmp(line, filter_tune_key(TUNE_CURVE))) tune_given[TUNE_CURVE] = atoi(value);
        else if (!strcmp(line, filter_tune_key(TUNE_BRIGHTNESS))) tune_given[TUNE_BRIGHTNESS] = atoi(value);
        else if (!strcmp(line, filter_tune_key(TUNE_LINES))) tune_given[TUNE_LINES] = atoi(value);
        else if (!strcmp(line, "run")) fprintf(stderr, "run: %s\n", value);
        else fprintf(stderr, "run.txt: no setting %s\n", line);
    }
    if (file) {
        fclose(file);
        sceIoRemove(DIRECTORY "/run.txt");
        return;
    }
    playing = 1;
    snprintf(card, sizeof card, "%s", DIRECTORY "/card.bin");
    draw = 2;
    audible = 1;
    pace = 1;
    snprintf(settings_file, sizeof settings_file, "%s", DIRECTORY "/settings.ini");
#ifdef GAMEDATA_STAND_IN
    /* the game's data, as the maker put it in the app, or beside the card */
    snprintf(gamedata, sizeof gamedata, "%s", "app0:gamedata.bin");
    {
        SceIoStat there;

        if (sceIoGetstat(gamedata, &there) < 0) {
            snprintf(gamedata, sizeof gamedata, "%s", DIRECTORY "/gamedata.bin");
        }
    }
#endif
    fprintf(stderr, "run: played, no run.txt\n");
}

/* the settings panel changed 16:9: the file keeps it, its other lines as
 * they were */
static void settings_wide_save(int on)
{
    struct port_settings now;

    settings_ini_load(vita_settings_path, &now);
    now.wide = on;
    fprintf(stderr, "settings: %s aspect %s, %s\n", vita_settings_path, on ? "16:9" : "4:3",
            settings_ini_save(vita_settings_path, &now) ? "saved" : "not saved");
}

/* and 60 fps */
static void settings_fast_save(int on)
{
    struct port_settings now;

    settings_ini_load(vita_settings_path, &now);
    now.fast = on;
    fprintf(stderr, "settings: %s fps %s, %s\n", vita_settings_path, on ? "60" : "30",
            settings_ini_save(vita_settings_path, &now) ? "saved" : "not saved");
}

/* the settings panel changed the controls, which the pad's next scan takes: the file keeps them */
static void settings_controls_save(const struct controls *c)
{
    struct port_settings now;

    settings_ini_load(vita_settings_path, &now);
    now.controls = *c;
    fprintf(stderr, "settings: %s controls, %s\n", vita_settings_path,
            settings_ini_save(vita_settings_path, &now) ? "saved" : "not saved");
}

/* and what is shown over the game */
static void settings_hud_save(const struct hud_choice *h)
{
    struct port_settings now;

    settings_ini_load(vita_settings_path, &now);
    now.hud = *h;
    fprintf(stderr, "settings: %s hud, %s\n", vita_settings_path,
            settings_ini_save(vita_settings_path, &now) ? "saved" : "not saved");
}

/* and the downloads, which the next act finds on the card */
static void settings_downloads_save(const struct downloads_choice *d)
{
    struct port_settings now;

    settings_ini_load(vita_settings_path, &now);
    now.downloads = *d;
    fprintf(stderr, "settings: %s downloads, %s\n", vita_settings_path,
            settings_ini_save(vita_settings_path, &now) ? "saved" : "not saved");
}

/* the filter the game starts with: every filter's tuning from the settings file (file is NULL with none: the
 * defaults), even where its filter is Off, then run.txt's filter over it. the panel edits a copy of it. the draw
 * thread makes the offscreen picture at the first picture a filter is on: with Off, nothing */
static void filter_start(const struct filter_choice *file)
{
    const int *tune;

    filter_start_choice(&port_filter, file, filter_given, tune_given);
    tune = port_filter.tune[port_filter.filter];
    if (port_filter.filter == FILTER_OFF) {
        fprintf(stderr, "filter: off, nothing made\n");
        return;
    }
    filter_set(&port_filter);
    fprintf(stderr, "filter: %s, from %s\n", filter_key(port_filter.filter),
            filter_given > FILTER_OFF ? "run.txt" : "settings.ini");
    fprintf(stderr, "filter: %s scanlines %d mask %d curve %d brightness %d lines %d\n",
            filter_key(port_filter.filter), tune[TUNE_SCANLINES], tune[TUNE_MASK], tune[TUNE_CURVE],
            tune[TUNE_BRIGHTNESS], tune[TUNE_LINES]);
}

/* the settings panel changed the filter: the file keeps it with the aspect and its other lines as they were, and the
 * game draws with it from the next picture */
static void settings_filter_save(const struct filter_choice *c)
{
    struct port_settings now;

    if (vita_settings_path) {
        settings_ini_load(vita_settings_path, &now);
        now.graphics = *c;
        fprintf(stderr, "settings: %s filter %s, %s\n", vita_settings_path, filter_key(c->filter),
                settings_ini_save(vita_settings_path, &now) ? "saved" : "not saved");
    } else {
        fprintf(stderr, "settings: no file, filter %s not saved\n", filter_key(c->filter));
    }
    if (c != &port_filter) {
        port_filter = *c;
    }
    filter_set(&port_filter);
}

/* a played game with no card of its own starts from a copy of the recompiled app's card, which is the same 128 KB
 * image of a VMU. that card is only read */
#define OLD_CARD "ux0:data/sonicadv/vmu_a1.bin"
#define CARD_BYTES 131072
static __attribute__((unused)) void adopt_card(void)
{
    static uint8_t image[CARD_BYTES];
    SceIoStat stat;
    SceUID from, to;
    int read, wrote = -1;

    if (sceIoGetstat(card, &stat) >= 0 || sceIoGetstat(OLD_CARD, &stat) < 0 || stat.st_size != CARD_BYTES) {
        return;
    }
    if ((from = sceIoOpen(OLD_CARD, SCE_O_RDONLY, 0)) < 0) {
        return;
    }
    read = sceIoRead(from, image, CARD_BYTES);
    sceIoClose(from);
    if (read != CARD_BYTES || (to = sceIoOpen(DIRECTORY "/card.new", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666)) < 0) {
        return;
    }
    wrote = sceIoWrite(to, image, CARD_BYTES);
    sceIoClose(to);
    if (wrote == CARD_BYTES && sceIoRename(DIRECTORY "/card.new", card) >= 0) {
        fprintf(stderr, "card: started from a copy of %s\n", OLD_CARD);
    } else {
        sceIoRemove(DIRECTORY "/card.new");
    }
}

int vita_math_check(void);

static void told_memory(const char *when)
{
    SceKernelFreeMemorySizeInfo left = {.size = sizeof left};

    sceKernelGetFreeMemorySize(&left);
    fprintf(stderr, "memory: free %s: %d KB of main, %d KB of video, %d KB of the phone's\n", when,
            left.size_user / 1024, left.size_cdram / 1024, left.size_phycont / 1024);
}

static int run(SceSize size, void *unused)
{
    SceKernelThreadInfo self = {.size = sizeof self};
    const char *lacking;
    char words[512];
    int names;

    (void)size, (void)unused;
    sceKernelGetThreadInfo(sceKernelGetThreadId(), &self);
    vita_stacks = (char *)(((uintptr_t)self.stack + 0xfff) & ~(uintptr_t)0xfff);

    if (stopped_take(STOPPED, words, sizeof words)) {
        notice_show(words);
        sceKernelExitProcess(0);
    }
    log_open();
    about_tell();
    fprintf(stderr, "thread: stack %p, %u KB\n", self.stack, (unsigned)self.stackSize / 1024);
    settings();
    scePowerSetArmClockFrequency(cpu);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    fprintf(stderr, "clocks: cpu %d bus %d gpu %d MHz (asked %d)\n", scePowerGetArmClockFrequency(),
            scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(), cpu);
    if (playing) {
        disc_list(DIRECTORY "/disk", stderr);
    }
    if (vmu_alone || (playing && vmu_asked())) {
        const int result = vmu_play(card, settings_file[0] ? settings_file : NULL, vmu_alone);

        fprintf(stderr, "end: %d\n", result);
        fflush(stderr);
        sceKernelExitProcess(result);
    }
    check_needs();
    memset((void *)RAM, 0, RAM_SIZE + WINDOW_SIZE);
    fprintf(stderr, "start: memory is there\n");
    for (SceUInt32 i = 0; i < 3; i++) {
        int held = kuKernelRegisterExceptionHandler(i, fault, NULL, NULL);

        if (held < 0) {
            fprintf(stderr, "start: no handler for fault %u: %#x\n", (unsigned)i, held);
        }
    }
    names = native_read_symbols();
    fprintf(stderr, "start: names %d\n", names);
    if (names < 0) {
        refuse(BAD_PACKAGE);
    }
    told_memory("at the start");
    image_clock = now;
    fprintf(stderr, "start: code at %08x\n", (unsigned)code_at);
#ifdef GAMEDATA_STAND_IN
    if (!gamedata[0]) {
        fprintf(stderr, "sa1: this build holds no game data, and no gamedata= was given\n");
        end_run("no game data", 2);
    }
#endif
    if (gamedata[0]) {
        int loaded;

        loading_open();
        loaded = gamedata_load(gamedata, loading_progress);
        loading_close();
        if (!loaded) {
            refuse(BAD_PACKAGE);
        }
    }
    if (!image_open(disc, 45000)) {
        fprintf(stderr, "sa1: no disc at %s\n", disc);
        disc_tell(DISC_UNREADABLE, disc, words, sizeof words);
        refuse(words);
    }
    if (keys[0]) {
        native_keys_open(keys);
    } else if (playing || live_pad) {
        vita_pad_open();
    }
#ifndef GAMEDATA_STAND_IN
    /* the dev build alone takes the recompiled app's card: a public build starts with a new one */
    if (playing) {
        adopt_card();
    }
#endif
    if (card[0]) {
        native_card_open(card);
        /* a save takes some 80 ms of file calls, five frames at 60 fps */
        native_card_spare = 1;
        native_clock = local_time;
        /* before the graphics start, so that a player can still be told */
        if (playing) {
            switch (native_card_check()) {
            case NATIVE_CARD_FINE:
                break;
            case NATIVE_CARD_RESTORED:
                refuse(TR("Your save was damaged or missing, so the game put back its backup copy.\n\nOnly what was "
                       "saved last may be lost.\n\nStart the game again to play."));
            case NATIVE_CARD_DAMAGED:
                offer_backup();
                refuse(TR("Your save is damaged, and there is no good backup copy of it.\n\nThe game left it as it is:\n"
                       DIRECTORY "/card.bin\n\nTo start a new save, move that file away."));
            }
        }
    }
    if (draw) {
        native_records_plain = 1;
        native_picture_sink = draw > 1 && gxm_open() ? gxm_picture : drop_picture;
        if (playing && native_picture_sink == drop_picture) {
            stop_words = TR("The game couldn't start its graphics.\n\nRestart the Vita and turn off plugins you don't "
                         "need.\nIf it stays, get libshacccg.suprx again with the ShaRKBR33D app.");
            end_run("no picture", 2);
        }
        if (native_picture_sink == gxm_picture) {
            native_panel_draw = gxm_hold_show;
            native_panel_graphics = 1;
            native_touch = vita_touch;
            sa1_name_ask = keyboard_ask;
            sa1_name_poll = keyboard_poll;
            sa1_restart = restart;
#ifndef GAMEDATA_STAND_IN
            sa1_debug_open(DIRECTORY "/debug-spot.txt");
#endif
            filter_drawn = 1;
        }
        told_memory("with the picture");
    }
    if (audible) {
        static char any;

        native_sound_engine = audio_open(wav, echo) ? (struct sa_engine *)&any : NULL;
        if (sound_log) {
            audio_log_open(DIRECTORY "/sound_log.txt");
        }
        told_memory("with the sound");
    }
    if (settings_file[0]) {
        struct port_settings loaded;
        int found = settings_ini_load(settings_file, &loaded);

        vita_settings_path = settings_file;
        fprintf(stderr, "settings: %s %s, aspect %s, filter %s\n", settings_file, found ? "read" : "missing",
                loaded.wide ? "16:9" : "4:3", filter_key(loaded.graphics.filter));
        if (!wide_given) {
            wide = loaded.wide;
        }
        file_filter = loaded.graphics;
        have_file = 1;
        sa1_wide_changed = settings_wide_save;
        if (!fast_given) {
            fast = loaded.fast;
        }
        sa1_fast_changed = settings_fast_save;
        port_controls = loaded.controls;
        sa1_controls_changed = settings_controls_save;
        port_hud = loaded.hud;
        sa1_hud_changed = settings_hud_save;
        port_downloads = loaded.downloads;
        downloads_use(&port_downloads);
        sa1_downloads_changed = settings_downloads_save;
    }
    if (filter_drawn) {
        sa1_filter_changed = settings_filter_save;
        filter_start(have_file ? &file_filter : NULL);
    }
    if (wide) {
        sa1_wide_on();
    } else if (vita_settings_path) {
        /* the saves' own 16:9 flag is never read here */
        sa1_wide_set(0);
    }
    native_count_past = count_past;
    sa1_fast_set(fast);
    fprintf(stderr, "settings: %s fps, language %s\n", fast ? "60" : "30", words_name());
    native_threads_reserve();
    if ((lacking = sa1_statics_find())) {
        fprintf(stderr, "sa1: no name %s\n", lacking);
        end_run("no names", 2);
    }
    /* toward zero, tiny numbers as zero; a NaN keeps its form */
    __asm__ volatile("vmsr fpscr, %0" : : "r"(0x01c00000U));
    if (check_math) {
        vita_math_check();
    }
    native_asm_init();
    native_programs_keep();
    told_memory("as the game starts");
    native_run_main(vita_stacks + THREADS_STACKS, GAME_STACK);
    end_run("main returned", 1);
}

int main(void)
{
    int thread;

    language_start(); /* before any message */
    thread = sceKernelCreateThread("game", run, 0x10000100, THREADS_STACKS + GAME_STACK + RUNNER_STACK, 0, 0x10000, NULL);
    if (thread < 0 || sceKernelStartThread(thread, 0, NULL) < 0) {
        FILE *log = fopen(DIRECTORY "/log.txt", "w");

        if (log) {
            fprintf(log, "sa1: no thread for the game: %#x\nend: 2\n", thread);
            fclose(log);
        }
        notice_show(tr("The game couldn't get its memory.\n\nRestart the Vita and turn off plugins you don't need."));
        return 2;
    }
    sceKernelWaitThreadEnd(thread, NULL, NULL);
    return 0;
}
