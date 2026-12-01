/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "Gate.h"

bool GateIn::Read(void)
{
    if (digitalRead(GATE_IN_pin))
    {
        return true;
    }
    return false;

}

void GateOut::Reset(void)
{

    // Drive the physical gate low and keep its cached state in sync.
    digitalWrite(GATE_OUT_pin, LOW);
    state = false;

}

void GateOut::Write(void)
{

    // Assert the physical gate and record its active state.
    digitalWrite(GATE_OUT_pin, HIGH);
    state = true;

}
