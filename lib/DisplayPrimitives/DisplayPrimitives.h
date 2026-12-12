/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <ILI9341_t3n.h>
#include "GraphicElements.h"
#include "GlobalDisplay.h"

void Cancel_text_reset_cursor(const int X, const int Y, const int N);
void Cancel_text(const int X, const int Y, const int N);

// Bounds of one editable value in the display's fixed-width font.
class TextFrame
{
private:
    uint16_t x = 0;
    uint8_t y = 0;
    uint8_t chars = 0;
    bool selected = false;
    bool compact = false;
    void Draw(bool show) const;

public:
    uint8_t Width() const { return chars; }
    void Begin();
    void End();
    void Show(bool show, bool compact_height = false);
};

// canvas Y-positions on display
static constexpr int X_WAVEBOARD_LEFT = 5;
static constexpr int WAVE_MAX = 122;
static constexpr int WAVEBOARD_WIDTH = 310;
static constexpr float WAVEBOARD_WIDTH_F = 310.0;
static constexpr int WAVEBOARD_HEIGHT = 97; // deve essere DISPARI
static constexpr int Y_FOOTER_TEXT = WAVEBOARD_HEIGHT - 12;

// wave Y-positions on canvas
static constexpr int CANVAS_WAVE_MIN = WAVEBOARD_HEIGHT - 1;
static constexpr int CANVAS_WAVE_0 = CANVAS_WAVE_MIN / 2;

// Top-left coordinates for centering an element on the 320 x 240 display.
int Centered_element_left(const int width); // Return the horizontal origin for centering an element on the display.

int Centered_element_top(const int height); // Return the vertical origin for centering an element on the display.

// Align popup centers with the waveform canvas instead of the whole display.
static constexpr int WAVE_POPUP_Y_OFFSET = WAVE_MAX - (240 - WAVEBOARD_HEIGHT) / 2;

// conversion
int display_coordinate_y(const float row);
int display_coordinate_x(const float col);

// frame
static constexpr float Frame_heigh = 15;
void Frame_by_col_row(const float col, const float row, const int chars, const bool show);
void Frame_by_col_row(const float col, const float row, const int chars, const float high, const bool show);
void Frame_by_pixels(const int X, const int Y, const int chars, const bool show);
void Frame_by_pixels_on_RED(const int X, const int Y, const int chars, const bool show);
void Frame_by_pixels(const int X, const int Y, const int chars, const float high, const bool show);
void Confirm_frame_on_GREEN(int X, int Y, int chars, bool print, uint16_t frame_color = ILI9341_BLACK);
void Confirm_frame_on_RED(int X, int Y, int chars, bool print);

void Show_measure_unit(const char *what, const int lenght);
void Delete_text_row(const float row); // delete text row

void Show_popup_text(const char *const *lines, size_t line_count, uint16_t text_color, uint16_t filler_color, int y_offset = 0);

// Vertical popup offset in pixels: negative moves up, positive moves down.
void Show_popup_text(const char *text, uint16_t text_color, uint16_t filler_color, int y_offset = 0);
void Show_popup_text(const char *first_line, const char *second_line, uint16_t text_color, uint16_t filler_color, int y_offset = 0);
void Show_popup_text_tight(const char *first_line, const char *second_line, uint16_t text_color, uint16_t filler_color, int y_offset);
void Backgorund_red(const float col, const float row, const int chars);
