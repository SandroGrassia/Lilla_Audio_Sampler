/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <ILI9341_t3n.h>
#include "DisplayPrimitives.h"
#include "SharedElements.h"
#include "SharedLoop.h"
#include "SharedPerformance.h"
#include "GlobalInfoMaster.h"
#include "GraphicElements.h"
#include "GlobalDisplayCommon.h"

// Handles all display rendering for the MIDI Loop page on the ILI9341 TFT.

class DisplayMidiLoop
{
private:
    // Last printed bounds of selectable text on this page.
    TextFrame track_frame[TRACKS][value_LOOP_delete + 1];

    int delete_confirmation_track = -1;
    int popup_text_length = 11; // Character width of the currently displayed timed notice.
    bool save_failed_visible = false;
    uint32_t save_failed_started_ms = 0;
    static constexpr int Loop_sound_id_column = 5;
    static constexpr int Loop_sound_id_to_track_1_distance = 7;

public:
    static constexpr int Loop_track1_column = Loop_sound_id_column + Loop_sound_id_to_track_1_distance;

private:
    static constexpr int Loop_column_row_LOOP[2] = {18, 0};
    static constexpr int Loop_column_row_PATCH[2] = {30, 0};
    static constexpr int Loop_column_row_VOLUME[2] = {41, 0};

    static constexpr int Loop_column_row_loop[2] = {23, 0};
    static constexpr int Loop_column_row_patch[2] = {36, 0};
    static constexpr float Loop_column_row_volume[2] = {47.5, 0};
    static constexpr int Loop_column_row_total_time[2] = {Loop_track1_column + 9, 4};

    static constexpr int Loop_column_tracks_distance = 10;

    static const int Loop_chars_total_time = 7;
    static const int Loop_chars_loop = 3;
    static const int Loop_chars_patch = 3;
    static const int Loop_chars_volume = 4;

    static const int Loop_chars_metro = 5;
    static const int Loop_chars_track_number = 5;
    static constexpr int Loop_chars_recording = sizeof("1_L1") - 1;
    static const int Loop_chars_delete = 6;
    static const int Loop_chars_shift = 5;
    static const int Loop_chars_transpose = 6;
    static const int Loop_chars_level = 5;
    static const int Loop_chars_sound = 5;

    static constexpr int Loop_column_row_METRO[2] = {Loop_sound_id_column + 1 - Loop_chars_metro, 4};
    static constexpr int Loop_column_row_TRACK[2] = {Loop_sound_id_column + 1 - Loop_chars_track_number, 5};
    static constexpr int Loop_column_row_DELETE[2] = {Loop_sound_id_column + 1 - Loop_chars_delete, 6};
    static constexpr int Loop_column_row_SHIFT[2] = {Loop_sound_id_column + 1 - Loop_chars_shift, 8};
    static constexpr int Loop_column_row_TRANSP[2] = {Loop_sound_id_column + 1 - Loop_chars_transpose, 9};
    static constexpr int Loop_column_row_LEVEL[2] = {Loop_sound_id_column + 1 - Loop_chars_level, 7};
    static constexpr float Loop_column_row_SOUND[2] = {Loop_sound_id_column + 1 - Loop_chars_sound, 9.8};

    static constexpr int Loop_column_row_track[TRACKS][2] = {
        {Loop_track1_column, 5},
        {Loop_track1_column + Loop_column_tracks_distance, 5},
        {Loop_track1_column + 2 * Loop_column_tracks_distance, 5},
        {Loop_track1_column + 3 * Loop_column_tracks_distance, 5},
    };
    static constexpr int Loop_column_row_slide[TRACKS][2] = {
        {Loop_track1_column, 8},
        {Loop_track1_column + Loop_column_tracks_distance, 8},
        {Loop_track1_column + 2 * Loop_column_tracks_distance, 8},
        {Loop_track1_column + 3 * Loop_column_tracks_distance, 8},
    };
    static constexpr int Loop_column_row_pitch[TRACKS][2] = {
        {Loop_track1_column, 9},
        {Loop_track1_column + Loop_column_tracks_distance, 9},
        {Loop_track1_column + 2 * Loop_column_tracks_distance, 9},
        {Loop_track1_column + 3 * Loop_column_tracks_distance, 9},
    };
    static constexpr int Loop_column_row_level[TRACKS][2] = {
        {Loop_track1_column, 7},
        {Loop_track1_column + Loop_column_tracks_distance, 7},
        {Loop_track1_column + 2 * Loop_column_tracks_distance, 7},
        {Loop_track1_column + 3 * Loop_column_tracks_distance, 7},
    };

    static constexpr float Loop_column_row_sound_id_0[2] = {Loop_sound_id_column + 2, 9.8};
    static constexpr float Loop_coefficient_row_sound_id = 0.7; // Sound numbers share the first row and advance by this vertical step.

    static constexpr float Loop_column_row_sound_LED_0[2] = {Loop_track1_column, 9.8};
    static constexpr float Loop_coefficients_column_row_sound_LED[2] = {Loop_column_tracks_distance, 0.7};

public:
    DisplayMidiLoop() {}

    FLASHMEM void Show_Loop_page(void);
    FLASHMEM void Show_loop_id(void);
    void Show_patch_id(void);
    void Show_volume(void);
    FLASHMEM void Show_MIDI_LOOP(void);
    FLASHMEM void Show_track_all_data(const int track);
    FLASHMEM void Loop_total_time(void);
    FLASHMEM void Loop_REC_advice(const int track, const bool on);
    FLASHMEM void Show_track_delete(int track);
    FLASHMEM bool Confirm_track_delete(int track);
    FLASHMEM void Cancel_track_delete(void);
    void Loop_led(const int track, const int instrument_id, const bool on);
    void Loop_led_metronomo(const int Xled, const int Yled, const bool ONled);
    FLASHMEM void Show_menu(void);

    // Show a timed notice when all recording layers are occupied.
    FLASHMEM void Show_layers_full(void);
    FLASHMEM void Show_save_failed(void);

    // True when track data was restored; the caller must redraw the pointer.
    FLASHMEM bool Update_save_failed(void);

    // pointer
    void Loop_show_pointerMenu(const LOOP_menu_element_name pointer, const bool show);
    void Loop_show_pointerTrack(const int track, const LOOP_track_value_name pointer, const bool show);
};
