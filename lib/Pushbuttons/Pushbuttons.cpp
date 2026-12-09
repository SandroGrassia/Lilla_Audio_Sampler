/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "Pushbuttons.h"

bool Pushbuttons::Transmit_position(const uint8_t &pushbutton, const uint8_t &position)
{
    // Rearm after a continuous release, including a gap between two slow scans.
    if (release_pending[pushbutton] && static_cast<uint32_t>(millis() - released_at[pushbutton]) >= RELEASE_DEBOUNCE_MS)
    {
        pressed[pushbutton] = false;
        release_pending[pushbutton] = false;
    }

    // Latch the first closing edge so a short tap survives until the UI consumes it.
    if (position == 0)
    {
        if (!pressed[pushbutton])
        {
            changed[pushbutton] = true;
        }
        pressed[pushbutton] = true;
        release_pending[pushbutton] = false;
    }
    else if (pressed[pushbutton] && !release_pending[pushbutton])
    {
        released_at[pushbutton] = millis();
        release_pending[pushbutton] = true;
    }
    return release_pending[pushbutton];
}

bool Pushbuttons::Get_value(const uint8_t &pushbutton)
{
    return pressed[pushbutton];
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
