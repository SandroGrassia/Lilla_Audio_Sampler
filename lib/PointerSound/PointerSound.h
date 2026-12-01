/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include "config.h"
#include "SharedSound.h"
#include "DisplayPrimitives.h"
#include "GlobalDisplaySound.h"

/*
enum S_field_name
{
    field_S_Menu,
    field_S_Value
};
static constexpr int S_menu_elements = 3;
static constexpr int S_value_names = 11;
enum S_value_name
{
    value_S_File,
    value_S_Midi,
    value_S_Pitch,
    value_S_Gain,
    value_S_Pan,
    value_S_Attack,
    value_S_Decay,
    value_S_Sustain,
    value_S_Release,
    value_S_PlayMode,
    value_S_Noclick
};

struct S_field_description_struct
{
    S_field_name field_name;
    int menu_element;           // in case of field_S_Menu
    S_value_name value_element; // in case of field_S_Value
};
*/


class PointerSound
{
private:
    S_field_description_struct pointer;
    FLASHMEM void Print_pointer_description(void);

public:
    PointerSound() {}

    FLASHMEM void Set_pointer_to_file(const int S_menu_max);
    FLASHMEM void Set_pointer_to_first_menu_element(void);
    FLASHMEM void Set_pointer_to_menu_element(int position);
    FLASHMEM void Move_pointer(const int value, const int S_menu_max, bool slide_visible = false);

    // Restore a valid selection after the Sound page is redrawn for another instrument.
    FLASHMEM void Restore_pointer(int S_menu_max, bool slide_visible);
    void Display_pointer(void);
    S_field_description_struct Get_pointer(void);
};
