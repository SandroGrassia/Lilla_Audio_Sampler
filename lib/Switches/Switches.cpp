/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "Switches.h"

void Switches::Transmit_contacts(const uint8_t &switch_id, const uint8_t &contacts)
{
    if (switch_id >= SWITCHES)
    {
        Serial.print(F("Switches::Transmit_contacts(): ERROR, invalid switch_id: "));
        Serial.println(switch_id);
        return;
    }
    if (millis() <= timer[switch_id])
    {
        return;
    }
    if (contacts >= CONTACTS_VALUES)
    {
        Serial.print(F("Switches::Transmit_contacts(): ERROR, invalid contacts: "));
        Serial.println(contacts);
        return;
    }

    // Decode a single active contact; intermediate contact combinations do not select a new position.
    uint8_t next_output = output[switch_id];

    switch (contacts)
    {
    case 7: // 0b 0111
        next_output = 3;
        break;
    case 11: // 0b 1011
        next_output = 2;
        break;
    case 13: // 0b 1101
        next_output = 1;
        break;
    case 14: // 0b 1110
        next_output = 0;
        break;
    default: // all other entries
        return;
    }

    // Publish a new switch position once and start its debounce interval.
    if (next_output != output[switch_id])
    {
        output[switch_id] = next_output;
        changed[switch_id] = true;
        timer[switch_id] = millis() + PAUSE_SWITCH;
    }

}

uint8_t Switches::Get_value(const uint8_t &switch_id)
{
    if (switch_id >= SWITCHES)
    {
        Serial.print(F("Switches::Get_value(): ERROR, invalid switch_id: "));
        Serial.println(switch_id);
        return DEFAULT_POSITION;
    }
    return output[switch_id];

}

bool Switches::Get_change(const uint8_t &switch_id)
{
    if (switch_id >= SWITCHES)
    {
        Serial.print(F("Switches::Get_change(): ERROR, invalid switch_id: "));
        Serial.println(switch_id);
        return false;
    }

    // Consume the pending position change without altering the selected output.
    bool value = changed[switch_id];
    changed[switch_id] = false;
    return value;

}

void Switches::Reset(void)
{

    // Restore default positions and clear debounce deadlines and pending notifications.
    for (auto i = 0; i < SWITCHES; ++i)
    {
        output[i] = DEFAULT_POSITION;
        changed[i] = false;
        timer[i] = 0;
    }

}
