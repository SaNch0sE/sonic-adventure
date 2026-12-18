/* sfd.c, a movie read from its file a piece at a time: its sound's bytes
 * gathered whole, its pictures counted, then decoded as they're asked for.
 * engine/tests/data/clip.mpg is the test's own, a second of ffmpeg's test
 * pattern, 64 by 48 at 30 a second, its sound MP2 where an SFD's is ADX: 30
 * pictures. the test reads it whole into memory too, as movie.c did, and
 * holds sfd.c to what that reading finds, and to all 30 pictures, ffprobe's
 * count */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sfd.h"

#define CLIP "engine/tests/data/clip.mpg"
#define PICTURES 30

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

/* a picture's sum, by its luma */
static unsigned long sum(const plm_frame_t *frame)
{
    unsigned long total = 0;

    for (unsigned int i = 0; i < frame->y.width * frame->y.height; i++) {
        total = total * 31 + frame->y.data[i];
    }
    return total;
}

int main(void)
{
    long size;
    unsigned char *bytes = whole(&size);
    unsigned char *audio = malloc((size_t)size);
    size_t audio_bytes = 0;
    unsigned long sums[PICTURES + 4];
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
    if (s.pictures != PICTURES) {
        fprintf(stderr, "sfd: %d pictures counted\n", s.pictures);
        return 2;
    }
    if (s.rate != 30.0) {
        fprintf(stderr, "sfd: %g pictures a second\n", s.rate);
        return 3;
    }
    if (s.sound_bytes != audio_bytes ||
        memcmp(s.sound, audio, audio_bytes) != 0) {
        fprintf(stderr, "sfd: %zu sound bytes, of %zu\n", s.sound_bytes,
                audio_bytes);
        return 4;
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
        if (!sfd_open(&s, copy[0], copy[1]) || s.pictures != PICTURES) {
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
    free(audio);
    free(bytes);
    return 0;
}
