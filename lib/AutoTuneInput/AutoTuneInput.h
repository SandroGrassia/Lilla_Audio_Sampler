/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include <AudioStream.h>

class AutoTuneInput : public AudioStream
{
private:

    // Source window supplied to the auto-tune FFT input.
    const int16_t *samples = nullptr;

    // Next sample to transmit; 1024 marks a completed FFT window.
    volatile uint16_t position = 1024;

public:

    // Create an audio source with no input queues.
    AutoTuneInput();

    // Return whether the complete FFT window has been transmitted.
    bool Idle() const;

    // Called with audio interrupts disabled and the previous window fully sent.
    void Begin(const int16_t *input);

    // Send the next source block to the FFT analyzer.
    void update() override;
};
