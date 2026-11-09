/* The original's soundfx.c on the Next (sound_play.h): each effect asked for is left for the
 * interrupt - an AY effect in the queue, for its player's chip (PlayMono's: the middle's), or a
 * sample for the music's engine.  In bank 22, as main memory has little room (meson.build), its
 * functions reached through the far calls' stubs (far.h). */
#include "far.h" /* (first: the switchable banks) */
#include "sound_play.h"

#include "main.h"
#include "soundfx.h"

void InitSound(void)
{
}

void UpdateSound(void)
{
}

void PlayStereoFrequency(int player, short which, short freq)
{
    if (which == kLoss || which == kVictory) {
        g_sfx_pcm = which == kLoss ? 1 : 2; /* (the pack's SFX_PCM order: tools/sfx_ay.py SAMPLED) */
        return;
    }
    uint8_t *q = g_sfx_q[g_sfx_head & (SFX_QUEUE - 1)];
    q[0] = (uint8_t)which | (uint8_t)(player > 1 ? SFX_CHIP_MONO : player) << 5;
    q[1] = freq < 0 ? 0 : freq > 255 ? 255 : (uint8_t)freq;
    g_sfx_head++; /* (after: the interrupt takes it when this is seen) */
}

void PlayStereo(int player, short which)
{
    PlayStereoFrequency(player, which, 0);
}

void PlayMono(int which)
{
    PlayStereoFrequency(SFX_CHIP_MONO, which, 0);
}
