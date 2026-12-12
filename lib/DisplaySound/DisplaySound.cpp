#include "SdSoundSource.h"

/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "DisplaySound.h"
#include "SharedMixer.h"
#include "SharedSampler.h"
#include <math.h>

FLASHMEM void DisplaySound::Show_pointer_frame(S_field_description_struct description, bool show)
{
    switch (description.field_name)
    {
    case field_S_Menu:
        if (show && S_column_menu_element[description.menu_element] == 255)
        {
            // Keep as many preceding entries visible as fit alongside the selected menu item.
            menu_first_visible = description.menu_element;
            int visible_width = S_dimension_voice_menu[S_element_menu[menu_first_visible]];
            while (menu_first_visible > 0)
            {
                const int previous_width = S_dimension_voice_menu[S_element_menu[menu_first_visible - 1]] + 1;
                if (visible_width + previous_width > 52)
                {
                    break;
                }
                visible_width += previous_width;
                --menu_first_visible;
            }

            Show_SOUND_menu();
        }
        if (S_column_menu_element[description.menu_element] == 255)
        {
            break;
        }
        Frame_by_col_row(S_column_menu_element[description.menu_element], S_row_menu, S_dimension_voice_menu[S_element_menu[description.menu_element]], show);
        break;

    case field_S_Value:
        value_frame[description.value_element].Show(show);
        break;
    }
}

FLASHMEM void DisplaySound::Show_SOUND_page(int patch_id, int instrument_id)
{
    // The page redraw removes the previous selection.
    for (auto &frame : value_frame)
    {
        frame = {};
    }

    source_notice_file = -1;
    source_notice_visible = false;
    tft.fillScreen(ILI9341_BLACK);

    if (Lilla_state_0 == DIRECT_SAMPLING)
    {
        tft.setCursor(display_coordinate_x(0), display_coordinate_y(0));
        tft.setTextColor(TEXT_COLOR);
        tft.print("SAMPLER");
    }
    else if (Lilla_state_0 == MIDI_LOOP)
    {
        Display_MidiLoop.Show_MIDI_LOOP();
    }
    else
    {
        Display_Common.P_show_PERFORMANCE_title();
    }

    // Show the patch or recording identity beside the selected sound.
    tft.setCursor(display_coordinate_x(23), display_coordinate_y(0));
    tft.setTextColor(TEXT_COLOR);
    tft.print(Lilla_state_0 == DIRECT_SAMPLING ? "REC" : "PATCH");
    tft.setCursor(display_coordinate_x(S_column_row_Patch[0]), display_coordinate_y(S_column_row_Patch[1]));
    tft.setTextColor(ILI9341_WHITE);
    tft.print(Lilla_state_0 == DIRECT_SAMPLING ? recording : Patch_id);

    // Label the selected sound immediately after its activity LED.
    tft.setCursor(display_coordinate_x(15), display_coordinate_y(0));
    tft.setTextColor(TEXT_COLOR);
    tft.print("SOUND");
    tft.setCursor(display_coordinate_x(S_column_row_Sound[0]), display_coordinate_y(S_column_row_Sound[1]));
    tft.setTextColor(ILI9341_WHITE);
    tft.print(instrument_id + 1);

    // Reserve the remaining header width for the source filename.
    tft.setCursor(display_coordinate_x(33), display_coordinate_y(0));
    tft.setTextColor(TEXT_COLOR);
    tft.print("FILE");
    Show_File_value(instrument_id);

    Display_Common.Show_all_effects();

    // Show playback gain with its editable value.
    tft.setCursor(display_coordinate_x(0), display_coordinate_y(4.9));
    tft.setTextColor(TEXT_COLOR);
    tft.print("GAIN");
    Show_Gain_value(patch_id, instrument_id);

    // Show the sound tuning ratio.
    tft.setCursor(display_coordinate_x(18), display_coordinate_y(4.9));
    tft.setTextColor(TEXT_COLOR);
    tft.print("PITCH");
    Show_Pitch_value(instrument_id);

    // Show the stereo pan position.
    tft.setCursor(display_coordinate_x(31), display_coordinate_y(4.9));
    tft.setTextColor(TEXT_COLOR);
    tft.print("PAN");
    Show_Pan_value(instrument_id);

    // Show the MIDI channel at the right edge of the playback row.
    tft.setCursor(display_coordinate_x(41), display_coordinate_y(4.9));
    tft.setTextColor(TEXT_COLOR);
    tft.print("MIDI_CH");
    Show_Midi_channel_value(instrument_id);

    // Show the attack setting at the start of the envelope row.
    tft.setCursor(display_coordinate_x(0), display_coordinate_y(5.9));
    tft.setTextColor(TEXT_COLOR);
    tft.print("ATT");
    Show_Attack_value(instrument_id);

    // Show the envelope decay time.
    tft.setCursor(display_coordinate_x(18), display_coordinate_y(5.9));
    tft.setTextColor(TEXT_COLOR);
    tft.print("DEC");
    Show_Decay_value(instrument_id);

    // Show the envelope sustain level.
    tft.setCursor(display_coordinate_x(31), display_coordinate_y(5.9));
    tft.setTextColor(TEXT_COLOR);
    tft.print("SUS");
    Show_Sustain_value(instrument_id);

    // Show the release setting at the right edge of the envelope row.
    tft.setCursor(display_coordinate_x(41), display_coordinate_y(5.9));
    tft.setTextColor(TEXT_COLOR);
    tft.print("REL");
    Show_Release_value(instrument_id);

    // Show playback mode before any conditional SLIDE controls.
    tft.setCursor(display_coordinate_x(0), display_coordinate_y(6.9));
    tft.setTextColor(TEXT_COLOR);
    tft.print("PLAY MODE");
    Show_Play_mode_value(instrument_id);

    // Show the NoClick setting at the right edge of the loop row.
    tft.setCursor(display_coordinate_x(41), display_coordinate_y(6.9));
    tft.setTextColor(TEXT_COLOR);
    tft.print("NOCLK");
    Show_Noclick_value(instrument_id, true);

    tft.setCursor(display_coordinate_x(0), display_coordinate_y(15));
    tft.setTextColor(TEXT_COLOR);
    tft.print("TRIM STEP");
    Show_Trim_step_value();

    tft.setCursor(display_coordinate_x(37), display_coordinate_y(15));
    tft.setTextColor(TEXT_COLOR);
    tft.print("MAX PITCH");
    Show_players_Pitch_max_value(instrument_id);
}

FLASHMEM void DisplaySound::Show_SOUND_menu(void)
{
    int count = 0;
    int total_width = 0;
    for (int element = 0; element < S_menu_elements; ++element)
    {
        if (S_Menu[element])
        {
            S_element_menu[count] = static_cast<S_menu_elements_name>(element);
            S_position_menu[element] = count;
            S_column_menu_element[count] = 255;
            total_width += S_dimension_voice_menu[element] + 1;
            ++count;
        }
    }
    if (total_width <= 53 || menu_first_visible >= count)
    {
        menu_first_visible = 0;
    }
    tft.fillRect(0, display_coordinate_y(S_row_menu) - 4, 320, 15, ILI9341_BLACK);
    int column = 0;
    for (int position = menu_first_visible; position < count; ++position)
    {
        const int element = S_element_menu[position];
        if (column + S_dimension_voice_menu[element] > 52)
        {
            break;
        }
        S_column_menu_element[position] = column;
        tft.setCursor(display_coordinate_x(column), display_coordinate_y(S_row_menu));
        tft.setTextColor(MENU_COLOR);
        tft.print(S_menu_char[element]);
        column += S_dimension_voice_menu[element] + 1;
    }
}

FLASHMEM void DisplaySound::Show_Attack_value(int instrument_id)
{
    Cancel_text_reset_cursor(display_coordinate_x(S_column_row_value_element[value_S_Attack][0]), display_coordinate_y(S_column_row_value_element[value_S_Attack][1]), S_chars_Attack);
    value_frame[value_S_Attack].Begin();
    tft.setTextColor(ILI9341_YELLOW);

    switch (Preset[instrument_id].attack_type)
    {
    case 0:
        tft.print("SLOW "); // Slow
        break;

    case 1:
        tft.print("FAST "); // Fast
        break;

    default:
        break;
    }

    tft.print(Preset[instrument_id].attack, 2);
    Show_measure_unit("sec", 3);
    value_frame[value_S_Attack].End();
}

FLASHMEM void DisplaySound::Show_Decay_value(int instrument_id)
{
    Cancel_text_reset_cursor(display_coordinate_x(S_column_row_value_element[value_S_Decay][0]), display_coordinate_y(S_column_row_value_element[value_S_Decay][1]), S_chars_Decay);
    value_frame[value_S_Decay].Begin();
    tft.setTextColor(ILI9341_YELLOW);
    tft.print(Preset[instrument_id].decay, 2);
    Show_measure_unit("sec", 3);
    value_frame[value_S_Decay].End();
}

FLASHMEM void DisplaySound::Show_Sustain_value(int instrument_id)
{
    Cancel_text_reset_cursor(display_coordinate_x(S_column_row_value_element[value_S_Sustain][0]), display_coordinate_y(S_column_row_value_element[value_S_Sustain][1]), S_chars_Sustain);
    value_frame[value_S_Sustain].Begin();
    tft.setTextColor(ILI9341_YELLOW);
    tft.print(Preset[instrument_id].sustain * 100, 0);
    Show_measure_unit("%", 1);
    value_frame[value_S_Sustain].End();
}

FLASHMEM void DisplaySound::Show_Release_value(int instrument_id)
{
    Cancel_text_reset_cursor(display_coordinate_x(S_column_row_value_element[value_S_Release][0]), display_coordinate_y(S_column_row_value_element[value_S_Release][1]), S_chars_Release);
    value_frame[value_S_Release].Begin();
    tft.setTextColor(ILI9341_YELLOW);
    tft.print(Preset[instrument_id].release, 1);
    Show_measure_unit("sec", 3);
    value_frame[value_S_Release].End();
}

FLASHMEM void DisplaySound::Show_File_value(int instrument_id)
{
    char audio_filename[NAME_FILE_SIZE];
    Cancel_text_reset_cursor(display_coordinate_x(S_column_row_value_element[value_S_File][0]), display_coordinate_y(S_column_row_value_element[value_S_File][1]), S_chars_File);
    value_frame[value_S_File].Begin();
    tft.setTextColor(ILI9341_YELLOW);
    const uint16_t file = Sound[Get_sound_id(Patch_id, instrument_id)].file;
    const bool sd_source = SdSoundSource::Is_sd(file);
    const char *name = sd_source ? SdSoundSource::Name(file) : Get_file_name(file, audio_filename);
    if (name[0] == 0)
    {
        if (displayed_file == file)
        {
            tft.print(displayed_filename);
        }
        value_frame[value_S_File].End();
        return;
    }
    size_t name_length = strlen(name);
    if (file < FIRST_RECORDING_FILE || sd_source)
    {
        const char *extension = strrchr(name, '.');
        if (extension != nullptr)
        {
            name_length = extension - name;
        }
    }
    if (name_length > S_chars_File)
    {
        name_length = S_chars_File;
    }
    memmove(audio_filename, name, name_length);
    audio_filename[name_length] = 0;
    displayed_file = file;
    memcpy(displayed_filename, audio_filename, name_length + 1);
    tft.print(audio_filename);
    value_frame[value_S_File].End();
}

FLASHMEM void DisplaySound::Show_Midi_channel_value(int instrument_id)
{
    Cancel_text_reset_cursor(display_coordinate_x(S_column_row_value_element[value_S_Midi][0]), display_coordinate_y(S_column_row_value_element[value_S_Midi][1]), S_chars_Midi);
    value_frame[value_S_Midi].Begin();
    tft.setTextColor(ILI9341_WHITE);
    tft.print(Preset[instrument_id].midi_channel + 1);
    value_frame[value_S_Midi].End();
}
FLASHMEM void DisplaySound::Show_Pitch_value(int instrument_id)
{
    Cancel_text_reset_cursor(display_coordinate_x(S_column_row_value_element[value_S_Pitch][0]), display_coordinate_y(S_column_row_value_element[value_S_Pitch][1]), S_chars_Pitch);
    value_frame[value_S_Pitch].Begin();
    tft.setTextColor(ILI9341_YELLOW);
    tft.print(Preset[instrument_id].pitch, 3);
    value_frame[value_S_Pitch].End();
}

FLASHMEM void DisplaySound::Show_Gain_value(int patch_id, int instrument_id)
{
    Cancel_text_reset_cursor(display_coordinate_x(S_column_row_value_element[value_S_Gain][0]), display_coordinate_y(S_column_row_value_element[value_S_Gain][1]), S_chars_Gain);
    value_frame[value_S_Gain].Begin();
    tft.setTextColor(ILI9341_YELLOW);
    tft.print(Sound[Get_sound_id(patch_id, instrument_id)].gain / 20.0);
    value_frame[value_S_Gain].End();
}

FLASHMEM void DisplaySound::Show_Pan_value(int instrument_id)
{
    Cancel_text_reset_cursor(display_coordinate_x(S_column_row_value_element[value_S_Pan][0]), display_coordinate_y(S_column_row_value_element[value_S_Pan][1]), S_chars_Pan);
    value_frame[value_S_Pan].Begin();
    tft.setTextColor(ILI9341_YELLOW);

    if (Preset[instrument_id].pan < 0)
    {
        tft.print("L");
    }
    else if (Preset[instrument_id].pan > 0)
    {
        tft.print("R");
    }

    tft.print(abs(Preset[instrument_id].pan));
    value_frame[value_S_Pan].End();
}

FLASHMEM void DisplaySound::Show_Play_mode_value(int instrument_id)
{
    // Separate the once/loop prefix from the direction with one character of spacing.
    Cancel_text_reset_cursor(display_coordinate_x(S_column_row_value_element[value_S_PlayMode][0]), display_coordinate_y(S_column_row_value_element[value_S_PlayMode][1]), S_chars_PlayMode);
    value_frame[value_S_PlayMode].Begin();
    tft.setTextColor(ILI9341_YELLOW);
    tft.print(loop_mode[Preset[instrument_id].mode]);
    tft.print(" ");
    tft.print(name_mode[Preset[instrument_id].mode]);
    value_frame[value_S_PlayMode].End();
    Show_Slide_value(instrument_id);
}

FLASHMEM void DisplaySound::Show_Slide_value(int instrument_id)
{
    Cancel_text_reset_cursor(display_coordinate_x(S_column_row_Pitch[0]), display_coordinate_y(6.9), 12);
    if (Preset[instrument_id].mode == LOOP_FWD || Preset[instrument_id].mode == LOOP_REV)
    {
        tft.setTextColor(TEXT_COLOR);
        tft.print("SLIDE");
        tft.setCursor(display_coordinate_x(S_column_row_Slide[0]), display_coordinate_y(S_column_row_Slide[1]));
        value_frame[value_S_Slide].Begin();
        tft.setTextColor(ILI9341_YELLOW);
        if (Preset[instrument_id].slide > 0)
        {
            tft.print("+");
        }
        tft.print(Preset[instrument_id].slide);
        value_frame[value_S_Slide].End();
    }
}

FLASHMEM void DisplaySound::Show_Noclick_value(int instrument_id, bool value)
{
    Cancel_text_reset_cursor(display_coordinate_x(S_column_row_value_element[value_S_Noclick][0]), display_coordinate_y(S_column_row_value_element[value_S_Noclick][1]), S_chars_NoClick);
    value_frame[value_S_Noclick].Begin();
    tft.setTextColor(value ? ILI9341_YELLOW : ILI9341_WHITE);
    tft.print(Preset[instrument_id].Noclick);
    Show_measure_unit("S", 1);
    value_frame[value_S_Noclick].End();
}

FLASHMEM void DisplaySound::Show_Trim_step_value(void)
{
    Cancel_text_reset_cursor(display_coordinate_x(9.5), display_coordinate_y(15), 6);
    tft.setTextColor(ILI9341_YELLOW);

    switch (trim_speed)
    {
    case 0:
        tft.print("1");
        break;

    case 1:
        tft.print("10");
        break;

    case 2:
        tft.print("100");
        break;

    case 3:
        tft.print("1K");
        break;

    case 4:
        tft.print("10K");
        break;

    case 5:
        tft.print("TOT/16");
        break;

    default:
        break;
    }
}

FLASHMEM void DisplaySound::Show_players_Pitch_max_value(int instrument_id) // max pitch related to which media is read
{
    Cancel_text_reset_cursor(display_coordinate_x(46.5), display_coordinate_y(15), 5);
    tft.setTextColor(ILI9341_WHITE);

    const auto &preset = Preset[instrument_id];
    const bool live = preset.file >= FIRST_LIVE_SAMPLING_FILE && !SdSoundSource::Is_sd(preset.file);
    const float max_pitch = preset.file == SdSoundSource::PREVIEW ? 8.0f : Playback_pitch_limit(preset.use_Wavetable, preset.source.storage == Psram, live);
    const int max_pitch_semitones = static_cast<int>(floorf(12.0f * log2f(max_pitch)));
    if (max_pitch_semitones >= 0)
    {
        tft.print("+");
    }
    tft.print(max_pitch_semitones);
    tft.print("st");
}

FLASHMEM void DisplaySound::Show_source_notice(int file, bool restart)
{
    const bool sd_source = SdSoundSource::Is_sd(file);
    const uint8_t reason = sd_source ? 3 + static_cast<uint8_t>(SdSoundSource::Diagnose(file)) : (S_flash_first < 0 ? 1 : 2);
    if (restart || source_notice_file != file || source_notice_reason != reason)
    {
        source_notice_file = file;
        source_notice_reason = reason;
        source_notice_started = millis();
        source_notice_visible = true;
    }
    if (source_notice_visible)
    {
        const char *problem = "";
        const char *action = "";
        switch (reason)
        {
        case 1:
            problem = "NO AUDIO FILES IN FLASH";
            action = "SETUP: IMPORT AUDIO FILES";
            break;

        case 2:
            problem = "SOUND FILE MISSING FROM FLASH";
            action = "SETUP: IMPORT THE REQUIRED FILE";
            break;

        case 3:
            problem = "SD CARD NOT INSERTED";
            action = "INSERT THE SD CARD";
            break;

        case 4:
            problem = "NO CONVERTED AUDIO FILES ON SD";
            action = "SETUP: READ SD AUDIO FILES";
            break;

        case 5:
            problem = "SOUND SD REFERENCE UNAVAILABLE";
            action = "RESTORE ORIGINAL SD OR RESELECT FILE";
            break;

        case 6:
            problem = "SOUND FILE MISSING FROM SD";
            action = "SETUP: CONVERT THE REQUIRED FILE";
            break;

        case 7:
            problem = "SD AUDIO COULD NOT BE LOADED";
            action = "CHECK SD FILES AND RESELECT FILE";
            break;
        }
        Show_popup_text(problem, action, ILI9341_WHITE, ILI9341_RED, WAVE_POPUP_Y_OFFSET);
    }
}

FLASHMEM void DisplaySound::Show_read_sd_notice()
{
    source_notice_file = -1;
    source_notice_reason = 8;
    source_notice_started = millis();
    source_notice_visible = true;
    Show_popup_text("PLEASE READ SD AUDIO FILES", ILI9341_WHITE, ILI9341_RED, WAVE_POPUP_Y_OFFSET);
}

void DisplaySound::Update_source_notice(int instrument_id)
{
    if (source_notice_visible && static_cast<uint32_t>(millis() - source_notice_started) >= 4500u)
    {
        source_notice_visible = false;
        Show_wave(instrument_id, false);
    }
}

void DisplaySound::Show_wave(int instrument_id, bool show_notice)
{
    const int selected_file = Sound[Get_sound_id(Patch_id, instrument_id)].file;
    const bool no_repository = Lilla_state_0 != DIRECT_SAMPLING && S_flash_first < 0 && S_sd_files == 0 && !SdSoundSource::Is_sd(selected_file);
    if (no_repository || !Preset[instrument_id].active)
    {
        canvas.fillRect(0, 0, WAVEBOARD_WIDTH, WAVEBOARD_HEIGHT, WAVE_BOARD_COLOR);
        tft.writeRect(X_WAVEBOARD_LEFT, WAVE_MAX, canvas.width(), canvas.height(), canvas.getBuffer());
        if (show_notice)
        {
            Show_source_notice(selected_file, false);
        }
        return;
    }
    source_notice_file = -1;
    source_notice_visible = false;

    // Active sound routed to the selected instrument.
    auto sound_id_local = Get_sound_id(Patch_id, instrument_id);

    // Upper sample, lower sample, and previous Y position on the canvas.
    int yp, yn, y0;

    // Width of the no-click curtain drawn at both waveform edges.
    int NC_A;

    // Two 620-sample envelopes used for waveform rendering.
    int16_t *X = Info.Sound_620_samples_array(Preset[instrument_id].file, Preset[instrument_id].A, Preset[instrument_id].B, Preset[instrument_id].source);

    // Gain scaling applied to the displayed waveform amplitude.
    float volume_float = Volume_float[Sound[sound_id_local].gain];

    NC_A = ((WAVEBOARD_WIDTH * (Preset[instrument_id].Noclick < Noclick_max ? Preset[instrument_id].Noclick : Noclick_max)) / (Preset[instrument_id].B > Preset[instrument_id].A ? Preset[instrument_id].B - Preset[instrument_id].A : 1));

    if (NC_A == 0 && (Preset[instrument_id].Noclick > 0))
    {
        NC_A = 1;
    }

    // Start position of the right no-click curtain.
    int NC_B = WAVEBOARD_WIDTH - NC_A;

    // Previous x coordinate used to connect waveform segments.
    int wave_pixel_0 = 0;
    y0 = CANVAS_WAVE_0;                // central position

    // tft.fillRect(uint16_t x0, uint16_t y0, uint16_t w, uint16_t h, uint16_t color);
    canvas.fillRect(0, 0, WAVEBOARD_WIDTH, WAVEBOARD_HEIGHT, WAVE_BOARD_COLOR);
    canvas.fillRect(0, 0, NC_A, WAVEBOARD_HEIGHT, CURTAIN_NOCLICK_COLOR);
    canvas.fillRect(NC_B, 0, NC_A, WAVEBOARD_HEIGHT, CURTAIN_NOCLICK_COLOR);

    for (auto wave_pixel = 0; wave_pixel < WAVEBOARD_WIDTH; ++wave_pixel)
    {
        // 16bits>>11 = 5bits from -16 to +15
        yp = CANVAS_WAVE_0 - (*(X + wave_pixel) >> 10) * volume_float; // MAXIMUM delta 32*4 = 128  (−32768 <= int16_t <= +32767)
        yn = CANVAS_WAVE_0 - (*(X + wave_pixel + WAVEBOARD_WIDTH) >> 10) * volume_float;

        if (yp == CANVAS_WAVE_0 && yn == CANVAS_WAVE_0)
        {
            if (wave_pixel == 0)
            {
                canvas.drawPixel(0, yp, WAVE_COLOR);
            }
            else
            {
                canvas.drawLine(wave_pixel_0, y0, wave_pixel, CANVAS_WAVE_0, WAVE_COLOR);
                wave_pixel_0 = wave_pixel;
                y0 = yp;
            }
        }

        else if (yp < CANVAS_WAVE_0 && yn == CANVAS_WAVE_0)
        {
            if (wave_pixel > 0)
            {
                canvas.drawLine(wave_pixel_0, y0, wave_pixel, yp, WAVE_COLOR);
            }
            else
            {
                canvas.drawPixel(0, yp, WAVE_COLOR);
            }

            wave_pixel_0 = wave_pixel;
            y0 = yp;
        }

        else if (yp == CANVAS_WAVE_0 && yn > CANVAS_WAVE_0)
        {
            if (wave_pixel > 0)
            {
                canvas.drawLine(wave_pixel_0, y0, wave_pixel, yn, WAVE_COLOR);
            }
            else
            {
                canvas.drawPixel(0, yn, WAVE_COLOR);
            }

            wave_pixel_0 = wave_pixel;
            y0 = yn;
        }
        else if (yp < CANVAS_WAVE_0 && yn > CANVAS_WAVE_0)
        {
            if (wave_pixel > 0)
            {
                canvas.drawLine(wave_pixel_0, y0, wave_pixel, yn, WAVE_COLOR);
                canvas.drawLine(wave_pixel, yp, wave_pixel, yn, WAVE_COLOR);
            }
            else
            {
                canvas.drawLine(0, yp, 0, yn, WAVE_COLOR);
            }

            wave_pixel_0 = wave_pixel;
            y0 = yn;
        }
    }

    if (SdSoundSource::Is_sd(selected_file))
    {
        char name[51];
        snprintf(name, sizeof(name), "%s", SdSoundSource::Name(selected_file));
        canvas.setCursor(0, 0);
        canvas.setTextColor(ILI9341_YELLOW);
        canvas.print(name);
    }
    if (solo_flag)
    {
        canvas.setCursor(display_coordinate_x(21) + 5, display_coordinate_y(0));
        canvas.setTextColor(ILI9341_YELLOW);
        canvas.print("* SOLO *");
    }

    canvas.setTextColor(TEXT_COLOR);
    canvas.setCursor(display_coordinate_x(0), Y_FOOTER_TEXT);
    canvas.print("FROM");
    canvas.setTextColor((slicing_mode ? ILI9341_WHITE : ILI9341_YELLOW));
    canvas.setCursor(display_coordinate_x(4.5), Y_FOOTER_TEXT);
    canvas.setTextColor(ILI9341_YELLOW);
    canvas.print(Preset[instrument_id].A);
    canvas.setTextColor(ILI9341_ORANGE);
    canvas.print("S");

    canvas.setTextColor(TEXT_COLOR);
    canvas.setCursor(display_coordinate_x(21), Y_FOOTER_TEXT);
    canvas.print("TOT");
    canvas.setTextColor((slicing_mode ? ILI9341_WHITE : ILI9341_YELLOW));
    canvas.setCursor(display_coordinate_x(24.5), Y_FOOTER_TEXT);

    // Duration of the selected slice in seconds (pitch = 1).
    float time = (Preset[instrument_id].B - Preset[instrument_id].A + 1) / 44100.0f;

    if (time > 1.0)
    {
        canvas.print(time, 2);
        canvas.setTextColor(ILI9341_ORANGE);
        canvas.print("sec");
    }

    else
    {
        canvas.print(time * 1000.0, 2);
        canvas.setTextColor(ILI9341_ORANGE);
        canvas.print("ms");
    }

    if (slicing_mode) // FIRST/LAST
    {
        String Value = String(Preset[instrument_id].B, DEC);
        canvas.setCursor(display_coordinate_x(46 - Value.length() - 1), Y_FOOTER_TEXT);
        canvas.setTextColor(TEXT_COLOR);
        canvas.print("TO");
        canvas.setCursor(display_coordinate_x(48.5 - Value.length() - 1), Y_FOOTER_TEXT);
        canvas.setTextColor(ILI9341_YELLOW);
        canvas.print(Value);
        canvas.setTextColor(ILI9341_ORANGE);
        canvas.print("S");
    }

    else // Window fissa: FIRST/WINDOW
    {
        String Value = String(Preset[instrument_id].B - Preset[instrument_id].A + 1, DEC);
        canvas.setCursor(display_coordinate_x(45 - Value.length() - 1), Y_FOOTER_TEXT);
        canvas.setTextColor(TEXT_COLOR);
        canvas.print("SLICE");
        canvas.setCursor(display_coordinate_x(50.5 - Value.length() - 1), Y_FOOTER_TEXT);
        canvas.setTextColor(ILI9341_YELLOW);
        canvas.print(Value);
        canvas.setTextColor(ILI9341_ORANGE);
        canvas.print("S");
    }

    tft.writeRect(X_WAVEBOARD_LEFT, WAVE_MAX, canvas.width(), canvas.height(), canvas.getBuffer());
}

void DisplaySound::Led_SOUND_EDIT_instrument(int instrument_id, bool on)
{
    // Keep active and inactive LED drawings aligned before the SOUND label.
    if (on)
    {
        tft.drawBitmap(display_coordinate_x(14) - 4, display_coordinate_y(0), led_pic, 8, 8, (MX_mute[instrument_id] ? RED_ON : GREEN_ON));
    }
    else
    {
        tft.drawBitmap(display_coordinate_x(14) - 4, display_coordinate_y(0), led_pic, 8, 8, (MX_mute[instrument_id] ? RED_OFF : GREEN_OFF));
    }
    return;
}
