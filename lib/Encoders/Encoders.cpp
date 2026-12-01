/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "Encoders.h"

void Encoders::Reset(void)
{

    // Reset the quadrature history and discard rotations from the previous session.
    for (auto i = 0; i < ENCODERS; ++i)
    {
        state[i] = a;
        rotation[i] = 0;
    }

}

void Encoders::Transmit_DT_CLK(const uint8_t &encoder, const uint8_t &DT, const uint8_t &CLK)
{

    // Decode the two input levels and accumulate the direction for the current encoder.
    uint8_t read = DT + (CLK << 1);
    rotation[encoder] = -matrix[read][state[encoder]].rotation; // minus for green color encoders
    state[encoder] = matrix[read][state[encoder]].next_state;

}

int Encoders::Get_rotation(const uint8_t &encoder)
{

    // Consume the recorded rotation so the next read cannot report it twice.
    auto value = rotation[encoder];
    rotation[encoder] = 0;
    return value;

}

void Encoders::Clear_rotation_all_encoders(void)
{
    for (auto i = 0; i < ENCODERS; ++i)
    {
        rotation[i] = 0;
    }

}
