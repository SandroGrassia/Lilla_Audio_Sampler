/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include "config.h"
#include "UserInterface.h"

class Pushbuttons
{
private:
    static constexpr uint32_t RELEASE_DEBOUNCE_MS = 50;
    bool pressed[PUSHBUTTONS] = {};
    bool release_pending[PUSHBUTTONS] = {};
    bool changed[PUSHBUTTONS] = {};
    uint32_t released_at[PUSHBUTTONS] = {};

public:
    bool Transmit_position(const uint8_t &pushbutton, const uint8_t &position); // Return true while the released contact needs another scan.
    bool Get_value(const uint8_t &pushbutton);                                  // returns true if the pushbutton is pressed, false if released
    bool Get_change(const uint8_t &pushbutton);                                 // returns true if value has changed from last Get_change() call
    void Clear_change_all_pushbuttons(void);
};
