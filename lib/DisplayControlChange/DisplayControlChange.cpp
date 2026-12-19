/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "DisplayControlChange.h"
#include "SharedElements.h"

FLASHMEM void DisplayControlChange::CC_show_ControlChange_page(void)
{
    // The page redraw removes the previous selection.
    for (auto &frame : gain_frame)
    {
        frame = {};
    }
    volume_frame = {};
    filter_frame = {};

    // Draw the page title in white on a red background sized to its text.
    tft.fillScreen(ILI9341_BLACK);
    Backgorund_red(CC_column_row_Title[0], CC_column_row_Title[1], sizeof("CONTROL CHANGE ASSIGNMENT") - 1);
    tft.setCursor(display_coordinate_x(CC_column_row_Title[0]), display_coordinate_y(CC_column_row_Title[1]));
    tft.setTextColor(ILI9341_WHITE);
    tft.print("CONTROL CHANGE ASSIGNMENT");

    tft.setCursor(display_coordinate_x(CC_column_row_Return[0]), display_coordinate_y(CC_column_row_Return[1]));
    tft.setTextColor(MENU_COLOR);
    tft.print("RETURN");

    tft.setTextColor(TEXT_COLOR);
    for (int instrument = 0; instrument < INSTRUMENTS; ++instrument)
    {
        tft.setCursor(display_coordinate_x(CC_column_label), display_coordinate_y(CC_column_row_FirstSoundGain[1] + instrument * CC_sound_row_step));
        tft.print("GAIN SOUND ");
        tft.print(instrument + 1);
    }
    tft.setCursor(display_coordinate_x(CC_column_label), display_coordinate_y(CC_column_row_LowpassFilter[1]));
    tft.print("LPF CUTOFF");
    tft.setCursor(display_coordinate_x(CC_column_label), display_coordinate_y(CC_column_row_LineOutVolume[1]));
    tft.print("LINE OUT VOLUME");
}

FLASHMEM void DisplayControlChange::CC_show_all_sound_gains(void)
{
    for (int instrument = 0; instrument < INSTRUMENTS; ++instrument)
    {
        CC_show_sound_gain(instrument);
    }
}

FLASHMEM void DisplayControlChange::CC_show_sound_gain(int instrument)
{
    Cancel_text_reset_cursor(display_coordinate_x(CC_column_row_FirstSoundGain[0]), display_coordinate_y(CC_column_row_FirstSoundGain[1] + instrument * CC_sound_row_step), CC_chars_Value);
    gain_frame[instrument].Begin();
    tft.setTextColor(ILI9341_YELLOW);
    if constexpr (FIXED_SOUND_CC)
    {
        tft.print(SOUND_VOLUME_CC);
    }
    else if (CC_Sound_gain[instrument] > 0)
    {
        tft.print(CC_Sound_gain[instrument]);
    }
    else
    {
        tft.print("-");
    }
    gain_frame[instrument].End();
}

FLASHMEM void DisplayControlChange::CC_show_lowpass_filter_value(void)
{
    Cancel_text_reset_cursor(display_coordinate_x(CC_column_row_LowpassFilter[0]), display_coordinate_y(CC_column_row_LowpassFilter[1]), CC_chars_Value);
    filter_frame.Begin();
    tft.setTextColor(ILI9341_YELLOW);
    if (CC_lowpass_filter_value > 0)
    {
        tft.print(CC_lowpass_filter_value);
    }
    else
    {
        tft.print("-");
    }
    filter_frame.End();
}

FLASHMEM void DisplayControlChange::CC_show_line_out_volume(void)
{
    Cancel_text_reset_cursor(display_coordinate_x(CC_column_row_LineOutVolume[0]), display_coordinate_y(CC_column_row_LineOutVolume[1]), CC_chars_Value);
    volume_frame.Begin();
    tft.setTextColor(ILI9341_YELLOW);
    if (CC_line_out_volume > 0)
    {
        tft.print(CC_line_out_volume);
    }
    else
    {
        tft.print("-");
    }
    volume_frame.End();
}

FLASHMEM void DisplayControlChange::Show_pointer_frame(CC_field_description_struct description, bool show)
{
    switch (description.field_name)
    {
    case field_CC_Return:
        Frame_by_col_row(CC_column_row_Return[0], CC_column_row_Return[1], CC_chars_Return, show);
        break;

    case field_CC_SoundGain:
        gain_frame[description.instrument].Show(show);
        break;

    case field_CC_LineOutVolume:
        volume_frame.Show(show);
        break;

    case field_CC_LowpassFilter:
        filter_frame.Show(show);
        break;
    }
}
