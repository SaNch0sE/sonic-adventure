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
 *   wide=1         16:9, as a played game has it
 *   pad=1          the Vita's own pad, as a played game reads it, where no keys are given
 *   movie=N        story movie list N, 1 to 8, once in the opening's place
 *   dolphin=V      from vsync V, the dolphin trigger's sound every 2 vsyncs, as Sonic standing in it asks
 *   soundlog=1     each sound command, with its vsync, in DIRECTORY/sound_log.txt, written every 300 vsyncs
 *
 * nothing waits for a vsync and nothing is drawn, so the time between two frames' ends is the game's own work on its
 * core, less the disc's reads, which are told apart */
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <kubridge.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>

#include "audio.h"
#include "gamedata.h"
#include "loading.h"
#include "gxm.h"
#include "image.h"
#include "pad.h"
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
static char disc[256], keys[256], card[256], wav[256], gamedata[256];
/* no run.txt: the game is played */
static int playing;
#define PLAYED_DISC "ux0:data/flycast/games/Sonic Adventure (Europe)/track03.bin"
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
void __real__init_vita_heap(void);
void __wrap__init_vita_heap(void);
void __wrap__init_vita_heap(void)
{
    SceKernelAllocMemBlockKernelOpt at = {.size = sizeof at, .attr = 1, .field_C = RAM};

    ram = kuKernelAllocMemBlock("game ram", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, RAM_SIZE + WINDOW_SIZE, &at);
    __real__init_vita_heap();
}

/* ---- the log: each line is on the card before the next, so a run that dies leaves what it said ---- */
static int log_to = -1;

static int log_write(void *cookie, const char *from, int size)
{
    (void)cookie;
    sceIoWrite(log_to, from, (SceSize)size);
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
void native_report(const char *why)
{
    fprintf(stderr, "sa1: %s after %lu vsyncs: ", why, native_vsyncs);
    native_report_state(stderr);
    if (draw > 1) {
        gxm_report();
    }
    fflush(stderr);
}

static void end_run(const char *why, int status) __attribute__((noreturn));
static void end_run(const char *why, int status)
{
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
    }
    fprintf(stderr, "end: %d\n", status);
    fflush(stderr);
    fclose(stderr);
    sceKernelExitProcess(status);
    for (;;) {
    }
}

extern int loader_error_flag;
void syBtExit(void) __attribute__((noreturn));
void syBtExit(void)
{
    end_run(loader_error_flag ? "the game left at a disc error" : "the game left", loader_error_flag ? 2 : 0);
}

void port_stop(const char *what, const char *name, uint32_t number)
{
    fprintf(stderr, "sa1: the game stopped: %s %s 0x%x\n", what, name ? name : "", (unsigned)number);
    end_run("the game stopped", 2);
}

void syCacheICI_P2_(void)
{
}

/* a vsync that comes late moves those after it, as the game has no way to skip one */
static void wait_vsync(void)
{
    unsigned long long at = now();

    if (vsync_due && at < vsync_due) {
        sceKernelDelayThread((SceUInt)(vsync_due - at));
        waited += now() - at;
        at = vsync_due;
    } else {
        vsyncs_late += vsync_due && at > vsync_due + 1000;
    }
    vsync_due = at + 16683;
}

void native_vsync(void)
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
    if (vsync_function) {
        vsync_function();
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
/* the disc a played game reads: the data track of the dump in DIRECTORY/disk, which its .gdi names, its sectors from
 * 45000 on, or else PLAYED_DISC. A .gdi's rows give a track's number, first sector, kind (4 data), sector size and
 * file, the name in quotes where it has spaces */
static void find_disc(void)
{
    SceUID dir = sceIoDopen(DIRECTORY "/disk");
    SceIoDirent entry;

    snprintf(disc, sizeof disc, "%s", PLAYED_DISC);
    while (dir >= 0 && sceIoDread(dir, &entry) > 0) {
        size_t length = strlen(entry.d_name);
        char path[300], line[300];
        FILE *gdi;

        if (length < 5 || strcasecmp(entry.d_name + length - 4, ".gdi")) {
            continue;
        }
        snprintf(path, sizeof path, DIRECTORY "/disk/%s", entry.d_name);
        if (!(gdi = fopen(path, "r"))) {
            continue;
        }
        while (fgets(line, sizeof line, gdi)) {
            unsigned number, first, kind, size;
            int used = 0;
            char name[256], *at;

            if (sscanf(line, "%u %u %u %u %n", &number, &first, &kind, &size, &used) != 4 || first != 45000 ||
                kind != 4) {
                continue;
            }
            at = line + used;
            if (*at == '"') {
                char *end = strchr(++at, '"');

                if (!end) {
                    continue;
                }
                *end = 0;
                snprintf(name, sizeof name, "%s", at);
            } else if (sscanf(at, "%255s", name) != 1) {
                continue;
            }
            snprintf(disc, sizeof disc, DIRECTORY "/disk/%s", name);
            break;
        }
        fclose(gdi);
        if (strcmp(disc, PLAYED_DISC)) {
            break;
        }
    }
    if (dir >= 0) {
        sceIoDclose(dir);
    }
    fprintf(stderr, "disc: %s\n", disc);
}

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
        else if (!strcmp(line, "wide")) wide = atoi(value);
        else if (!strcmp(line, "pad")) live_pad = atoi(value);
        else if (!strcmp(line, "soundlog")) sound_log = atoi(value);
        else if (!strcmp(line, "movie")) native_movie_list = atoi(value);
        else if (!strcmp(line, "gamedata")) snprintf(gamedata, sizeof gamedata, "%s", value);
        else if (!strcmp(line, "dolphin")) dolphin_from = strtoul(value, NULL, 10);
        else if (!strcmp(line, "run")) fprintf(stderr, "run: %s\n", value);
        else fprintf(stderr, "run.txt: no setting %s\n", line);
    }
    if (file) {
        fclose(file);
        sceIoRemove(DIRECTORY "/run.txt");
        return;
    }
    playing = 1;
    find_disc();
    snprintf(card, sizeof card, "%s", DIRECTORY "/card.bin");
    draw = 2;
    audible = 1;
    pace = 1;
    wide = 1;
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

void vita_math_check(void);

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

    (void)size, (void)unused;
    sceKernelGetThreadInfo(sceKernelGetThreadId(), &self);
    vita_stacks = (char *)(((uintptr_t)self.stack + 0xfff) & ~(uintptr_t)0xfff);

    log_open();
    fprintf(stderr, "thread: stack %p, %u KB\n", self.stack, (unsigned)self.stackSize / 1024);
    settings();
    scePowerSetArmClockFrequency(cpu);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    fprintf(stderr, "clocks: cpu %d bus %d gpu %d MHz (asked %d)\n", scePowerGetArmClockFrequency(),
            scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(), cpu);
    if (ram < 0) {
        fprintf(stderr, "sa1: main RAM isn't at its address, %#x: is kubridge.skprx there?\n", ram);
        end_run("no memory", 2);
    }
    memset((void *)RAM, 0, RAM_SIZE + WINDOW_SIZE);
    fprintf(stderr, "start: memory is there\n");
    for (SceUInt32 i = 0; i < 3; i++) {
        int held = kuKernelRegisterExceptionHandler(i, fault, NULL, NULL);

        if (held < 0) {
            fprintf(stderr, "start: no handler for fault %u: %#x\n", (unsigned)i, held);
        }
    }
    fprintf(stderr, "start: names %d\n", native_read_symbols());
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
            end_run("no game data", 2);
        }
    }
    if (!image_open(disc, 45000)) {
        fprintf(stderr, "sa1: no disc at %s\n", disc);
        end_run("no disc", 2);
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
    }
    if (draw) {
        native_records_plain = 1;
        native_picture_sink = draw > 1 && gxm_open() ? gxm_picture : drop_picture;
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
    if (wide) {
        sa1_wide_on();
    }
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
    int thread = sceKernelCreateThread("game", run, 0x10000100, THREADS_STACKS + GAME_STACK + RUNNER_STACK, 0, 0x10000,
                                       NULL);

    if (thread < 0 || sceKernelStartThread(thread, 0, NULL) < 0) {
        FILE *log = fopen(DIRECTORY "/log.txt", "w");

        fprintf(log, "sa1: no thread for the game: %#x\nend: 2\n", thread);
        fclose(log);
        return 2;
    }
    sceKernelWaitThreadEnd(thread, NULL, NULL);
    return 0;
}
