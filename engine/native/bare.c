/* the hooks' bodies. a hook is a call made at a fixed place in a run. native.h
 * declares each, and prelude.h declares those the game's C calls. the bodies
 * down to native_hook_voice_request do nothing. one that answers gives 0, but
 * the opening's gives 1 */
#include <stdint.h>
#include <string.h>

#include "native.h"

const char native_hook_usage[] = "";

int native_hook_option(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    return 0;
}

int native_hook_run_start(void)
{
    return 0;
}

void native_hook_run_end(void)
{
}

int native_hook_pads(void)
{
    return 0;
}

void native_hook_pad_scan(void *pad)
{
    (void)pad;
}

void native_hook_pad_scanned(void)
{
}

/* the opening ends into the target's act */
int native_hook_opening(void)
{
    return 1;
}

int native_hook_clock(uint32_t *count)
{
    (void)count;
    return 0;
}

void native_hook_date(uint32_t count)
{
    (void)count;
}

void native_hook_textures_released(void *texlist)
{
    (void)texlist;
}

void native_hook_stage_start(void)
{
}

void native_hook_stage_step(void)
{
}

#ifndef __vita__ /* the Vita's runner times the frames by it */
void native_hook_frame_end(void)
{
}
#endif

void native_hook_frame_waited(void)
{
}

void native_hook_task_flags(unsigned int flags)
{
    (void)flags;
}

void native_hook_task_parent(void *parent)
{
    (void)parent;
}

void native_hook_task_alloc(void *task, int level, void *step, void *root_step)
{
    (void)task;
    (void)level;
    (void)step;
    (void)root_step;
}

void native_hook_task_destroy(void *task)
{
    (void)task;
}

void native_hook_heap_free(void *memory)
{
    (void)memory;
}

void native_hook_texture_load(const char *name)
{
    (void)name;
}

void native_hook_music_request(int music)
{
    (void)music;
}

void native_hook_voice_request(int voice)
{
    (void)voice;
}

/* the hooks round the loads and the sound calls. marks.py renames the game's
 * own definition of each with the prefix native_real_ */
int native_real_loader_read_prs(char *name, void *dest);
int native_real_loader_read_file(char *name, void *dest);
int native_real_sound_play(int, int, int, int);
int native_real_sound_play_at(int, int, int, int, float, float, float);
int native_real_sound_play_held(int, int, int, int);
int native_real_sound_play_for(int, int, int, int, int);
int native_real_sound_play_at_for(int, int, int, int, float, float, float, int);
int native_real_sound_play_around(int, int, int, int, float, float, float,
                                  float, int);
void native_real_sound_stop(int);
void native_real_sound_stop_id(int);
/* the releases after Japan's answer from these five whether the driver took
 * them. the game's C compiles to either kind, so the wrapper's follows it */
#if REGION > REGION_JAPAN
#define SOUND_ANSWER int
#define ANSWER return
#else
#define SOUND_ANSWER void
#define ANSWER
#endif
SOUND_ANSWER native_real_sound_set_volume(int, int);
SOUND_ANSWER native_real_sound_set_pan(int, int);
SOUND_ANSWER native_real_sound_set_pitch(int, int);
SOUND_ANSWER native_real_sound_mute(void);
SOUND_ANSWER native_real_sound_unmute(void);

int loader_read_prs(char *name, void *dest)
{
    return native_real_loader_read_prs(name, dest);
}

int loader_file_size(char *name);

int loader_read_file(char *name, void *dest)
{
    int result = native_real_loader_read_file(name, dest);

    /* a field's message file, as SS_MES_S_E.BIN */
    if (result != -1 && (strstr(name, "mes_") || strstr(name, "MES_"))) {
        int size = loader_file_size(name);

        if (size < 0) {
            fprintf(stderr, "sa1: %s: no size, so its pointers stay\n", name);
        } else {
            native_file_moved(dest, size);
        }
    }
    return result;
}

int sound_play(int se, int id, int priority, int volume)
{
    return native_real_sound_play(se, id, priority, volume);
}

int sound_play_at(int se, int id, int priority, int volume, float x, float y,
                  float z)
{
    return native_real_sound_play_at(se, id, priority, volume, x, y, z);
}

int sound_play_held(int se, int id, int priority, int volume)
{
    return native_real_sound_play_held(se, id, priority, volume);
}

int sound_play_for(int se, int id, int priority, int volume, int updates)
{
    return native_real_sound_play_for(se, id, priority, volume, updates);
}

int sound_play_at_for(int se, int id, int priority, int volume, float x,
                      float y, float z, int updates)
{
    return native_real_sound_play_at_for(se, id, priority, volume, x, y, z,
                                         updates);
}

int sound_play_around(int se, int id, int priority, int volume, float x,
                      float y, float z, float radius, int updates)
{
    return native_real_sound_play_around(se, id, priority, volume, x, y, z,
                                         radius, updates);
}

void sound_stop(int se)
{
    native_real_sound_stop(se);
}

void sound_stop_id(int id)
{
    native_real_sound_stop_id(id);
}

SOUND_ANSWER sound_set_volume(int id, int volume)
{
    ANSWER native_real_sound_set_volume(id, volume);
}

SOUND_ANSWER sound_set_pan(int id, int pan)
{
    ANSWER native_real_sound_set_pan(id, pan);
}

SOUND_ANSWER sound_set_pitch(int id, int pitch)
{
    ANSWER native_real_sound_set_pitch(id, pitch);
}

SOUND_ANSWER sound_mute(void)
{
    ANSWER native_real_sound_mute();
}

SOUND_ANSWER sound_unmute(void)
{
    ANSWER native_real_sound_unmute();
}
