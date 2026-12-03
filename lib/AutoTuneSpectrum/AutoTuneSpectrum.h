/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <stdint.h>

class AutoTuneSpectrum
{
    alignas(4) int16_t bins[2048];

public:
    void Analyze(const int16_t (&samples)[1024]); // Transform one complete Hann-windowed frame from the main loop.
    float Magnitude(unsigned int bin) const; // Read one positive-frequency bin of the transformed frame.
};
