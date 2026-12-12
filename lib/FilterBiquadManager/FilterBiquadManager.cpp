/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "FilterBiquadManager.h"

void FilterBiquadManager::Update(void)
{
    // **********************************************************************
    //                            LOWPASS FILTER
    // **********************************************************************

    // Follow the latest cutoff by one table entry per audio block.
    const int target = lowpass_target;
    if (lowpass == target)
    {
        return;
    }

    lowpass += (target > lowpass) ? 1 : -1;
    biquad_L_ptr->setLowpass(0, lowpass_value[lowpass], 0.7071);
    biquad_R_ptr->setLowpass(0, lowpass_value[lowpass], 0.7071);
}
