/* a movie, an SFD, read from its file a piece at a time. sfd_open reads the
 * file once through, gathering its sound's bytes whole, as ADXT_StartMem
 * takes them, and counting its pictures. pl_mpeg's video decoder then decodes
 * the pictures from a second reading of the file as sfd_picture asks for each.
 * pl_mpeg's plm_t would find no video in an SFD, whose system header it reads
 * as naming none, so sfd.c feeds the decoder itself. neither
 * holds more of the file than a piece of PLM_BUFFER_DEFAULT_SIZE */
#ifndef SFD_H
#define SFD_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "pl_mpeg.h"

struct sfd {
    /* the second reading: its packets, and the video stream they fill, a
     * piece at a time, for the decoder */
    plm_demux_t *demux;
    plm_buffer_t *stream;
    plm_video_t *video;
    unsigned char *sound; /* the sound packets' bytes, in order */
    size_t sound_bytes;
    int pictures;
    double rate; /* pictures a second */
};

/* open the movie of scan and play, two readings of one file, each from its
 * start. it takes both, and closes them when done or where it fails. it
 * returns 0 where either is null, or the file holds no pictures or rate */
int sfd_open(struct sfd *s, FILE *scan, FILE *play);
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
