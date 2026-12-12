/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include "DisplayPrimitives.h"
#include "SharedElements.h"
#include "SharedPerformance.h"

class DisplayPerformance
{
private:
    FLASHMEM void Note(const int note_number);
    bool upload_popup_visible = false;
    uint32_t upload_popup_drawn_ms = 0;

    static constexpr float P_column_Instrument_frame = 3;
    static constexpr float P_chars_width_Instrument_frame = 49;

    static constexpr float P_row_Instrument_title = 5;
    static constexpr float P_column_SOUND_title = 0.5;
    static constexpr float P_column_TONE_title = 7;
    static constexpr float P_column_P_title = 12.5;
    static constexpr float P_column_MIDI_title = 15;
    static constexpr float P_column_ROOT_K_title = 20.5;
    static constexpr float P_column_FROM_K_title = 28;
    static constexpr float P_column_TO_K_title = 36.5;
    static constexpr float P_column_PAN_title = 43;
    static constexpr float P_column_GAIN_title = 47.5;

    static constexpr float P_pixel_x_LED = 8; // posizione led pagina Performance
    static constexpr float P_column_Sound = 3;

    // Character counts measured when each field is drawn.
    uint8_t patch_number_chars = 0;
    uint8_t instrument_value_chars[INSTRUMENTS][8] = {};

    // Column layout and maximum widths for clearing old text.
    static constexpr int P_chars_instrument_element[8] = {4, 1, 2, 4, 4, 4, 3, 4};                       // TONE includes the antialias indicator; then Precedence through Gain.
    static constexpr float P_column_instrument_element[8] = {7, 12.5, 16, 21.5, 28.5, 36.5, 43, 47.5}; // TONE, Precedence,....., Gain

    int P_Instrument_pixels_y(int position);

    // TUNING TONE
    static constexpr float TT_Instrument_INDENT_X0 = 0.5; // indentatura dell'header nella Performance (in caratteri) a sinistra
    static constexpr float TT_Instrument_SPACE_X = 1.5;   // spaziatura (in caratteri) tra due titoli dell'header nella Performance

    // Both patch dialogs use this centered layout.
    static constexpr int L_POPUP = 106;
    static constexpr int H_POPUP = 47;
    static constexpr int X_POPUP = (320 - L_POPUP) / 2;
    static constexpr int Y_POPUP = (240 - H_POPUP) / 2;
    static constexpr int Y_POPUP_TXT = 10;
    static constexpr int Y_POPUP_OPT = 30;
    static constexpr int X_SAVE_OPTIONS = (L_POPUP - 15 * 6) / 2; // CANCEL, NO and YES with two spaces between options.
    static constexpr int X_DELETE_OPTIONS = (L_POPUP - 11 * 6) / 2; // CANCEL and YES with two spaces between options.

public:
    DisplayPerformance() {}

    void Led_PERFORMANCE_instrument(int instrument_id, bool on);
    void Led_tuning_tone(int patch_id);
    FLASHMEM bool P_update_upload_popup(bool loading, P_field_description_struct pointer);
    FLASHMEM void P_show_pointer_frame(P_field_description_struct value, bool show);
    FLASHMEM void P_show_PERFORMANCE_page(bool change_patch);
    FLASHMEM void P_Patch_header(bool change_patch);
    FLASHMEM void P_show_Performance_menu(void);
    FLASHMEM void P_Confirm_patch_change_popup(void);
    FLASHMEM void P_Confirm_patch_change_popup_frame(int value);
    FLASHMEM void P_Confirm_patch_delete_popup(void);
    FLASHMEM void P_Confirm_patch_delete_popup_frame(int value);
    FLASHMEM void P_show_Instruments_header(void);
    FLASHMEM void P_show_all_instruments(int patch_id);
    FLASHMEM void P_show_Instrument_description(int patch_id, int instrument_id, bool editing);
    FLASHMEM void P_show_Sound_number(int instrument_id, bool editing);
    FLASHMEM void P_show_Tone_value(int patch_id, int instrument_id, bool editing);
    FLASHMEM void P_show_Precedence_value(int patch_id, int instrument_id, bool editing);
    FLASHMEM void P_show_Midi_value(int patch_id, int instrument_id, bool editing);
    FLASHMEM void P_show_RootKey_value(int patch_id, int instrument_id, bool editing);
    FLASHMEM void P_show_FromKey_value(int patch_id, int instrument_id, bool editing);
    FLASHMEM void P_show_ToKey_value(int patch_id, int instrument_id, bool editing);
    FLASHMEM void P_show_Pan_value(int patch_id, int instrument_id, bool editing);
    FLASHMEM void P_show_Gain_value(int patch_id, int instrument_id, bool editing);
    FLASHMEM void P_show_TuningTone_instrument(int patch_id);
    FLASHMEM void P_show_gain_TuningTone(int patch_id);
};
