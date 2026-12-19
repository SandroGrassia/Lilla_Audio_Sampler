/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "PointerMixer.h"

MX_pointer_struct PointerMixer::Get_pointer(void)
{
    return pointer;
}

void PointerMixer::Set_pointer_to_source(const int source)
{
    pointer = {source, value_MX_Mute};
    Display_Mixer.MX_show_pointer_frame(pointer, true);
}

void PointerMixer::Move_pointer(const int value)
{
    pointer_old = pointer;

    // Traverse each row of sounds and Line In, with one RESET position after the grid.
    const int instruments = Patch[Patch_id].instruments;
    const int columns = instruments + 1;
    const int reset_position = value_MX_Reset * columns;
    const int column = pointer.source == LINE_IN_source ? instruments : pointer.source;
    const int position = pointer.element == value_MX_Reset ? reset_position : pointer.element * columns + column;
    const int next = (position + value + reset_position + 1) % (reset_position + 1);
    pointer.element = next / columns;
    pointer.source = next % columns == instruments ? LINE_IN_source : next % columns;

    // Move the parameter frame and transfer brightness only when changing columns.
    Display_Mixer.MX_show_pointer_frame(pointer_old, false);
    if (pointer_old.element != value_MX_Reset && (pointer.source != pointer_old.source || pointer.element == value_MX_Reset))
    {
        Display_Mixer.MX_source_values(pointer_old.source, false);
    }

    if (pointer.element != value_MX_Reset && (pointer.source != pointer_old.source || pointer_old.element == value_MX_Reset))
    {
        Display_Mixer.MX_source_values(pointer.source, true);
    }

    Display_Mixer.MX_show_pointer_frame(pointer, true);
}
