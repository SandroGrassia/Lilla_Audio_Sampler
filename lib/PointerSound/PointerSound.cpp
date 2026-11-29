/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "PointerSound.h"

FLASHMEM void PointerSound::Set_pointer_to_file(const int S_menu_max)
{
    pointer = {field_S_Value, 0, value_S_File};
    Display_Sound.Show_pointer_frame(pointer, true);

    // Serial.println("PointerSound::Set_pointer_to_file(int S_menu_max) - pointer: ");
    // Print_pointer_description();

}

FLASHMEM void PointerSound::Set_pointer_to_first_menu_element(void)
{
    pointer = {field_S_Menu, 0, value_S_File};
    Display_Sound.Show_pointer_frame(pointer, true);

    // Serial.println("PointerSound::Set_pointer_to_first_menu_element(void) - pointer: ");
    // Print_pointer_description();

}

FLASHMEM void PointerSound::Move_pointer(const int value, const int S_menu_max, bool slide_visible)
{
    const S_value_name last_value = value_S_Noclick;
    Display_Sound.Show_pointer_frame(pointer, false);

    // Wrap between the menu and sound parameters, inserting SLIDE only when it is available.
    switch (pointer.field_name)
    {
    case field_S_Menu:

        if (value == 1)
        {
            if (pointer.menu_element < S_menu_max)
            {
                ++pointer.menu_element;
            }
            else
            {
                pointer = {field_S_Value, 0, value_S_File};
            }
        }

        else if (value == -1)
        {
            if (pointer.menu_element > 0)
            {
                --pointer.menu_element;
            }
            else
            {
                pointer = {field_S_Value, 0, last_value};
            }
        }

        break;

    case field_S_Value:

        if (value == 1)
        {
            if (pointer.value_element == value_S_PlayMode && slide_visible)
            {
                pointer.value_element = value_S_Slide;
            }
            else if (pointer.value_element == value_S_Slide)
            {
                pointer.value_element = value_S_Noclick;
            }
            else if (pointer.value_element != last_value)
            {
                pointer.value_element = static_cast<S_value_name>(pointer.value_element + 1);
            }
            else
            {
                pointer = {field_S_Menu, 0, value_S_File};
            }
        }
        else if (value == -1)
        {
            if (pointer.value_element == value_S_Noclick)
            {
                pointer.value_element = slide_visible ? value_S_Slide : value_S_PlayMode;
            }
            else if (pointer.value_element == value_S_Slide)
            {
                pointer.value_element = value_S_PlayMode;
            }
            else if (pointer.value_element != value_S_File)
            {
                pointer.value_element = static_cast<S_value_name>(pointer.value_element - 1);
            }
            else
            {
                pointer = {field_S_Menu, S_menu_max, value_S_File};
            }
        }
        break;
    }

    Display_Sound.Show_pointer_frame(pointer, true);
    
    //Print_pointer_description();

}

FLASHMEM void PointerSound::Restore_pointer(int S_menu_max, bool slide_visible)
{

    // Keep the selection valid after the menu or SLIDE visibility changes.
    if (pointer.field_name == field_S_Menu && pointer.menu_element > S_menu_max)
    {
        pointer.menu_element = S_menu_max;
    }
    else if (pointer.field_name == field_S_Value && pointer.value_element == value_S_Slide && !slide_visible)
    {
        pointer.value_element = value_S_PlayMode;
    }
    Display_pointer();

}

void PointerSound::Display_pointer(void)
{
    Display_Sound.Show_pointer_frame(pointer, true);

}

S_field_description_struct PointerSound::Get_pointer(void)
{
    return pointer;

}

FLASHMEM void PointerSound::Print_pointer_description(void)
{
    Serial.println("PointerSound::Print_pointer_description(const int pointer) - pointer: ");
    Serial.print(" field_name: ");
    Serial.print(pointer.field_name);
    Serial.print(" menu_element: ");
    Serial.print(pointer.menu_element);
    Serial.print(" value_element: ");
    Serial.println(pointer.value_element);

}
FLASHMEM void PointerSound::Set_pointer_to_menu_element(int position)
{
    pointer = {field_S_Menu, position, value_S_File};

}
