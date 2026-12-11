/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "WaveSine.h"

void WaveSine::Frequency(float freq)
{
    if (freq < 0.0)
    {
        freq = 0.0;
    }
    else if (freq > AUDIO_SAMPLE_RATE_EXACT / 2.0f)
    {
        freq = AUDIO_SAMPLE_RATE_EXACT / 2.0f;
    }

    phase_increment_new = freq * (4294967296.0 / AUDIO_SAMPLE_RATE_EXACT); // the new increment is applied after an interlude
}

void WaveSine::Amplitude(float gain_in)
{
    if (gain_in < 0)
    {
        gain_in = 0;
    }
    else if (gain_in > 1.0)
    {
        gain_in = 1.0;
    }

    if (!playing) // if NOT playing the magnitude value is applied immediately
    {
        gain_magnitude = gain_in;
        magnitude = gain_magnitude * 65536.0;
    }

    else // while playing the magnitude value will be reached gradually
    {
        gain_magnitude_flag = true;
        gain_magnitude_target = gain_in;
        gain_magnitude_delta = (gain_magnitude_target - gain_magnitude) / 10000.0f; // [gain]
    }
}

void WaveSine::Start(void)
{
    if (playing)
    {
        // A new note takes over even while the previous note is fading out.
        go_on = true;
        gain_start_stop_flag = false;
        gain_suspend_flag = true;
    }

    else
    {
        go_on = true;
        gain_start_stop = 0.0;
        gain_start_stop_flag = true;
        playing = true;
        gain_magnitude_flag = false;
        gain_suspend_flag = false;
        gain_suspend = 1.0;
        phase_increment = phase_increment_new;
    }
}

void WaveSine::update(void)
{
    if (!playing)
    {
        return;
    }

    audio_block_t *block;
    uint32_t sample, ph, index, scale;
    int32_t val1, val2;
    block = allocate();

    if (block)
    {
        ph = phase_accumulator;

        for (sample = 0; sample < AUDIO_BLOCK_SAMPLES; ++sample)
        {
            index = ph >> 24;
            val1 = Sine_wave[index];
            val2 = Sine_wave[index + 1];
            scale = (ph >> 8) & 0xFFFF;
            val2 *= scale;
            val1 *= 0x10000 - scale;
            if (gain_suspend_flag)
            {
                if (gain_suspend > 0.001)
                {
                    gain_suspend -= 0.001;
                }
                else
                {
                    gain_suspend_flag = false;
                    gain_suspend = 1.0;
                    phase_increment = phase_increment_new;
                    gain_start_stop = 0.0;
                    gain_start_stop_flag = true;
                }
            }

            if (gain_magnitude_flag)
            {
                gain_magnitude += gain_magnitude_delta;
                magnitude = gain_magnitude * 65536.0f;

                if ((gain_magnitude_delta >= 0.0f && gain_magnitude >= gain_magnitude_target) || (gain_magnitude_delta < 0.0f && gain_magnitude <= gain_magnitude_target))
                {
                    gain_magnitude = gain_magnitude_target;
                    magnitude = gain_magnitude * 65536.0f;
                    gain_magnitude_flag = false;
                }
            }

            if (gain_start_stop_flag)
            {
                update_gain_start_stop();
            }

            block->data[sample] = gain_start_stop * gain_suspend * ((((val1 + val2) >> 16) * magnitude) >> 16);
            ph += phase_increment;
        }

        phase_accumulator = ph;
        transmit(block);
        release(block);
        return;
    }
    phase_accumulator += phase_increment * AUDIO_BLOCK_SAMPLES;
}

void WaveSine::Stop(void)
{
    // Release the current level even if a change of note was in progress.
    gain_suspend_flag = false;
    go_on = false;
    gain_start_stop_flag = true;
}

void WaveSine::update_gain_start_stop(void)
{
    if (go_on)
    {
        if (gain_start_stop < 0.999)
        {
            gain_start_stop += 0.001;
        }
        else
        {
            gain_start_stop = 1.0;
            gain_start_stop_flag = false;
        }
    }
    else
    {
        if (gain_start_stop > 0.001)
        {
            gain_start_stop -= 0.001;
        }
        else
        {
            gain_start_stop = 0.0;
            gain_start_stop_flag = false;
            playing = false;
        }
    }
}
