/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

/*
 *  questa classe utilizza receiveWritable quindi gli oggetti in ingresso
 *  NON DOVREBBERO avere altri collegamenti
 */

#include "StereoGain.h"

void StereoGain::update(void)
{
    audio_block_t *out_block_L = receiveWritable(0);
    audio_block_t *out_block_R = receiveWritable(1);
    if (!out_block_L || !out_block_R)
    {
        if (out_block_L != nullptr)
        {
            release(out_block_L);
        }
        if (out_block_R != nullptr)
        {
            release(out_block_R);
        }
        return;
    }

    for (auto sample = 0; sample < AUDIO_BLOCK_SAMPLES; ++sample)
    {
        // Apply the same ramp to both channels and land exactly on the final sample.
        if (remaining > 0)
        {
            --remaining;
            gain = remaining == 0 ? target : gain + delta;
        }
        out_block_L->data[sample] = static_cast<int16_t>(gain * out_block_L->data[sample]);
        out_block_R->data[sample] = static_cast<int16_t>(gain * out_block_R->data[sample]);
    }

    transmit(out_block_L, 0);
    transmit(out_block_R, 1);
    release(out_block_L);
    release(out_block_R);
}

void StereoGain::Set_gain(float value)
{
    // Retarget from the current level without restarting an unchanged fade.
    if (value != target)
    {
        target = value;
        delta = (target - gain) / SAMPLES_VOLUME;
        remaining = target == gain ? 0 : SAMPLES_VOLUME;
    }
}
