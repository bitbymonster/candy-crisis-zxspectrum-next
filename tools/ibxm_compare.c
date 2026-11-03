/* Two songs played tick by tick in ibxm (the original game's replayer, included whole from a
 * Candy Crisis checkout), each channel's state compared at every tick: which instrument, the
 * frequency, the amplitude.  For checking tools/mod2s3m.py: a MOD and its S3M should play
 * alike in ibxm, which reads both.  Prints the first differences in the instrument or the
 * amplitude, and counts those and the differences in pitch alone (more than 0.3%: ibxm
 * quantises an S3M's C2Spd to 1/128 semitone, and a MOD's portamentos slide in periods of a
 * slightly different scale); fails on the first.  A note of an empty sample (silent) is
 * ignored.
 *
 * Build: cc -O2 -I CHECKOUT/src/support tools/ibxm_compare.c -o ibxm_compare
 * Usage: ibxm_compare A B [TICKS] */
#include "ibxm.c"

#include <stdio.h>

static struct replay *s_open(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        exit(1);
    }
    fseek(f, 0, SEEK_END);
    struct data *d = calloc(1, sizeof(*d));
    d->length = (int)ftell(f);
    d->buffer = malloc(d->length);
    fseek(f, 0, SEEK_SET);
    if (fread(d->buffer, 1, d->length, f) != (size_t)d->length)
        exit(1);
    fclose(f);
    char message[64];
    struct module *m = module_load(d, message);
    if (!m) {
        fprintf(stderr, "%s: %s\n", path, message);
        exit(1);
    }
    return new_replay(m, 44100, 0);
}

int main(int argc, char **argv)
{
    struct replay *a = s_open(argv[1]), *b = s_open(argv[2]);
    long ticks = argc > 3 ? atol(argv[3]) : 20000;
    int n = a->module->num_channels < b->module->num_channels ? a->module->num_channels
                                                               : b->module->num_channels;
    long diffs = 0, pitch = 0, shown = 0;
    for (long t = 0; t < ticks; t++) {
        for (int c = 0; c < n; c++) {
            struct channel *x = &a->channels[c], *y = &b->channels[c];
            int ix = x->instrument ? (int)(x->instrument - a->module->instruments) : 0;
            int iy = y->instrument ? (int)(y->instrument - b->module->instruments) : 0;
            int fx = x->ampl ? x->freq : 0, fy = y->ampl ? y->freq : 0;
            double fr = fx && fy ? (double)fx / fy : (fx == fy ? 1 : 0);
            /* (ampl includes each module's gain - 64 for a MOD, an S3M's master volume - which
             * is divided out) */
            long ax = (long)x->ampl * b->module->gain, ay = (long)y->ampl * a->module->gain;
            int heard = (x->ampl && x->sample && x->sample->data) ||
                        (y->ampl && y->sample && y->sample->data);
            if (!heard)
                continue;
            if (ix == iy && labs(ax - ay) <= 64L * 64) {
                if (fr < 0.997 || fr > 1.003)
                    pitch++;
                continue;
            }
            {
                diffs++;
                if (shown++ < 25)
                    printf("tick %ld pos %d row %d ch %d: ins %d/%d freq %d/%d ampl %d/%d\n", t,
                           a->seq_pos, a->row, c, ix, iy, fx, fy, x->ampl, y->ampl);
            }
        }
        if (a->tick != b->tick || a->row != b->row || a->seq_pos != b->seq_pos) {
            printf("tick %ld: out of step (pos %d/%d row %d/%d)\n", t, a->seq_pos, b->seq_pos,
                   a->row, b->row);
            return 1;
        }
        replay_tick(a);
        replay_tick(b);
    }
    printf("%ld ticks: %ld channel-ticks differ in instrument or amplitude, %ld in pitch alone\n",
           ticks, diffs, pitch);
    return diffs != 0;
}
