/* A song as the original game plays it: ibxm (the original's src/support/ibxm.c, the replayer
 * its mixer uses for both MODs and S3Ms, without interpolation as there), rendered to a WAV, as
 * the reference for the Next's music.
 *
 * Build against a Candy Crisis checkout's copy of ibxm (not kept here):
 *   cc -O2 -I CHECKOUT/src/support tools/ibxm_render.c CHECKOUT/src/support/ibxm.c -o ibxm_render
 * Usage: ibxm_render SONG OUT.wav [SECONDS] [RATE] */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "ibxm.h"

static void put32(FILE *f, uint32_t v)
{
    fputc(v & 255, f), fputc(v >> 8 & 255, f), fputc(v >> 16 & 255, f), fputc(v >> 24, f);
}

static void put16(FILE *f, uint16_t v)
{
    fputc(v & 255, f), fputc(v >> 8, f);
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: ibxm_render SONG OUT.wav [SECONDS] [RATE]\n");
        return 2;
    }
    int seconds = argc > 3 ? atoi(argv[3]) : 0;
    int rate = argc > 4 ? atoi(argv[4]) : 44100;
    FILE *in = fopen(argv[1], "rb");
    if (!in) {
        perror(argv[1]);
        return 1;
    }
    fseek(in, 0, SEEK_END);
    struct data data;
    data.length = (int)ftell(in);
    data.buffer = malloc(data.length);
    fseek(in, 0, SEEK_SET);
    if (fread(data.buffer, 1, data.length, in) != (size_t)data.length)
        return 1;
    fclose(in);
    char message[64];
    struct module *module = module_load(&data, message);
    if (!module) {
        fprintf(stderr, "%s: %s\n", argv[1], message);
        return 1;
    }
    struct replay *replay = new_replay(module, rate, 0);
    long frames = seconds ? (long)seconds * rate : replay_calculate_duration(replay, 100);
    fprintf(stderr, "%s: \"%s\", %.1f seconds\n", argv[1], module->name, (double)frames / rate);
    int *mix = malloc(calculate_mix_buf_len(rate, 100) * sizeof(int));
    FILE *out = fopen(argv[2], "wb");
    fputs("RIFF", out), put32(out, 36 + frames * 4), fputs("WAVEfmt ", out);
    put32(out, 16), put16(out, 1), put16(out, 2), put32(out, rate), put32(out, rate * 4);
    put16(out, 4), put16(out, 16), fputs("data", out), put32(out, frames * 4);
    long done = 0;
    while (done < frames) {
        int n = replay_get_audio(replay, mix, 0, 100);
        for (int i = 0; i < n && done < frames; i++, done++)
            for (int c = 0; c < 2; c++) {
                int v = mix[i * 2 + c];
                put16(out, (uint16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v));
            }
    }
    fclose(out);
    return 0;
}
