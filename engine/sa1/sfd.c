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
#include "spare.h"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#define PL_MPEG_IMPLEMENTATION
#include "pl_mpeg.h"
#pragma clang diagnostic pop

/* the sound's thread's nap where it has read what was asked */
#define SOUND_NAP_US 2000

static size_t sound_load(const size_t *at)
{
    return __atomic_load_n(at, __ATOMIC_ACQUIRE);
}

/* read the first reading's sound packets into the pieces, as far as asked */
static void sound_run(void *arg)
{
    struct sfd *s = arg;
    plm_packet_t *packet;
    size_t got = 0;

    while (!__atomic_load_n(&s->sound_stop, __ATOMIC_ACQUIRE)) {
        if (got >= sound_load(&s->sound_want)) {
            native_nap_us(SOUND_NAP_US);
            continue;
        }
        if (!(packet = plm_demux_decode(s->sound_demux))) {
            break;
        }
        if (packet->type != PLM_DEMUX_PACKET_AUDIO_1) {
            continue;
        }
        for (size_t done = 0; done < packet->length;) {
            size_t piece = got / SFD_SOUND_PIECE, within = got % SFD_SOUND_PIECE;
            size_t part = SFD_SOUND_PIECE - within;

            if (piece >= SFD_SOUND_PIECES ||
                (!s->pieces[piece] &&
                 !(s->pieces[piece] = malloc(SFD_SOUND_PIECE)))) {
                __atomic_store_n(&s->sound_ended, 1, __ATOMIC_RELEASE);
                return;
            }
            if (part > packet->length - done) {
                part = packet->length - done;
            }
            memcpy(s->pieces[piece] + within, packet->data + done, part);
            done += part;
            got += part;
        }
        __atomic_store_n(&s->sound_got, got, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&s->sound_ended, 1, __ATOMIC_RELEASE);
}

size_t sfd_sound_got(struct sfd *s)
{
    return sound_load(&s->sound_got);
}

int sfd_sound_ended(struct sfd *s)
{
    return __atomic_load_n(&s->sound_ended, __ATOMIC_ACQUIRE);
}

size_t sfd_sound_copy(struct sfd *s, size_t at, void *to, size_t size)
{
    size_t got = sfd_sound_got(s), done = 0;
    unsigned char *out = to;

    if (at >= got) {
        return 0;
    }
    if (size > got - at) {
        size = got - at;
    }
    while (done < size) {
        size_t piece = (at + done) / SFD_SOUND_PIECE;
        size_t within = (at + done) % SFD_SOUND_PIECE;
        size_t part = SFD_SOUND_PIECE - within;

        if (part > size - done) {
            part = size - done;
        }
        memcpy(out + done, s->pieces[piece] + within, part);
        done += part;
    }
    return done;
}

void sfd_sound_want(struct sfd *s, size_t bytes)
{
    __atomic_store_n(&s->sound_want, bytes, __ATOMIC_RELEASE);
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
    in = plm_buffer_create_with_file(scan, 1);
    s->sound_demux = in ? plm_demux_create(in, 1) : NULL;
    if (!s->sound_demux) {
        if (in) {
            plm_buffer_destroy(in);
        } else {
            fclose(scan);
        }
        fclose(play);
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
    if (!(s->rate > 0)) {
        sfd_close(s);
        return 0;
    }
    s->sound_want = SFD_SOUND_FIRST;
    if (!(s->sound_thread = native_spare_start("movie sound", sound_run, s))) {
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
    if (s->sound_thread) {
        __atomic_store_n(&s->sound_stop, 1, __ATOMIC_RELEASE);
        native_spare_join(s->sound_thread);
    }
    if (s->sound_demux) {
        plm_demux_destroy(s->sound_demux);
    }
    for (int i = 0; i < SFD_SOUND_PIECES; i++) {
        free(s->pieces[i]);
    }
    if (s->video) {
        plm_video_destroy(s->video);
    }
    if (s->stream) {
        plm_buffer_destroy(s->stream);
    }
    if (s->demux) {
        plm_demux_destroy(s->demux);
    }
    memset(s, 0, sizeof *s);
}

/* ---- the pictures decoded ahead ---- */

/* the decoder's nap where the ring is full */
#define AHEAD_NAP_US 2000

static unsigned int ahead_load(const unsigned int *at)
{
    return __atomic_load_n(at, __ATOMIC_ACQUIRE);
}

/* frame as YUV422 texels, its U and V rows each serving two of its rows */
static void interleave(const plm_frame_t *frame, uint16_t *out)
{
    unsigned int w = frame->width;

    for (unsigned int y = 0; y < frame->height; y++, out += w) {
        const uint8_t *luma = frame->y.data + y * frame->y.width;
        const uint8_t *u = frame->cb.data + (y / 2) * frame->cb.width;
        const uint8_t *v = frame->cr.data + (y / 2) * frame->cr.width;

        for (unsigned int x = 0; x < w; x += 2) {
            out[x] = (uint16_t)(u[x / 2] | luma[x] << 8);
            out[x + 1] = (uint16_t)(v[x / 2] | luma[x + 1] << 8);
        }
    }
}

static void ahead_run(void *arg)
{
    struct sfd_ahead *a = arg;
    int number = 0;
    plm_frame_t *frame;

    while (!__atomic_load_n(&a->stop, __ATOMIC_ACQUIRE)) {
        unsigned int made = a->made;

        if (made - ahead_load(&a->taken) >= SFD_AHEAD) {
            native_nap_us(AHEAD_NAP_US);
            continue;
        }
        if (!(frame = sfd_picture(a->sfd))) {
            break;
        }
        if (frame->width == a->width && frame->height == a->height) {
            interleave(frame, a->texels[made % SFD_AHEAD]);
        }
        a->numbers[made % SFD_AHEAD] = number++;
        __atomic_store_n(&a->made, made + 1, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&a->ended, 1, __ATOMIC_RELEASE);
}

int sfd_ahead_start(struct sfd_ahead *a, struct sfd *s)
{
    memset(a, 0, sizeof *a);
    a->sfd = s;
    a->width = (unsigned int)plm_video_get_width(s->video) & ~1U;
    a->height = (unsigned int)plm_video_get_height(s->video);
    for (int i = 0; i < SFD_AHEAD; i++) {
        if (!(a->texels[i] = malloc((size_t)a->width * a->height * 2))) {
            sfd_ahead_stop(a);
            return 0;
        }
    }
    if (!(a->thread = native_spare_start("movie", ahead_run, a))) {
        sfd_ahead_stop(a);
        return 0;
    }
    return 1;
}

const uint16_t *sfd_ahead_take(struct sfd_ahead *a, int number)
{
    unsigned int made = ahead_load(&a->made);

    while (a->taken != made && a->numbers[a->taken % SFD_AHEAD] < number) {
        __atomic_store_n(&a->taken, a->taken + 1, __ATOMIC_RELEASE);
    }
    if (a->taken != made && a->numbers[a->taken % SFD_AHEAD] == number) {
        return a->texels[a->taken % SFD_AHEAD];
    }
    return NULL;
}

int sfd_ahead_ended(struct sfd_ahead *a)
{
    return __atomic_load_n(&a->ended, __ATOMIC_ACQUIRE) &&
           a->taken == ahead_load(&a->made);
}

void sfd_ahead_stop(struct sfd_ahead *a)
{
    if (a->thread) {
        __atomic_store_n(&a->stop, 1, __ATOMIC_RELEASE);
        native_spare_join(a->thread);
    }
    for (int i = 0; i < SFD_AHEAD; i++) {
        free(a->texels[i]);
    }
    memset(a, 0, sizeof *a);
}
