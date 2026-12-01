/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include <AudioStream.h>
#include "MidiReader.h"
#include "FilterBiquadManager.h"
#include "DelayManager.h"
#include "config.h"

class LillaClock : public AudioStream
{
private:
    bool stop_flag = true;

public:
    LillaClock(void) : AudioStream(0, nullptr)
    {

        // Keep control callbacks scheduled without audio connections.
        active = true;
    }

    // Revalidate source reservations before Player rendering, even with control callbacks paused.
    PlayersManager *Players_Manager_ptr = nullptr;
    MidiReader *Midi_reader_ptr = nullptr;
    FilterBiquadManager *Filter_Biquad_Manager_ptr = nullptr;
    DelayManager *Delay_Manager_ptr = nullptr;

    // Read the callback state with audio interrupts disabled.
    bool Is_running(void) const;

    // Enable control callbacks without changing MIDI keyboard state.
    void Start(void);

    // Pause control callbacks while players and the finalizer continue processing audio.
    void Stop(void);

    // Trigger runs the enabled control batch before Player rendering.
    virtual void update(void);
};
