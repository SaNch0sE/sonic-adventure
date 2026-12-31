/* what the native slice's runner and shim share. they are the host's C.
 * they declare the game's names themselves, in the SH-4's widths that
 * prelude.h gives the game */
#ifndef NATIVE_H
#define NATIVE_H
#include <time.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* where the game's 4 GB of addresses lie on the host, a multiple of 4 GB. a
 * reference is an address there, and refs.py makes a pointer of one */
#ifndef NATIVE_DOMAIN
#define NATIVE_DOMAIN 0ULL
#endif

/* where the console's registers from 0xa05f0000 on lie. the Vita has no page
 * there, and holds them past main RAM (engine/tools/vita.py) */
#ifdef __vita__
#define NATIVE_REGISTERS 0x8d410000UL
#else
#define NATIVE_REGISTERS (NATIVE_DOMAIN + 0xa05f0000UL)
#endif

/* a reference as the host's pointer, null staying null */
static inline void *native_widen(uint32_t reference)
{
    return reference ? (void *)(NATIVE_DOMAIN | reference) : NULL;
}

/* the disc's directory, as the runner was given it */
extern const char *native_disc;
extern unsigned long native_vsyncs;
/* a file of size bytes read to dest, whose pointers into itself are in main
 * RAM's physical view: they take dest's */
void native_file_moved(void *dest, int32_t size);
/* the survey of the memory the game reaches, mirrors.c's: an area it closes,
 * and its start, once every area is mapped */
void native_survey_area(void *at, size_t size);
void native_survey_start(void);
/* open the areas for a host's call that writes to at, and close them */
void native_survey_open(const void *at);
void native_survey_close(void);
/* the stage and act the run begins after the opening. the stage is -1 for
 * the menus */
extern int native_target_stage, native_target_act, native_target_character;
/* a test run's movie list, 1 to 8, which plays once in the opening's place;
 * -1, movie.c's own, for none */
extern int native_movie_list;

/* sa1_main is src/main.c's main, renamed by native.mk. native_run_main runs
 * it on size bytes of stack at stack until it returns */
void sa1_main(void);
void native_run_main(void *stack, size_t size);
/* map the threads' stacks in the domain, whole, before the game's main
 * runs. a run that can't map them ends */
void native_threads_reserve(void);
/* map size bytes of zeros at at, where the host has placed nothing. a run
 * that can't map them ends, naming what */
void native_map(void *at, size_t size, const char *what);
/* block, which the host's allocator gave the run's start. a start it gave
 * null says in one line what the memory is for, and ends with 2 */
static inline void *native_memory(void *block, const char *what)
{
    if (!block) {
        fprintf(stderr, "sa1: no memory for %s\n", what);
        exit(2);
    }
    return block;
}

/* report where play got to, and what texture memory holds, on stream */
void native_report_state(FILE *stream);
void native_report(const char *why);
/* these are play.c's, each null in a program that links no play.c.
 * native_play_option returns 1 where it takes the option, and 0 where the
 * option isn't play's. recorded is nonzero where keys or a hook give the
 * pads, and play.c then reads no live pad. native_play_close reports play.c's
 * figures */
int native_play_option(const char *name, const char *value)
    __attribute__((weak));
void native_play_open(const char *disc, int recorded) __attribute__((weak));
void native_play_close(void) __attribute__((weak));
/* take play.c's lines out of the settings text read from path, leaving the
 * rest for the backend. a window also shows an alert's words in a box */
void native_play_settings(char *text, const char *path) __attribute__((weak));
void native_play_alert(const char *words) __attribute__((weak));
/* write to out name's path among the player's settings, or among their
 * data where data is nonzero. it returns out, or null where the user has no
 * home or out has no room */
const char *native_settings_place(char *out, size_t size, int data,
                                  const char *name);
/* the file at path's text, or null where it can't be read */
char *native_settings_read(const char *path);
/* give take the name and value of each line of text that holds a name. take
 * returns 1 for its own line, which goes blank so the rest keep their
 * numbers. it returns 0 for another's line, and -1 for a value it refuses. a
 * refusal ends the run, naming path's line */
void native_settings_take(char *text, const char *path,
                          int (*take)(const char *name, const char *value));
/* where a frame's records go and what waits out a vsync, which
 * native_play_open sets. it sets what reads the live pad only in a window
 * without recorded pads. each is null until set */
extern void (*native_picture_sink)(const uint8_t *records, size_t bytes);
extern void (*native_pace)(void);
extern void (*native_pad_read)(void *pad);
/* shake the live pad at strength, from 0 to 65535, for ms. the shaking falls
 * to none over the last fade_ms. it returns nonzero where the pad shakes. a
 * call of 0 ms only answers. native_play_open sets it beside
 * native_pad_read */
extern int (*native_rumble)(uint32_t strength, uint32_t ms, uint32_t fade_ms);
/* name, open to read, in the game's current directory on the disc, or null.
 * its case doesn't count, as for gdFsOpen */
FILE *native_disc_file(const char *name);
/* the sa_name_id of name's path on the disc from that directory, in upper
 * case. the disc need not hold the file */
uint32_t native_disc_file_id(const char *name);
/* each file of the build's disc that SHA256SUMS sums, by its path below the
 * root, and its sum. native.mk writes the table */
struct native_disc_sum {
    const char *path, *sum;
};
extern const struct native_disc_sum native_disc_sums[];
extern const int native_disc_sum_count;
/* nonzero where the disc at native_disc differs from the build's. words
 * then says how, by the first file of the table that differs or can't be
 * read */
int native_disc_differs(char *words, size_t size);
/* the last name gdFsOpen took, which names the program a decode writes */
extern char native_last_opened[64];
/* play.c's engine, or null in a run without one. the game's calls name it
 * where make dc's name SA_DC_ENGINE */
extern struct sa_engine *native_engine;
/* the engine the adapter's sound calls reach, play's, or null where nothing
 * plays or keeps its sound */
extern struct sa_engine *native_sound_engine;
/* SSE's MXCSR at reset: round to nearest, every exception masked. a call
 * into the engine runs under it. the game rounds toward zero and flushes, as
 * the SH-4 does. native_fpu_host loads it and returns the game's MXCSR, which
 * native_fpu_game loads back as the call returns */
#define DEFAULT_MXCSR 0x1f80U
#ifdef __SSE__
static inline uint32_t native_fpu_host(void)
{
    uint32_t game = __builtin_ia32_stmxcsr();

    __builtin_ia32_ldmxcsr(DEFAULT_MXCSR);
    return game;
}

static inline void native_fpu_game(uint32_t game)
{
    __builtin_ia32_ldmxcsr(game);
}
#elif defined(__arm__)
/* the Vita's threads start with FPSCR at 0x03000000: to nearest, with tiny
 * numbers as zero and one NaN */
static inline uint32_t native_fpu_host(void)
{
    uint32_t game;

    __asm__ volatile("vmrs %0, fpscr" : "=r"(game));
    __asm__ volatile("vmsr fpscr, %0" : : "r"(0x03000000U));
    return game;
}

static inline void native_fpu_game(uint32_t game)
{
    __asm__ volatile("vmsr fpscr, %0" : : "r"(game));
}
#endif
/* a frame's lists are over, and njkm.c's write pointers start again */
void native_lists_over(void);
/* the native_disc_file_id of the file that gave its texels to the texture
 * record at texaddr. it returns 0 for a texture made in memory, and where
 * texaddr addresses no record */
uint32_t native_texture_file(uint32_t texaddr);
/* a renderer that takes the texels as the game loads them, and names them in
 * the records itself. slot is a record of texture memory, from 1. loaded
 * gives its PVRT chunk, with length bytes from there. named gives the word
 * its sa_cap_texture's file then holds. released comes after the records'
 * SA_CAP_FREE. where native_texels is null, as on a PC, nothing is called */
struct native_texels {
    void (*loaded)(uint32_t slot, const uint8_t *chunk, uint32_t length);
    uint32_t (*named)(uint32_t slot);
    void (*released)(uint32_t slot);
};
extern const struct native_texels *native_texels;
uint32_t native_texture_slot(uint32_t texaddr);
/* the game loaded the first count textures of texlist, an NJS_TEXLIST.
 * names gives their names, or is null for the list's own. each texture of a
 * list given to sa1_textures_released has a record that ended */
void sa1_textures_loaded(const void *texlist, uint32_t count,
                         const char *const *names);
void sa1_textures_released(const void *texlist);
/* the most each of the adapter's tables held, to stderr */
void sa1_names_report(void);
/* find each of the game's statics that the adapter reads by name. it
 * returns null where it finds them all, or the first name it lacks, and then
 * keeps none. the game's draws read them, so the game starts only after a
 * null */
const char *sa1_statics_find(void);
/* hand port_chord the first pad's record after each sample a live pad or a
 * script gives. outside the Dreamcast port_chord leaves it as it is */
void sa1_chord(void *pad);
/* TRUE leaves out of the records what names a draw across pictures, and the
 * act's scene, for a reader that shows each picture as it is: a draw's
 * instance, thing and nth are 0. it is set before the game starts. on a PC,
 * SA_RECORDS_PLAIN in the environment sets it */
extern int native_records_plain;
/* play's place, speed and rand's seed on stream, in a line. SA_TRACE=N in the
 * environment gives one each N vsyncs, as the Vita's run.txt does */
void sa1_trace(FILE *stream);
/* switch on the 16:9 or 60 fps toggle, as save_load does for a save that
 * kept it on */
void sa1_wide_on(void);
/* 16:9 on or off, and a save never decides it after this */
void sa1_wide_set(int on);
/* called with the new state when the settings panel closes after a change
 * to 16:9. NULL where nothing keeps it */
extern void (*sa1_wide_changed)(int on);
void sa1_fast_on(void);
/* 60 fps on or off, for the settings panel, and its change as sa1_wide_changed
 * has 16:9's */
void sa1_fast_set(int on);
extern void (*sa1_fast_changed)(int on);
/* the split frame's figures (src/system/present.c) from a host that times
 * its work. native_count_past gives the counts since the last vsync, which
 * syTmrGetCount adds, and is null where the count moves at vsyncs alone.
 * sa1_fast_wanted is 1 while the game asks for 60. sa1_render_took takes the
 * last picture's time to draw, in counts of 1.28 us, as Kamui times a
 * render. sa1_fast_report tells how many frames showed both pictures */
extern uint32_t (*native_count_past)(void);
int sa1_fast_wanted(void);
void sa1_render_took(uint32_t counts);
void sa1_fast_report(FILE *stream);
/* play.c's figures for the readout, the port's on-screen timing display.
 * waited_ns is the time the game's thread waited out vsyncs. device_ns is
 * the device's time for the last picture it timed. late counts the vsyncs
 * the game reached after their time, and lost those it fell behind by. a run
 * without play.c leaves them 0 */
struct sa1_figures {
    uint64_t waited_ns, device_ns, late, lost;
};
extern struct sa1_figures sa1_figures;
/* write the pictures of the run's stage to path, as sa_capture.h's records */
void native_capture_open(const char *path);
/* the head of the game's record of a pad, Shinobi's PDS_PERIPHERAL */
struct native_pad {
    uint32_t id, support, on, off, press, release;
    uint16_t r, l;
    int16_t x1, y1, x2, y2;
};
/* the shim gives pads.c the first pad's record. native_keys_open opens a
 * script of keys to play, and sets native_scripted */
void native_pad_record(void *pad);
void native_keys_open(const char *path);
extern int native_scripted;
/* a port-only button in a host's held word, above every one of Shinobi's
 * PDD_DGT bits (the triggers are bits 16 and 17): the Vita's Select, and bit
 * 0x100000 of a key script's buttons. pdExecPeripheralServer copies the
 * port's bits into native_port_buttons and clears them from the record the
 * game reads, so the game never sees them */
#define PAD_PORT_SELECT 0x00100000u
#define PAD_PORT_BUTTONS PAD_PORT_SELECT
extern uint32_t native_port_buttons;
/* the first pad's held word as the last read left it: the game's buttons
 * with the port's. native_pad_poll reads the pad first, as the game's wait
 * would, without the chord, for a loop that holds the game. a host whose
 * pad is remapped (controls.h) sets native_pad_unmapped, and both then give
 * its word: the settings panel's buttons stay where they are */
extern uint32_t (*native_pad_unmapped)(void);
uint32_t native_pad_held(void);
uint32_t native_pad_poll(void);
/* read the program's own symbols, once. it returns 0 once they are read.
 * else it returns -1 for a file it can't read, and 1 for one with no symbol
 * table. native_symbol gives an object's address by its name, or null.
 * native_name_id gives a function's sa_name_id, or 0 */
int native_read_symbols(void);
char *native_symbol(const char *name);
uint32_t native_name_id(void *function);

/* the hooks: calls made at fixed places in a run. bare.c's bodies do
 * nothing, but its native_hook_opening returns 1. native_hook_option returns
 * how many of argv's words, from argv[1], a hook's option took. it returns 0
 * where argv[1] names none. native_hook_usage holds the hooks' options for
 * the usage line */
int native_hook_option(int argc, char **argv);
extern const char native_hook_usage[];
/* native_hook_run_start runs once options and settings are taken. it
 * returns nonzero where a hook gives the run's pads. native_hook_run_end runs
 * once the run has had its FRAMES vsyncs, or as the game leaves by
 * syBtExit */
int native_hook_run_start(void);
void native_hook_run_end(void);
/* without a live pad, native_hook_pads returns nonzero where a hook gives
 * the pad in place of keys. native_hook_pad_scan runs before the game's
 * pad_scan with the first pad's record, and native_hook_pad_scanned runs
 * after it */
int native_hook_pads(void);
void native_hook_pad_scan(void *pad);
void native_hook_pad_scanned(void);
/* called as the opening starts in a run with a target. it returns nonzero
 * where the opening ends into the target's act, and 0 where its movies play */
int native_hook_opening(void);
/* at a read of the clock, native_hook_clock may write a count of seconds
 * from 1950 to count. it returns 0 where the host's time stands.
 * native_hook_date takes the count the read took */
int native_hook_clock(uint32_t *count);
void native_hook_date(uint32_t count);
/* a texture list's release */
void native_hook_textures_released(void *texlist);
/* the hooks the game's C calls, which prelude.h declares to it and
 * describes. the adapter's C reads both headers, so a hook's two
 * declarations must agree. bare.c's bodies must agree with them too */
void native_hook_stage_start(void);
void native_hook_stage_step(void);
void native_hook_frame_end(void);
void native_hook_frame_waited(void);
void native_hook_task_flags(unsigned int flags);
void native_hook_task_parent(void *parent);
void native_hook_task_alloc(void *task, int level, void *step, void *root_step);
void native_hook_task_destroy(void *task);
void native_hook_heap_free(void *memory);
void native_hook_texture_load(const char *name);
void native_hook_music_request(int music);
void native_hook_voice_request(int voice);

/* XMTRX: XF0 to XF15, as sa_ftrv takes them */
float *native_xmtrx(void);
/* each program the loader reads, by its file's name: its data's and its bss'
 * bounds, in programs.py's table. native_programs_keep copies the data as the
 * run starts. native_program_read puts a program's data back and zeros its
 * bss */
struct native_program {
    const char *file;
    char *data, *data_end, *bss, *bss_end;
};
extern const struct native_program native_programs[];
extern const int native_program_count;
void native_programs_keep(void);
void native_program_read(const char *file);
/* write address over the word of object that holds mark */
void native_address32(void *object, unsigned long size, int mark,
                      void *address);
/* the memory card's image at path, made where no file is there, which a run
 * reads and writes */
void native_card_open(const char *path);
/* read the card now, ahead of the game, and tell how it was found. one that
 * is missing or damaged comes back from the copy of the card before the last
 * change, card.c's name.old. where there is no whole copy either, a damaged
 * card stays as it is, and a run that goes on ends at its first use */
enum native_card_state {
    NATIVE_CARD_FINE, /* whole, or new */
    NATIVE_CARD_RESTORED,
    NATIVE_CARD_DAMAGED
};
enum native_card_state native_card_check(void);
/* 1 where a change is written on a spare thread, set before the game starts.
 * the game then takes it as stored at once. where that write failed, the next
 * change is written in its call, and gives the game its result */
extern int native_card_spare;
/* wait for the change being written, if any */
void native_card_wait(void);

/* the files in folder, which lies beside the card's file, whose names end in ending in any case: how many, by name, at
 * most most. a longer name than NATIVE_FILE holds is left out */
#define NATIVE_FILE 64
int native_folder(const char *folder, const char *ending, char names[][NATIVE_FILE], int most);
/* one of them whole, for the caller to free, or null where it can't be read or has more than most bytes */
uint8_t *native_folder_read(const char *folder, const char *file, uint32_t most, uint32_t *length);

/* files the game finds on the card that don't lie there: the player's downloads. they are only read, take no blocks and
 * come before a card's own of the same name. whoever lends them keeps their bytes while they are lent */
#define NATIVE_LENT 16
struct native_lent {
    char name[13];
    const uint8_t *file;
    uint32_t blocks;
};
extern struct native_lent native_lent[NATIVE_LENT];
extern int native_lent_count;
/* 1 for a file of the card's own that the game mustn't find now. null: none */
extern int (*native_card_hides)(const char *name);

/* the player's backups of the card: whole copies of its file in the folder
 * saves beside it, each named by its date and time and then the player's name
 * for it. the list also has the card before the last change, which card.c
 * keeps, first, as the automatic one */
#define NATIVE_BACKUPS 100
#define NATIVE_BACKUP_LETTERS 24
#define NATIVE_BACKUP_FILE 256
/* the name of the copies that native_backup_use makes */
#define NATIVE_BACKUP_SWITCH "Before switching"
/* the card's file, or null where the run has none */
const char *native_card_path(void);
struct native_backup {
    char file[NATIVE_BACKUP_FILE]; /* in the folder, empty for the automatic */
    char name[NATIVE_BACKUP_FILE]; /* in UTF-8 */
    struct tm when;
    int automatic;
};
/* the newest backups into list, the automatic one and then the newest first:
 * how many, at most most */
int native_backups(struct native_backup *list, int most);
/* 1 where the backup's file is a whole card. it reads the file */
int native_backup_whole(const struct native_backup *backup);
/* the start of the card's file name in the backup, up to size bytes: how many,
 * 0 where the card has no such file, and -1 where the backup is damaged */
int native_backup_file(const struct native_backup *backup, const char *name,
                       uint8_t *to, uint32_t size);
/* a time as the player's clock has it. the C library's, unless the host sets
 * another: the Vita's library knows no time zone */
extern void (*native_clock)(const time_t *at, struct tm *local);
/* copy the card as last saved, under name, or as "Backup" and the next number
 * where name is null. this and each below gives 1 where it is done */
int native_backup_make(const char *name, const struct tm *now);
/* the characters a file's name can't have are left out of name, and those past
 * NATIVE_BACKUP_LETTERS. 0 where none are left */
int native_backup_rename(const struct native_backup *backup, const char *name);
int native_backup_delete(const struct native_backup *backup);
/* make the backup the card, after a copy of the card till now where no backup
 * is the same. the run must end next, as native_card_replace says. of those
 * copies the last three stay */
int native_backup_use(const struct native_backup *backup, const struct tm *now);
/* the newest whole backup, for a damaged card */
int native_backup_newest(struct native_backup *backup);

/* the engine whose storage holds the card: play.c's, or null in a run
 * without one. card.c then reads and writes the file itself */
extern struct sa_engine *native_card_engine;
/* memory went back to the heap: forget a thread whose record it held */
void native_thread_freed(void *memory);
/* run one vsync */
void native_vsync(void);
/* fill asm2c.py's tables */
void native_asm_init(void);
/* report name's first call. stubs.py's stubs call it */
void native_stub(const char *name);

#endif
