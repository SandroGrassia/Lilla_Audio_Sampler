/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

/*
*  questa classe utilizza receiveWritable quindi gli oggetti in ingresso
*  NON DOVREBBERO avere altri collegamenti
*/

#pragma once

#include <Arduino.h>
#include <AudioStream.h>
#include <utility/dspinst.h>
#include "SharedElements.h"
#include "Functions.h"
#include "config.h"

class StereoGain : public AudioStream
{
private:
    audio_block_t *inputQueueArray[2] = {nullptr};
    float gain = 0;
    float target = 0;
    float delta = 0;
    int remaining = 0;

public:
    StereoGain(void) : AudioStream(2, inputQueueArray) {}

    virtual void update(void);
    void Set_gain(float value);
};
