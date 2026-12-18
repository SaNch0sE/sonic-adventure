/* the sound, mixed on core 2 by engine/pc/sound.cpp and played as it is made */
#ifndef VITA_AUDIO_H
#define VITA_AUDIO_H
#ifdef __cplusplus
extern "C" {
#endif
/* start the mixer, with the game's echo or without, whose sound also goes to the WAV file wav unless it is empty. it returns 0 where it can't */
int audio_open(const char *wav, int echo);
/* each command the game sends, with its vsync, kept in path; audio_log_flush writes what is held */
void audio_log_open(const char *path);
void audio_log_flush(void);
/* the dolphin trigger's load, as Sonic standing in it gives: bank 1's program 8 started on the next of 30 channels */
void audio_dolphin_tick(void);
/* stop, and say what it cost */
void audio_close(void);
#ifdef __cplusplus
}
#endif
#endif
