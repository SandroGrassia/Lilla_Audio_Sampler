/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "AmpliOutMuteIn.h"

void AmpliOutMuteIn::update(void)
{
    audio_block_t *in;
    audio_block_t *out = NULL;

    for (auto channel = 0; channel < 4; ++channel)
    {
        if (!out)
        {
            out = receiveWritable(channel);
            if (out)
            {
                Apply_gain(input_gain[channel], out->data);
            }
        }

        else
        {
            in = receiveReadOnly(channel);
            if (in)
            {
                Apply_gain_then_add(input_gain[channel], out->data, in->data);
                release(in);
            }
        }
    }
    if (out)
    {
        Apply_gain(output_gain, out->data);
        transmit(out);
        release(out);
    }
}

void AmpliOutMuteIn::gain(int channel, float value)
{
    if (muted[channel])
    {
        gain_runtime_mem[channel] = value;
    }
    else
    {
        input_gain[channel].requested = value;
    }
}

void AmpliOutMuteIn::gain(float value)
{
    output_gain.requested = value;
}

void AmpliOutMuteIn::Mute(int channel)
{
    // Remember the requested level even when the previous fade is unfinished.
    if (!muted[channel])
    {
        gain_runtime_mem[channel] = input_gain[channel].requested;
        input_gain[channel].requested = 0.0f;
        muted[channel] = true;
    }
}

void AmpliOutMuteIn::unmute(int channel)
{
    if (muted[channel])
    {
        input_gain[channel].requested = gain_runtime_mem[channel];
        muted[channel] = false;
    }
}

void AmpliOutMuteIn::GainRamp::prepare()
{
    // Take the latest request at the block boundary and replace any unfinished fade.
    const float level = requested;
    if (level == target)
    {
        return;
    }
    target = level;
    const float difference = target - current;
    remaining = static_cast<int>(ceilf(fabsf(difference) / 0.001f));
    if (remaining > 0)
    {
        // Process complete sample pairs and limit each step to 0.001.
        remaining += remaining % 2;
        delta = difference / remaining;
    }
}

void AmpliOutMuteIn::GainRamp::next_pair(int32_t &first, int32_t &second)
{
    // Settle both multipliers at the requested level for every pair after the fade.
    if (remaining == 0)
    {
        first = multiplier;
        second = multiplier;
        return;
    }

    // The final sample lands exactly on the target, including an exact digital mute.
    first = static_cast<int32_t>((current + delta) * 65536.0f);
    remaining -= 2;
    current = remaining == 0 ? target : current + 2.0f * delta;
    multiplier = static_cast<int32_t>(current * 65536.0f);
    second = multiplier;
}

void AmpliOutMuteIn::Apply_gain(GainRamp &ramp, int16_t *data)
{
    uint32_t *p = (uint32_t *)data;
    const uint32_t *end = (uint32_t *)(data + AUDIO_BLOCK_SAMPLES);
    ramp.prepare();

    do
    {
        int32_t mult_1, mult_2;
        ramp.next_pair(mult_1, mult_2);

        uint32_t tmp32 = *p; // read 2 samples from *data
        int32_t val1 = signed_multiply_32x16b(mult_1, tmp32);
        int32_t val2 = signed_multiply_32x16t(mult_2, tmp32);
        val1 = signed_saturate_rshift(val1, 16, 0);
        val2 = signed_saturate_rshift(val2, 16, 0);

        *p++ = pack_16b_16b(val2, val1);
    } while (p < end);
}

void AmpliOutMuteIn::Apply_gain_then_add(GainRamp &ramp, int16_t *data, const int16_t *in)
{
    uint32_t *dst = (uint32_t *)data;
    const uint32_t *src = (uint32_t *)in;
    const uint32_t *end = (uint32_t *)(data + AUDIO_BLOCK_SAMPLES);
    ramp.prepare();

    do
    {
        int32_t mult_1, mult_2;
        ramp.next_pair(mult_1, mult_2);
        uint32_t tmp32 = *src++; // read 2 samples from *data
        int32_t val1 = signed_multiply_32x16b(mult_1, tmp32);
        int32_t val2 = signed_multiply_32x16t(mult_2, tmp32);
        val1 = signed_saturate_rshift(val1, 16, 0);
        val2 = signed_saturate_rshift(val2, 16, 0);
        tmp32 = pack_16b_16b(val2, val1);
        uint32_t tmp32b = *dst;

        *dst++ = signed_add_16_and_16(tmp32, tmp32b);
    } while (dst < end);
}
