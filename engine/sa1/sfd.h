/* a movie, an SFD, read from its file a piece at a time. a thread of its own
 * reads the file once through for its sound's bytes, as far ahead as
 * sfd_sound_want asks, so the movie starts before the whole file is read.
 * pl_mpeg's video decoder decodes the pictures from a second reading of the
 * file as sfd_picture asks for each.
 * pl_mpeg's plm_t would find no video in an SFD, whose system header it reads
 * as naming none, so sfd.c feeds the decoder itself. neither
 * holds more of the file than a piece of PLM_BUFFER_DEFAULT_SIZE */
#ifndef SFD_H
#define SFD_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "pl_mpeg.h"

/* the sound's bytes lie in pieces, which stay where they are as more come:
 * 32 MB at most, past a movie's ADX at 44.1 kHz in stereo for 8 minutes */
#define SFD_SOUND_PIECE (64 * 1024)
#define SFD_SOUND_PIECES 512
/* the sound's thread reads this far before the caller asks for more */
#define SFD_SOUND_FIRST (256 * 1024)

struct sfd {
    /* the second reading: its packets, and the video stream they fill, a
     * piece at a time, for the decoder */
    plm_demux_t *demux;
    plm_buffer_t *stream;
    plm_video_t *video;
    double rate; /* pictures a second */
    /* the first reading, on the sound's thread, and the sound packets'
     * bytes it has read, in order, in pieces of SFD_SOUND_PIECE. got and
     * ended are the thread's to write, want and stop the caller's */
    plm_demux_t *sound_demux;
    unsigned char *pieces[SFD_SOUND_PIECES];
    size_t sound_got, sound_want;
    int sound_ended, sound_stop;
    void *sound_thread;
};

/* open the movie of scan and play, two readings of one file, each from its
 * start. it takes both, and closes them when done or where it fails. it
 * returns 0 where either is null, the file holds no pictures or rate, or the
 * sound's thread doesn't start */
int sfd_open(struct sfd *s, FILE *scan, FILE *play);
/* the sound's bytes come so far, and whether they're all come: the file's
 * end, or a piece's memory failing, ends them */
size_t sfd_sound_got(struct sfd *s);
int sfd_sound_ended(struct sfd *s);
/* copy size of the sound's bytes from at, of those come. it returns the
 * bytes copied */
size_t sfd_sound_copy(struct sfd *s, size_t at, void *to, size_t size);
/* let the sound's thread read until bytes have come. past them it rests */
void sfd_sound_want(struct sfd *s, size_t bytes);
/* the next picture, or null after the last. it lasts until the next call */
plm_frame_t *sfd_picture(struct sfd *s);
void sfd_close(struct sfd *s);

/* the pictures decoded ahead, on a spare thread (spare.h), into a ring of
 * SFD_AHEAD. each lies as YUV422 texels, as the PowerVR's converter takes
 * them: a U, then a V, under each luma, each U and V serving two rows. one
 * thread takes, the decoder's gives, and neither waits on the other */
#define SFD_AHEAD 4
struct sfd_ahead {
    struct sfd *sfd;
    void *thread;
    unsigned int width, height;
    uint16_t *texels[SFD_AHEAD];
    int numbers[SFD_AHEAD];
    unsigned int made, taken; /* counts, each written by one thread */
    int stop, ended;
    uint64_t spent; /* ns decoding, the thread's waits for its core among them */
};

/* start decoding s ahead. 0 where the ring's memory or the thread fails */
int sfd_ahead_start(struct sfd_ahead *a, struct sfd *s);
/* picture number's texels, or null where it isn't decoded yet or lies past
 * the last. the pictures before it are let go, and it lasts until the next
 * take. numbers asked for never go down */
const uint16_t *sfd_ahead_take(struct sfd_ahead *a, int number);
/* whether the decoder has given its last picture and all are taken */
int sfd_ahead_ended(struct sfd_ahead *a);
/* stop the decoder and let the ring go. s stays open */
void sfd_ahead_stop(struct sfd_ahead *a);

#endif
