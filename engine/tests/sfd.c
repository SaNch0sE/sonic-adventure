/* sfd.c, a movie read from its file a piece at a time: its sound's bytes
 * read on a thread of their own, as far ahead as asked, and its pictures
 * decoded as they're asked for.
 * engine/tests/data/clip.mpg is the test's own, a second of ffmpeg's test
 * pattern, 64 by 48 at 30 a second, its sound MP2 where an SFD's is ADX: 30
 * pictures. the test reads it whole into memory too, as movie.c did, and
 * holds sfd.c to what that reading finds, and to all 30 pictures, ffprobe's
 * count. sfd.c decodes with its own forms of pl_mpeg's inner functions, in
 * mpeg.h, so the pictures' bytes are also held to CLIP_HASH, which pl_mpeg
 * as it comes gives */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sfd.h"
#include "spare.h"

#define CLIP "engine/tests/data/clip.mpg"
#define PICTURES 30
#define CLIP_HASH 0x09e11f80U

static unsigned char *whole(long *size)
{
    FILE *f = fopen(CLIP, "rb");
    unsigned char *bytes;

    if (!f || fseek(f, 0, SEEK_END) != 0 || (*size = ftell(f)) <= 0 ||
        fseek(f, 0, SEEK_SET) != 0 || !(bytes = malloc((size_t)*size)) ||
        fread(bytes, 1, (size_t)*size, f) != (size_t)*size) {
        fprintf(stderr, "sfd: can't read %s\n", CLIP);
        exit(99);
    }
    fclose(f);
    return bytes;
}

/* a picture's bytes, all three planes, into an FNV-1a hash */
static uint32_t hashed(uint32_t hash, const plm_frame_t *frame)
{
    const plm_plane_t *planes[3] = {&frame->y, &frame->cb, &frame->cr};

    for (int p = 0; p < 3; p++) {
        for (unsigned int i = 0; i < planes[p]->width * planes[p]->height; i++) {
            hash = (hash ^ planes[p]->data[i]) * 16777619U;
        }
    }
    return hash;
}

/* a picture's sum, by its luma */
static unsigned long sum(const plm_frame_t *frame)
{
    unsigned long total = 0;

    for (unsigned int i = 0; i < frame->y.width * frame->y.height; i++) {
        total = total * 31 + frame->y.data[i];
    }
    return total;
}

/* a picture's sum as YUV422 texels, as the PowerVR's converter takes them:
 * each word a U, then a V, under its luma, each U and V serving two rows */
static unsigned long texel_sum(const plm_frame_t *frame)
{
    unsigned long total = 0;

    for (unsigned int y = 0; y < frame->height; y++) {
        for (unsigned int x = 0; x < frame->width; x++) {
            const plm_plane_t *chroma = x & 1 ? &frame->cr : &frame->cb;
            unsigned int c = chroma->data[(y / 2) * chroma->width + x / 2];

            total = total * 31 + (c | frame->y.data[y * frame->y.width + x] << 8);
        }
    }
    return total;
}

static unsigned long ahead_sum(const uint16_t *texels, unsigned int w,
                               unsigned int h)
{
    unsigned long total = 0;

    for (unsigned int i = 0; i < w * h; i++) {
        total = total * 31 + texels[i];
    }
    return total;
}

/* take picture number from the decoder ahead, waiting up to 5 s; null where
 * none comes */
static const uint16_t *taken(struct sfd_ahead *a, int number)
{
    const uint16_t *texels;

    for (int i = 0; i < 5000; i++) {
        if ((texels = sfd_ahead_take(a, number)) || sfd_ahead_ended(a)) {
            return texels;
        }
        native_nap_us(1000);
    }
    return NULL;
}

/* the decoder ahead gives each picture asked for, every step-th, as the
 * reading in memory does. 0 where it does */
static int ahead(const unsigned long *texel_sums, int step, int stop_at)
{
    struct sfd s;
    struct sfd_ahead a;

    if (!sfd_open(&s, fopen(CLIP, "rb"), fopen(CLIP, "rb")) ||
        !sfd_ahead_start(&a, &s)) {
        return 1;
    }
    for (int n = 0; n < PICTURES && n < stop_at; n += step) {
        const uint16_t *texels = taken(&a, n);

        if (!texels || ahead_sum(texels, a.width, a.height) != texel_sums[n]) {
            fprintf(stderr, "sfd: ahead, picture %d %s\n", n,
                    texels ? "differs" : "never came");
            sfd_ahead_stop(&a);
            sfd_close(&s);
            return 1;
        }
    }
    if (stop_at >= PICTURES && (taken(&a, PICTURES) || !sfd_ahead_ended(&a))) {
        fprintf(stderr, "sfd: ahead, a picture past the last\n");
        sfd_ahead_stop(&a);
        sfd_close(&s);
        return 1;
    }
    sfd_ahead_stop(&a);
    sfd_close(&s);
    return 0;
}

int main(void)
{
    long size;
    unsigned char *bytes = whole(&size);
    unsigned char *audio = malloc((size_t)size);
    size_t audio_bytes = 0;
    unsigned long sums[PICTURES + 4], texel_sums[PICTURES + 4];
    int pictures = 0, got = 0;
    struct sfd s;
    plm_frame_t *frame;

    /* the reading in memory: the sound packets' bytes, and each picture */
    {
        plm_buffer_t *in = plm_buffer_create_with_memory(bytes, (size_t)size, 0);
        plm_demux_t *demux = plm_demux_create(in, 1);
        plm_packet_t *packet;

        while ((packet = plm_demux_decode(demux))) {
            if (packet->type == PLM_DEMUX_PACKET_AUDIO_1) {
                memcpy(audio + audio_bytes, packet->data, packet->length);
                audio_bytes += packet->length;
            }
        }
        plm_demux_destroy(demux);
    }
    {
        plm_t *plm = plm_create_with_memory(bytes, (size_t)size, 0);

        plm_set_audio_enabled(plm, 0);
        while (pictures < PICTURES + 4 && (frame = plm_decode_video(plm))) {
            texel_sums[pictures] = texel_sum(frame);
            sums[pictures++] = sum(frame);
        }
        plm_destroy(plm);
    }
    /* the whole file in memory loses the last picture or two: at the end of
     * its stream pl_mpeg finds no start code past the last */
    if (pictures < PICTURES - 2 || pictures > PICTURES) {
        fprintf(stderr, "sfd: the clip decodes to %d pictures in memory\n",
                pictures);
        return 98;
    }

    if (!sfd_open(&s, fopen(CLIP, "rb"), fopen(CLIP, "rb"))) {
        return 1;
    }
    if (s.rate != 30.0) {
        fprintf(stderr, "sfd: %g pictures a second\n", s.rate);
        return 3;
    }
    /* the sound comes while the pictures are decoded: each piece, as it
     * comes, is the reading in memory's */
    {
        unsigned char *piece = malloc(audio_bytes + 1);
        size_t at = 0;

        sfd_sound_want(&s, SIZE_MAX);
        while (!sfd_sound_ended(&s) || at < sfd_sound_got(&s)) {
            size_t to = sfd_sound_got(&s);

            if (to > audio_bytes ||
                sfd_sound_copy(&s, at, piece, to - at) != to - at ||
                memcmp(piece, audio + at, to - at) != 0) {
                fprintf(stderr, "sfd: the sound from %zu to %zu differs\n", at,
                        to);
                return 4;
            }
            at = to;
            if ((frame = sfd_picture(&s))) {
                if (got >= PICTURES ||
                    (got < pictures && sum(frame) != sums[got])) {
                    fprintf(stderr, "sfd: picture %d differs\n", got);
                    return 5;
                }
                got++;
            }
        }
        free(piece);
        if (at != audio_bytes) {
            fprintf(stderr, "sfd: %zu sound bytes, of %zu\n", at, audio_bytes);
            return 4;
        }
    }
    while ((frame = sfd_picture(&s))) {
        if (got >= PICTURES || (got < pictures && sum(frame) != sums[got])) {
            fprintf(stderr, "sfd: picture %d differs\n", got);
            return 5;
        }
        got++;
    }
    if (got != PICTURES) {
        fprintf(stderr, "sfd: %d pictures decoded\n", got);
        return 6;
    }
    sfd_close(&s);

    /* the pictures are pl_mpeg's own to the byte */
    {
        uint32_t hash = 2166136261U;

        if (!sfd_open(&s, fopen(CLIP, "rb"), fopen(CLIP, "rb"))) {
            return 1;
        }
        while ((frame = sfd_picture(&s))) {
            hash = hashed(hash, frame);
        }
        sfd_close(&s);
        if (hash != CLIP_HASH) {
            fprintf(stderr, "sfd: the pictures hash to %08x\n", (unsigned)hash);
            return 9;
        }
    }

    /* asked for a little, the sound's thread reads a packet past it and
     * rests: a movie's sound stays a few seconds ahead of its use */
    if (!sfd_open(&s, fopen(CLIP, "rb"), fopen(CLIP, "rb"))) {
        return 1;
    }
    sfd_sound_want(&s, 100);
    native_nap_us(50000);
    if (sfd_sound_got(&s) < 100 || sfd_sound_got(&s) >= audio_bytes ||
        sfd_sound_ended(&s)) {
        fprintf(stderr, "sfd: asked for 100 sound bytes, %zu came\n",
                sfd_sound_got(&s));
        return 2;
    }
    sfd_close(&s);

    /* a file that isn't there, or holds no movie, opens nothing */
    if (sfd_open(&s, NULL, NULL) ||
        sfd_open(&s, fopen("engine/tests/sfd.c", "rb"),
                 fopen("engine/tests/sfd.c", "rb"))) {
        fprintf(stderr, "sfd: no movie opened\n");
        return 7;
    }

    /* an SFD's system header names no video stream: its video bound, the low
     * five bits of the header's seventh byte after the length, is 0. the
     * clip with that bound cleared opens all the same */
    {
        FILE *copy[2] = {tmpfile(), tmpfile()};
        long at = -1;

        for (long i = 0; i + 11 < size; i++) {
            if (bytes[i] == 0 && bytes[i + 1] == 0 && bytes[i + 2] == 1 &&
                bytes[i + 3] == 0xbb) {
                at = i;
                break;
            }
        }
        if (at < 0 || !copy[0] || !copy[1]) {
            return 99;
        }
        bytes[at + 10] &= 0xe0;
        for (int i = 0; i < 2; i++) {
            fwrite(bytes, 1, (size_t)size, copy[i]);
            rewind(copy[i]);
        }
        if (!sfd_open(&s, copy[0], copy[1])) {
            fprintf(stderr, "sfd: no video named, no movie\n");
            return 8;
        }
        for (got = 0; sfd_picture(&s); got++) {
        }
        sfd_close(&s);
        if (got != PICTURES) {
            fprintf(stderr, "sfd: no video named, %d pictures\n", got);
            return 8;
        }
    }

    /* the decoder ahead, on a thread of its own: every picture; every third,
     * those between let go; and a stop while it waits on a full ring. the last
     * picture, which the reading in memory loses, is taken from sfd_picture */
    {
        struct sfd last;
        plm_frame_t *final = NULL;

        if (!sfd_open(&last, fopen(CLIP, "rb"), fopen(CLIP, "rb"))) {
            return 1;
        }
        while ((frame = sfd_picture(&last))) {
            final = frame;
        }
        texel_sums[PICTURES - 1] = texel_sum(final);
        sfd_close(&last);
    }
    if (ahead(texel_sums, 1, PICTURES) || ahead(texel_sums, 3, PICTURES) ||
        ahead(texel_sums, 1, 1)) {
        return 9;
    }
    free(audio);
    free(bytes);
    return 0;
}
