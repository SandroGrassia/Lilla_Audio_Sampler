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

    // Traverse all instrument columns and Line In before moving to the next row.
    if (value == 1)
    {
        if (pointer.source == LINE_IN_source)
        {
            pointer.source = 0;
            pointer.element = (pointer.element + 1) % elements;
        }
        else if (pointer.source < (Patch[Patch_id].instruments - 1))
        {
            ++pointer.source;
        }
        else
        {
            pointer.source = LINE_IN_source;
        }
    }
    else if (value == -1)
    {
        if (pointer.source == 0)
        {
            pointer.source = LINE_IN_source;
            pointer.element = (pointer.element + elements - 1) % elements;
        }
        else if (pointer.source == LINE_IN_source)
        {
            pointer.source = Patch[Patch_id].instruments - 1;
        }
        else
        {
            --pointer.source;
        }
    }

    // Move the parameter frame and transfer brightness only when changing columns.
    Display_Mixer.MX_show_pointer_frame(pointer_old, false);
    if (pointer.source != pointer_old.source)
    {
        Display_Mixer.MX_source_values_jump(pointer_old.source, pointer.source);
    }
    Display_Mixer.MX_show_pointer_frame(pointer, true);

}

void PointerMixer::Display_pointer(void)
{
    Display_Mixer.MX_show_pointer_frame(pointer, true);
}
