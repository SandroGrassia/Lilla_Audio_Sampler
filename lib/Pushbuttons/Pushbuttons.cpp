/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "Pushbuttons.h"

void Pushbuttons::Transmit_position(const uint8_t &pushbutton, const uint8_t &position)
{
    /*
    Serial.print("Transmit_position - pushbutton: ");
    Serial.print(pushbutton);
    Serial.print(" position: ");
    Serial.println(position);
    */

    // Accept contact transitions only after the debounce interval, then advance the button state machine.
    if (millis() > timer[pushbutton])
    {
        changed[pushbutton] = matrix[position][state[pushbutton]].changed;

        // Serial.print("changed[pushbutton]: ");
        // Serial.println(changed[pushbutton]);

        if (matrix[position][state[pushbutton]].restart_timer)
        {
            timer[pushbutton] = millis() + PAUSE_PB;
        }
        state[pushbutton] = matrix[position][state[pushbutton]].next_state;
    }

}

bool Pushbuttons::Get_value(const uint8_t &pushbutton)
{
    return (state[pushbutton] == 0 ? true : false); // 0: down, 1: up

}

bool Pushbuttons::Get_change(const uint8_t &pushbutton)
{

    // Consume the pending press so it is delivered to the interface only once.
    auto value = changed[pushbutton];
    changed[pushbutton] = false;
    return value; // true: just pressed down; false: unchanged

}

void Pushbuttons::Clear_change_all_pushbuttons(void)
{

    // Discard pending presses before the next interface interaction.
    for (auto i = 0; i < PUSHBUTTONS; ++i)
    {
        changed[i] = false;
    }

}

void Pushbuttons::Reset(void)
{
    for (auto i = 0; i < PUSHBUTTONS; ++i)
    {
        state[i] = up,
        changed[i] = false;
        timer[i] = 0;
    }

}
