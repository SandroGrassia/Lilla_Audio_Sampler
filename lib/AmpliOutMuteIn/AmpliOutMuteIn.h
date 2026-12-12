/* Audio Library for Teensy 3.X
 * Copyright (c) 2014, Paul Stoffregen, paul@pjrc.com
 *
 * Development of this audio library was funded by PJRC.COM, LLC by sales of
 * Teensy and Audio Adaptor boards.  Please support PJRC's efforts to develop
 * open source software by purchasing Teensy or other PJRC products.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice, development funding notice, and this permission
 * notice shall be included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

 /*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

// Lilla_AmpliOut_MuteIn offers:
// - smooth output gain change
// - smooth Mute/unmute inputs
// - smooth inputs gain change

#pragma once

#include <Arduino.h>
#include <AudioStream.h>
#include <utility/dspinst.h>
#include "config.h"

class AmpliOutMuteIn : public AudioStream
{
private:
    struct GainRamp
    {
        // The control code publishes a level; the audio callback owns the ramp.
        volatile float requested;
        float target;
        float current;
        int32_t multiplier;
        float delta = 0.0f;
        int remaining = 0;

        explicit GainRamp(float initial = 0.0f) : requested(initial), target(initial), current(initial), multiplier(static_cast<int32_t>(initial * 65536.0f)) {}
        void prepare();
        void next_pair(int32_t &first, int32_t &second);
    };

    audio_block_t *inputQueueArray[4] = {nullptr};
    GainRamp input_gain[4] = {GainRamp(1.0f), GainRamp(), GainRamp(), GainRamp()};
    GainRamp output_gain{1.0f};
    float gain_runtime_mem[4] = {0};
    bool muted[4] = {false};

    void Apply_gain(GainRamp &ramp, int16_t *data);
    void Apply_gain_then_add(GainRamp &ramp, int16_t *data, const int16_t *in);

public:
    AmpliOutMuteIn(void) : AudioStream(4, inputQueueArray) {}

    virtual void update(void);
    void gain(int channel, float value);
    void gain(float value);
    void Mute(int channel);
    void unmute(int channel);
};
