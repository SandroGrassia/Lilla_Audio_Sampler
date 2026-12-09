/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "AutoTuneSpectrum.h"
#include <analyze_fft1024.h>
#include <cmath>

void AutoTuneSpectrum::Analyze(const int16_t (&samples)[1024])
{
    // Apply the Teensy Hann window to the real samples and clear the imaginary components.
    for (unsigned int sample = 0; sample < 1024; ++sample)
    {
        bins[2 * sample] = (static_cast<int32_t>(samples[sample]) * AudioWindowHanning1024[sample]) >> 15;
        bins[2 * sample + 1] = 0;
    }

    // Use the same scaled Q15 forward transform as the Teensy FFT analyzer.
    arm_cfft_radix4_instance_q15 fft;
    arm_cfft_radix4_init_q15(&fft, 1024, 0, 1);
    arm_cfft_radix4_q15(&fft, bins);
}

float AutoTuneSpectrum::Magnitude(unsigned int bin) const
{
    const float real = bins[2 * bin];
    const float imaginary = bins[2 * bin + 1];
    return sqrtf(real * real + imaginary * imaginary) / 16384.0f;
}
