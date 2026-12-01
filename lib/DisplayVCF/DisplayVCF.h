/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>     // https://learn.adafruit.com/adafruit-gfx-graphics-library/graphics-primitives
#include <ILI9341_t3n.h>
#include <AudioStream.h>      // solo per definizione AUDIO_SAMPLE_RATE
#include "SharedElements.h"
#include "DisplayPrimitives.h"
#include "GlobalDisplayCommon.h"
#include "GlobalDisplayMidiLoop.h"
#include "SharedVCF.h"

class DisplayVCF
{
private:

    // titles
    static constexpr float VCF_column_row_LIVE_SAMPLER[2] = {0, 0};
    static constexpr float VCF_column_row_PERFORMANCE[2] = {0, 0};
    static constexpr float VCF_column_row_SOUND[2] = {17, 0};
    static constexpr float VCF_column_row_SOUND_NUMBER[2] = {22.5, 0};
    static constexpr float VCF_column_row_PATCH[2] = {27, 0};
    static constexpr float VCF_column_row_PATCH_NUMBER[2] = {32.5, 0};
    static constexpr float VCF_column_row_GAIN[2] = {43, 0};
    static constexpr float VCF_column_row_VOLUME[2] = {41, 0};
    static constexpr float VCF_column_row_RETURN[2] = {0, 1};
    static constexpr float VCF_column_row_VCF_LFO[2] = {0, 6.8};
    static constexpr float VCF_column_row_FILTER_TYPE[2] = {0, 8};
    static constexpr float VCF_column_row_CUTOFF[2] = {0, 9};
    static constexpr float VCF_column_row_RESONANCE[2] = {0, 10};
    static constexpr float VCF_column_row_MODULATION_SOURCE[2] = {0, 11};
    static constexpr float VCF_column_row_MODULATION_FREQ_TIME[2] = {0, 12};
    static constexpr float VCF_column_row_MODULATION_DEPTH[2] = {0, 13};


    // solo (constant value on this page)
    static constexpr float VCF_column_row_Solo[2] = {21.5, 5};
    static constexpr int VCF_chars_Solo = 8;

    // values (changed with pointer)
    static constexpr float VCF_column_row_Menu[2] = {0, 1};
    static constexpr float VCF_column_row_Gain[2] = {47.5, 0};
    static constexpr float VCF_column_row_FilterType[2] = {12, 8};
    static constexpr float VCF_column_row_Cutoff[2] = {23, 9};
    static constexpr float VCF_column_row_Resonance[2] = {10, 10};
    static constexpr float VCF_column_row_LFO_modulation_source[2] = {18, 11};
    static constexpr float VCF_column_row_LFO_frequancy_time[2] = {14, 12};
    static constexpr float VCF_column_row_LFO_modulation_depth[2] = {17, 13};

    static constexpr float VCF_column_row_value_element[VCF_value_names][2] =
        {
            {VCF_column_row_Menu[0], VCF_column_row_Menu[1]},
            {VCF_column_row_Gain[0], VCF_column_row_Gain[1]},
            {VCF_column_row_FilterType[0], VCF_column_row_FilterType[1]},
            {VCF_column_row_Cutoff[0], VCF_column_row_Cutoff[1]},
            {VCF_column_row_Resonance[0], VCF_column_row_Resonance[1]},
            {VCF_column_row_LFO_modulation_source[0], VCF_column_row_LFO_modulation_source[1]},
            {VCF_column_row_LFO_frequancy_time[0], VCF_column_row_LFO_frequancy_time[1]},
            {VCF_column_row_LFO_modulation_depth[0], VCF_column_row_LFO_modulation_depth[1]}};
    
    static constexpr int VCF_chars_Menu = 6;
    static constexpr int VCF_chars_Gain = 4;
    static constexpr int VCF_chars_FilterType = 8;
    static constexpr int VCF_chars_Cutoff = 15;
    static constexpr int VCF_chars_Resonance = 4;
    static constexpr int VCF_chars_LfoModulation = 7;
    static constexpr int VCF_chars_ModFreqTime = 10;
    static constexpr int VCF_chars_ModDepth = 4;
  
    static constexpr int VCF_chars_value_element[VCF_value_names] = {
        VCF_chars_Menu,
        VCF_chars_Gain,
        VCF_chars_FilterType,
        VCF_chars_Cutoff,
        VCF_chars_Resonance,
        VCF_chars_LfoModulation,
        VCF_chars_ModFreqTime,
        VCF_chars_ModDepth};

public:
    void Led_INSTRUMENT_VCF_instrument(int instrument_id, bool on);
    DisplayVCF() {}

    FLASHMEM void VCF_show_VCF_page(const int patch_id, const int instrument_id);
    void VCF_show_pointer_frame(const int pointer, const bool show);
    FLASHMEM void VCF_show_solo_value(void);

    FLASHMEM void VCF_show_sound_gain_value(const int sound_id);
    FLASHMEM void VCF_show_filter_type_value(const int instrument_id);
    FLASHMEM void VCF_show_cutoff_value(const int instrument_id);
    FLASHMEM void VCF_show_resonance_value(const int instrument_id);
    FLASHMEM void VCF_show_LFO_modulation_source(const int instrument_id);
    FLASHMEM void VCF_show_LFO_freq_time(const int instrument_id);
    FLASHMEM void VCF_show_LFO_modulation_depth(const int instrument_id);
};
