/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include "config.h"
#include "SharedMixer.h"
#include "DisplayPrimitives.h"
#include "GlobalDisplayMixer.h"

class PointerMixer
{
    private:
    MX_pointer_struct pointer;
    MX_pointer_struct pointer_old;
    

    public:
    PointerMixer () {}

    void Set_pointer_to_source(const int source);
    void Move_pointer(const int value);
    void Display_pointer(void);
    MX_pointer_struct Get_pointer(void);
};
