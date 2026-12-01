/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "PlaybackProfile.h"
#include <cmath>

float Fold_base_pitch(float ratio)
{

    // Preserve the note within its octave instead of flattening higher notes at the ceiling.
    while (ratio > MAX_PITCH_BASE)
    {
        ratio *= 0.5f;
    }
    return ratio;
}

float Midi_pitch_bend_ratio(uint16_t value)
{

    // Normalize both sides separately so the MIDI endpoints reach exactly four semitones from center.
    const int offset = static_cast<int>(value) - 8192;
    const float position = offset / (offset < 0 ? 8192.0f : 8191.0f);
    return powf(MAX_PITCH_BEND, position);
}

float Sample_pitch_limit(bool cached)
{
    return cached ? MAX_PITCH_PSRAM : MAX_PITCH_FLASH;
}

float Playback_pitch_limit(bool wavetable, bool cached, bool live)
{
    if (live)
    {
        return MAX_PITCH_LIVE;
    }
    if (wavetable)
    {
        return MAX_PITCH_WAVETABLE;
    }
    return Sample_pitch_limit(cached);
}
