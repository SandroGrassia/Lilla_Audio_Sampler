/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "Gate.h"

bool GateIn::Read(void)
{
    return digitalRead(GATE_IN_pin);
}

void GateOut::Reset(void)
{
    digitalWrite(GATE_OUT_pin, LOW);
}

void GateOut::Write(void)
{
    digitalWrite(GATE_OUT_pin, HIGH);
}
