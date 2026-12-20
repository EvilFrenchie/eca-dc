/* adpcm: 16-bit mono PCM to the AICA's 4-bit Yamaha ADPCM (two samples a byte, the first in the low
 * nibble), as the AICA decodes it: predictor 0 and step 127 at key-on.
 *     adpcm <in.s16> <out.bin> [pred step]
 * Raw little-endian samples in; an odd count is padded with one 0. [pred step]: the decoder state to
 * start from (to continue an earlier piece: loop bodies, tools/sndpack.py). Prints the state at the
 * end, "pred step", for the next piece. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

static const int diff[16] = { 1, 3, 5, 7, 9, 11, 13, 15, -1, -3, -5, -7, -9, -11, -13, -15 };
static const int scale[16] = { 230, 230, 230, 230, 307, 409, 512, 614, 230, 230, 230, 230, 307, 409, 512, 614 };

int main(int argc, char **argv)
{
    if (argc != 3 && argc != 5) { fprintf(stderr, "usage: adpcm <in.s16> <out.bin> [pred step]\n"); return 2; }
    FILE *in = fopen(argv[1], "rb"), *out = fopen(argv[2], "wb");
    if (!in || !out) { fprintf(stderr, "adpcm: cannot open files\n"); return 1; }
    int pred = argc == 5 ? atoi(argv[3]) : 0, step = argc == 5 ? atoi(argv[4]) : 127, half = -1;
    int16_t s;
    for (;;) {
        int got = fread(&s, 2, 1, in) == 1;
        if (!got) { if (half < 0) break; s = 0; }
        int d = s - pred;
        int n = abs(d) * 4 / step;
        if (n > 7) n = 7;
        if (d < 0) n += 8;
        pred += step * diff[n] / 8;
        if (pred > 32767) pred = 32767;
        if (pred < -32768) pred = -32768;
        step = step * scale[n] >> 8;
        if (step < 127) step = 127;
        if (step > 24576) step = 24576;
        if (half < 0) half = n;
        else { fputc(half | n << 4, out); half = -1; }
        if (!got) break;
    }
    fclose(in);
    fclose(out);
    printf("%d %d\n", pred, step);
    return 0;
}
