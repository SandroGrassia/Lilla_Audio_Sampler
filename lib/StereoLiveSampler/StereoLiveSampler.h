/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

// StereoLiveSampler registra su file in PSRAM

#pragma once

#include <Arduino.h>
#include <AudioStream.h>
#include <SerialFlash.h>
#include "SharedLiveSampler.h"
#include "config.h"

class StereoLiveSampler : public AudioStream
{
private:
    audio_block_t *inputQueueArray[2] = {nullptr};
    volatile bool writing;
    bool attack_gain_flag = false;
    bool decay_gain_flag = false;
    bool book_stop_flag = false;
    int samples_counter = 0;
    static constexpr float Slope_samples = 384; // Recording fade length in PCM samples.
    static_assert(static_cast<int>(Slope_samples) % AUDIO_BLOCK_SAMPLES == 0);
    bool stereo;

    // elapsedMicros microtimer;

public:

    // input: 0 (Left), 1 (Right)
    StereoLiveSampler(void) : AudioStream(2, inputQueueArray)
    {
        Begin();
    }

    virtual void update(void);
    void Begin(void);
    void Reset(void);
    void Start(bool stereo_in);
    void Stop(void);
    bool Is_writing(void);

    bool first_write_flag = true;
    int Q_sample;
    int16_t *LS_buffer_mono_ptr = nullptr;
    int16_t *LS_buffer_L_ptr = nullptr;
    int16_t *LS_buffer_R_ptr = nullptr;
};
