/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>     // https://learn.adafruit.com/adafruit-gfx-graphics-library/graphics-primitives
#include <ILI9341_t3n.h>
#include "SharedElements.h"
#include "SharedSampler.h"
#include "DisplayPrimitives.h"
#include "SharedMixer.h"

class DisplayMixer
{
private:
    // Last printed bounds of selectable text on this page.
    TextFrame gain_frame[MX_sources];
    TextFrame pan_frame[MX_sources];

    static constexpr float MX_column_Sound = 9;
    static constexpr float MX_row_Sound = 5;
    static constexpr float MX_column_row_Mute[MX_sources][2] =
        {
            {MX_column_Sound, 6},
            {MX_column_Sound + 5, 6},
            {MX_column_Sound + 10, 6},
            {MX_column_Sound + 15, 6},
            {MX_column_Sound + 20, 6},
            {MX_column_Sound + 25, 6},
            {MX_column_Sound + 30, 6},
            {MX_column_Sound + 35, 6},
            {MX_column_Sound + 40, 6},
    };

    static constexpr float MX_column_row_Lineout[MX_sources][2] =
        {
            {MX_column_Sound, 9},
            {MX_column_Sound + 5, 9},
            {MX_column_Sound + 10, 9},
            {MX_column_Sound + 15, 9},
            {MX_column_Sound + 20, 9},
            {MX_column_Sound + 25, 9},
            {MX_column_Sound + 30, 9},
            {MX_column_Sound + 35, 9},
            {MX_column_Sound + 40, 9},
    };

    static constexpr float MX_column_row_Monitor[MX_sources][2] =
        {
            {MX_column_Sound, 10},
            {MX_column_Sound + 5, 10},
            {MX_column_Sound + 10, 10},
            {MX_column_Sound + 15, 10},
            {MX_column_Sound + 20, 10},
            {MX_column_Sound + 25, 10},
            {MX_column_Sound + 30, 10},
            {MX_column_Sound + 35, 10},
            {MX_column_Sound + 40, 10},
    };

    static constexpr float MX_frame_wide_high_Mute[2] = {2, 0.7};
    static constexpr float MX_frame_wide_high_Lineout[2] = {2, 0.7};
    static constexpr float MX_frame_wide_high_Monitor[2] = {2, .7};

public:
    DisplayMixer() {}

    FLASHMEM void MX_page(void);
    FLASHMEM void MX_source_values(const int source, const bool bright);
    FLASHMEM void MX_source_values_write(const int source, const bool bright);
    FLASHMEM void MX_source_values_edit(const int source);
    FLASHMEM void MX_source_values_jump(const int old_source, const int new_source);
    void MX_show_pointer_frame(const MX_pointer_struct pointer, const bool show);
};
