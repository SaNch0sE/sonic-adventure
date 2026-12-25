/* pl_mpeg's two innermost functions again, for sfd.c alone, which includes this
 * after pl_mpeg's own. they give the same pictures to the bit: the tables,
 * the arithmetic and the checks of a broken stream are pl_mpeg's (MIT,
 * Dominic Szablewski). what differs is how they get there: a coefficient's
 * code is looked up 8 bits at a time, and the loops over pixels have sizes
 * and no aliases, so the compiler makes vectors of them */
#ifndef MPEG_H
#define MPEG_H

/* for each 8 bits that may come next, what PLM_VIDEO_DCT_COEFF's tree gives:
 * the bits its code takes and its value, or where the 8 bits leave the tree
 * and the code goes on, 0 bits and the tree's next index */
struct mpeg_code {
    uint16_t value;
    uint16_t bits;
};
static struct mpeg_code mpeg_codes[256];
static int mpeg_codes_made;

static void mpeg_codes_make(void)
{
    for (int next = 0; next < 256; next++) {
        plm_vlc_uint_t at = {0, 0};
        int bits = 0;

        do {
            at = PLM_VIDEO_DCT_COEFF[at.index + (next >> (7 - bits) & 1)];
            bits++;
        } while (at.index > 0 && bits < 8);
        mpeg_codes[next].value =
            at.index > 0 ? (uint16_t)at.index : at.value;
        mpeg_codes[next].bits = at.index > 0 ? 0 : (uint16_t)bits;
    }
    mpeg_codes_made = 1;
}

/* the next coefficient's code */
static inline uint16_t mpeg_code(plm_buffer_t *in)
{
    size_t at = in->bit_index >> 3;

    /* near what has been read of the stream, pl_mpeg's own way, which reads
     * more of it */
    if (at + 2 <= in->length) {
        uint32_t two = (uint32_t)in->bytes[at] << 8 |
                       (at + 1 < in->length ? in->bytes[at + 1] : 0);
        struct mpeg_code code =
            mpeg_codes[two >> (8 - (in->bit_index & 7)) & 0xff];
        plm_vlc_uint_t state;

        if (code.bits) {
            in->bit_index += code.bits;
            return code.value;
        }
        in->bit_index += 8;
        state.index = (int16_t)code.value;
        do {
            state = PLM_VIDEO_DCT_COEFF[state.index + plm_buffer_read(in, 1)];
        } while (state.index > 0);
        return state.value;
    }
    return plm_buffer_read_vlc_uint(in, PLM_VIDEO_DCT_COEFF);
}

/* one pass of plm_video_idct, over the 8 columns of from. its outputs lie
 * turned over, as rows, so that the second pass is the first's again */
static inline void mpeg_idct_pass(const int *restrict from, int *restrict to,
                                  int round, int shift)
{
    int out[64];

    for (int i = 0; i < 8; i++) {
        int b1 = from[4 * 8 + i];
        int b3 = from[2 * 8 + i] + from[6 * 8 + i];
        int b4 = from[5 * 8 + i] - from[3 * 8 + i];
        int tmp1 = from[1 * 8 + i] + from[7 * 8 + i];
        int tmp2 = from[3 * 8 + i] + from[5 * 8 + i];
        int b6 = from[1 * 8 + i] - from[7 * 8 + i];
        int b7 = tmp1 + tmp2;
        int m0 = from[i];
        int x4 = ((b6 * 473 - b4 * 196 + 128) >> 8) - b7;
        int x0 = x4 - (((tmp1 - tmp2) * 362 + 128) >> 8);
        int x1 = m0 - b1;
        int x2 =
            (((from[2 * 8 + i] - from[6 * 8 + i]) * 362 + 128) >> 8) - b3;
        int x3 = m0 + b1;
        int y3 = x1 + x2;
        int y4 = x3 + b3;
        int y5 = x1 - x2;
        int y6 = x3 - b3;
        int y7 = -x0 - ((b4 * 473 + b6 * 196 + 128) >> 8);

        out[0 * 8 + i] = (b7 + y4 + round) >> shift;
        out[1 * 8 + i] = (x4 + y3 + round) >> shift;
        out[2 * 8 + i] = (y5 - x0 + round) >> shift;
        out[3 * 8 + i] = (y6 - y7 + round) >> shift;
        out[4 * 8 + i] = (y6 + y7 + round) >> shift;
        out[5 * 8 + i] = (x0 + y5 + round) >> shift;
        out[6 * 8 + i] = (y3 - x4 + round) >> shift;
        out[7 * 8 + i] = (y4 - b7 + round) >> shift;
    }
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            to[8 * y + x] = out[8 * x + y];
        }
    }
}

static inline int mpeg_clamp(int n)
{
    return n > 255 ? 255 : n < 0 ? 0 : n;
}

/* a macroblock's part of one plane, size pixels square, from the picture s:
 * as plm_video_process_macroblock. where both is set, it is averaged with
 * what d holds */
static inline __attribute__((always_inline)) void
mpeg_square(const uint8_t *restrict s, uint8_t *restrict d, int width, int size,
            int kind)
{
    for (int y = 0; y < size; y++, s += width, d += width) {
        const uint8_t *restrict under = s + width;

        for (int x = 0; x < size; x++) {
            int p;

            switch (kind & 3) {
            case 0:
                p = s[x];
                break;
            case 1:
                p = (s[x] + under[x] + 1) >> 1;
                break;
            case 2:
                p = (s[x] + s[x + 1] + 1) >> 1;
                break;
            default:
                p = (s[x] + s[x + 1] + under[x] + under[x + 1] + 2) >> 2;
                break;
            }
            d[x] = (uint8_t)(kind & 4 ? (d[x] + p + 1) >> 1 : p);
        }
    }
}

static void mpeg_predict(plm_video_t *self, uint8_t *s, uint8_t *d,
                         int motion_h, int motion_v, int size, int both)
{
    int width = self->mb_width * size;
    unsigned int from =
        (unsigned int)((self->mb_row * size + (motion_v >> 1)) * width +
                       self->mb_col * size + (motion_h >> 1));
    unsigned int to =
        (unsigned int)((self->mb_row * width + self->mb_col) * size);
    unsigned int most = (unsigned int)(
        width * (self->mb_height * size - size + 1) - size);
    int kind = (both ? 4 : 0) | (motion_h & 1) << 1 | (motion_v & 1);

    if (from > most || to > most) {
        return; /* a broken stream */
    }
    s += from;
    d += to;
    /* a loop of its own for each size and kind */
#define MPEG_KIND(k) \
    case k: \
        if (size == 16) { \
            mpeg_square(s, d, width, 16, k); \
        } else { \
            mpeg_square(s, d, width, 8, k); \
        } \
        break
    switch (kind) {
        MPEG_KIND(0);
        MPEG_KIND(1);
        MPEG_KIND(2);
        MPEG_KIND(3);
        MPEG_KIND(4);
        MPEG_KIND(5);
        MPEG_KIND(6);
        MPEG_KIND(7);
    }
#undef MPEG_KIND
}

/* a block's coefficients from the stream, its pixels from those, and those
 * into the picture: as plm_video_decode_block */
static void mpeg_block(plm_video_t *self, int block)
{
    plm_buffer_t *in = self->buffer;
    int *s = self->block_data;
    const uint8_t *quant = self->non_intra_quant_matrix;
    int intra = self->macroblock_intra, scale = self->quantizer_scale;
    int n = 0, level;
    int width = block < 4 ? self->luma_width : self->chroma_width;
    uint8_t *restrict d;

    if (!mpeg_codes_made) {
        mpeg_codes_make();
    }
    if (intra) {
        int plane = block > 3 ? block - 3 : 0;
        int size = plm_buffer_read_vlc(in, PLM_VIDEO_DCT_SIZE[plane]);

        s[0] = self->dc_predictor[plane];
        if (size > 0) {
            int more = plm_buffer_read(in, size);

            s[0] += more & 1 << (size - 1) ? more
                                           : (-(1 << size) | (more + 1));
        }
        self->dc_predictor[plane] = s[0];
        s[0] = (int)((unsigned int)s[0] << (3 + 5));
        quant = self->intra_quant_matrix;
        n = 1;
    }
    for (;;) {
        uint16_t code = mpeg_code(in);
        int at;

        if (code == 0x0001 && n > 0 && plm_buffer_read(in, 1) == 0) {
            break;
        }
        if (code == 0xffff) {
            n += plm_buffer_read(in, 6);
            level = plm_buffer_read(in, 8);
            if (level == 0) {
                level = plm_buffer_read(in, 8);
            } else if (level == 128) {
                level = plm_buffer_read(in, 8) - 256;
            } else if (level > 128) {
                level -= 256;
            }
        } else {
            n += code >> 8;
            level = code & 0xff;
            if (plm_buffer_read(in, 1)) {
                level = -level;
            }
        }
        if (n >= 64) {
            return; /* a broken stream */
        }
        at = PLM_VIDEO_ZIG_ZAG[n++];
        level *= 2;
        if (!intra) {
            level += level < 0 ? -1 : 1;
        }
        level = (level * scale * quant[at]) >> 4;
        if ((level & 1) == 0) {
            level -= level > 0 ? 1 : -1;
        }
        level = level > 2047 ? 2047 : level < -2048 ? -2048 : level;
        s[at] = level * PLM_VIDEO_PREMULTIPLIER_MATRIX[at];
    }

    if (block < 4) {
        d = self->frame_current.y.data +
            ((self->mb_row * width + self->mb_col) << 4) +
            (block & 1 ? 8 : 0) + (block & 2 ? width << 3 : 0);
    } else {
        d = (block == 4 ? self->frame_current.cb : self->frame_current.cr).data +
            ((self->mb_row * self->luma_width) << 2) + (self->mb_col << 3);
    }
    if (n == 1) {
        int value = (s[0] + 128) >> 8;

        for (int y = 0; y < 8; y++, d += width) {
            for (int x = 0; x < 8; x++) {
                d[x] = (uint8_t)mpeg_clamp((intra ? 0 : d[x]) + value);
            }
        }
        s[0] = 0;
        return;
    }
    {
        int half[64], out[64];

        mpeg_idct_pass(s, half, 0, 0);
        mpeg_idct_pass(half, out, 128, 8);
        for (int y = 0; y < 8; y++, d += width) {
            const int *restrict row = out + 8 * y;

            if (intra) {
                for (int x = 0; x < 8; x++) {
                    d[x] = (uint8_t)mpeg_clamp(row[x]);
                }
            } else {
                for (int x = 0; x < 8; x++) {
                    d[x] = (uint8_t)mpeg_clamp(d[x] + row[x]);
                }
            }
        }
    }
    memset(self->block_data, 0, sizeof self->block_data);
}

#endif
