/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include "SharedDelay.h"
#include "StereoDelay.h"
#include "WaveLFO.h"
#include "AudioGain.h"
#include "LillaCompressor.h"
#include <filter_biquad.h>
#include "PlayersManager.h"
#include "config.h"

class DelayManager
{
private:

    // Own the modulation oscillators for the left and right delay channels.
    WaveLFO D_LFO[2];
    static constexpr int steps = 3840 / AUDIO_BLOCK_SAMPLES; // Smooth control changes over 3840 PCM samples.
    static constexpr double n0 = 0.02748805251448725;
    static constexpr double n1 = 0.0178446670423745;
    static constexpr double d1 = 1.6107672804431383;
    static constexpr double d2 = -0.6561000000000001;
    double x[DELAY_LPF_ITEMS] = {};
    double x_1[DELAY_LPF_ITEMS] = {};
    double y_1[DELAY_LPF_ITEMS] = {};
    double y_2[DELAY_LPF_ITEMS] = {};
    double lower[DELAY_LPF_ITEMS] = {};
    double upper[DELAY_LPF_ITEMS] = {};
    uint8_t remaining[DELAY_LPF_ITEMS] = {};
    bool flag[DELAY_ITEMS] = {};

    // Restart only the edited parameter from its currently applied value.
    void Start_LPF(int item, double current, double target);

    // Advance a bounded filter and return the exact target on its final step.
    double New_value(int item);

    // Send both channel targets together; StereoDelay owns the only delay-time ramp.
    void Apply_delay_times(void);

public:

    // Start with no pending parameter changes.
    DelayManager(void) = default;
    LillaCompressor *Compressor_ptr = nullptr;
    StereoDelay *Delay_L_ptr = nullptr;
    StereoDelay *Delay_R_ptr = nullptr;
    AudioGain *D_gain_L_feedback_ptr = nullptr;
    AudioGain *D_gain_R_feedback_ptr = nullptr;
    AudioFilterBiquad *D_lpf_L_ptr = nullptr;
    AudioFilterBiquad *D_lpf_R_ptr = nullptr;
    PlayersManager *Players_Manager_ptr = nullptr;

    // Connect both audio channels to the owned oscillators during startup.
    void Connect_delays(StereoDelay &left, StereoDelay &right);

    // Apply initial modulation values after delay settings are loaded.
    void Initialize_LFO(void);

    // Apply pending parameters from the audio callback without serial output.
    void Update(void);

    // Submit a complete patch target with audio interrupts disabled.
    bool New_values(const Delay_data_struct *data);

    // Replace one UI target without cancelling other transitions; disable audio interrupts first.
    bool Set_value(int item, int value);

    // Read the requested value used by UI and persistence, not an intermediate filter value.
    int Get_value(int item) const;

    // Finish pending manager transitions at their exact targets; disable audio interrupts first.
    void Stop(void);

    // Preserve the requested setting, cancel its transition and ramp both gains to zero; disable audio interrupts first.
    void Silence_feedback(void);

    // Ramp back to the preserved setting after clearing buffers; disable audio interrupts first.
    void Restore_feedback(void);
};
