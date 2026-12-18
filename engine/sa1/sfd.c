/* a movie, an SFD, read from its file a piece at a time: see sfd.h. the
 * whole file in memory, as movie.c read it, takes more than the Vita's heap
 * for the opening (47 MB, twice over), and pl_mpeg's buffer for appending
 * moves the rest of the stream to its front after each picture */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the pieces each reading takes of the file, set before pl_mpeg.h sets its
 * own */
#define PLM_BUFFER_DEFAULT_SIZE (64 * 1024)
#include "sfd.h"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#define PL_MPEG_IMPLEMENTATION
#include "pl_mpeg.h"
#pragma clang diagnostic pop

/* the sound's first room; it doubles as it fills */
#define SOUND_ROOM (1 << 20)

/* read the file once through: keep the sound packets' bytes, and count the
 * pictures by their start code, 0 0 1 0, which may span two packets */
static int scan_file(struct sfd *s, FILE *scan)
{
    plm_buffer_t *in = plm_buffer_create_with_file(scan, 1);
    plm_demux_t *demux = in ? plm_demux_create(in, 1) : NULL;
    plm_packet_t *packet;
    size_t room = SOUND_ROOM;
    unsigned int last = 0xffffffffU; /* the last bytes of video, newest low */

    if (!demux) {
        if (in) {
            plm_buffer_destroy(in);
        } else {
            fclose(scan);
        }
        return 0;
    }
    s->sound = malloc(room);
    while (s->sound && (packet = plm_demux_decode(demux))) {
        if (packet->type == PLM_DEMUX_PACKET_VIDEO_1) {
            for (size_t i = 0; i < packet->length; i++) {
                last = last << 8 | packet->data[i];
                s->pictures += last == 0x00000100U;
            }
        } else if (packet->type == PLM_DEMUX_PACKET_AUDIO_1) {
            if (s->sound_bytes + packet->length > room) {
                unsigned char *grown;

                room = 2 * (s->sound_bytes + packet->length);
                grown = realloc(s->sound, room);
                if (!grown) {
                    free(s->sound);
                    s->sound = NULL;
                    break;
                }
                s->sound = grown;
            }
            memcpy(s->sound + s->sound_bytes, packet->data, packet->length);
            s->sound_bytes += packet->length;
        }
    }
    plm_demux_destroy(demux);
    return s->sound != NULL;
}

/* the video stream's load: the next video packet of the second reading, or
 * the stream's end */
static void load_video(plm_buffer_t *stream, void *user)
{
    struct sfd *s = user;
    plm_packet_t *packet;

    while ((packet = plm_demux_decode(s->demux))) {
        if (packet->type == PLM_DEMUX_PACKET_VIDEO_1) {
            plm_buffer_write(stream, packet->data, packet->length);
            return;
        }
    }
    plm_buffer_signal_end(stream);
}

int sfd_open(struct sfd *s, FILE *scan, FILE *play)
{
    plm_buffer_t *in;

    memset(s, 0, sizeof *s);
    if (!scan || !play) {
        if (scan) {
            fclose(scan);
        }
        if (play) {
            fclose(play);
        }
        return 0;
    }
    if (!scan_file(s, scan)) {
        fclose(play);
        sfd_close(s);
        return 0;
    }
    in = plm_buffer_create_with_file(play, 1);
    s->demux = in ? plm_demux_create(in, 1) : NULL;
    if (!s->demux) {
        if (in) {
            plm_buffer_destroy(in);
        } else {
            fclose(play);
        }
        sfd_close(s);
        return 0;
    }
    s->stream = plm_buffer_create_with_capacity(PLM_BUFFER_DEFAULT_SIZE);
    if (s->stream) {
        plm_buffer_set_load_callback(s->stream, load_video, s);
        s->video = plm_video_create_with_buffer(s->stream, 0);
    }
    if (!s->video) {
        sfd_close(s);
        return 0;
    }
    s->rate = plm_video_get_framerate(s->video);
    if (!(s->rate > 0) || s->pictures == 0) {
        sfd_close(s);
        return 0;
    }
    return 1;
}

/* pl_mpeg holds back each reference picture until the next comes. at the
 * stream's end it gives the last only where the last decoded was a reference
 * picture: after B pictures, as in a stream whose order ends on them, it
 * drops it. this gives it, once */
plm_frame_t *sfd_picture(struct sfd *s)
{
    plm_frame_t *frame;
    plm_video_t *video = s->video;

    if (!video) {
        return NULL;
    }
    frame = plm_video_decode(video);
    if (!frame && video->has_reference_frame && !video->assume_no_b_frames &&
        plm_buffer_has_ended(video->buffer)) {
        video->has_reference_frame = FALSE;
        frame = &video->frame_backward;
        frame->time = video->time;
    }
    return frame;
}

void sfd_close(struct sfd *s)
{
    if (s->video) {
        plm_video_destroy(s->video);
    }
    if (s->stream) {
        plm_buffer_destroy(s->stream);
    }
    if (s->demux) {
        plm_demux_destroy(s->demux);
    }
    free(s->sound);
    memset(s, 0, sizeof *s);
}
