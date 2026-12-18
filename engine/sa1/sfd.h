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

#endif
