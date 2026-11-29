#include "SdSoundSource.h"
/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "SharedElements.h"
#include <SerialFlash.h>
#include "SharedLiveSampler.h"
#include <cstdio>
#include <cstring>

const char *Get_file_name(uint16_t file_id, char (&name)[NAME_FILE_SIZE])
{
    if (SdSoundSource::Is_sd(file_id))
    {
        snprintf(name, sizeof(name), "%s", SdSoundSource::Name(file_id));
    }
    else if (file_id < FIRST_RECORDING_FILE)
    {
        FileNameRegistry::Filename(file_id, name);
    }
    else if (file_id < FIRST_LIVE_SAMPLING_FILE)
    {
        snprintf(name, sizeof(name), "%u.rec", static_cast<unsigned int>(file_id - FIRST_RECORDING_FILE));
    }
    else
    {
        static constexpr char live_names[3][NAME_FILE_SIZE] = {"Mono.liv", "Left.liv", "Right.liv"};
        memcpy(name, live_names[file_id - FIRST_LIVE_SAMPLING_FILE], sizeof(name));
    }
    return name;
}


FLASHMEM uint32_t Get_flash_size(void)
{
    unsigned char buf[256];
    unsigned long chipsize;
    SerialFlash.readID(buf);
    chipsize = SerialFlash.capacity(buf); // bytes
    return chipsize;
}

FLASHMEM uint32_t Get_flash_occupation(void)
{
    uint32_t filesize;
    uint32_t occupation = 0;
    SerialFlash.opendir();
    while (1)
    {
        char filename[64];
        if (SerialFlash.readdir(filename, sizeof(filename), filesize))
        {
            occupation += filesize; // ceil((float)filesize/PACKET_DIM) * PACKET_DIM;
        }
        else // no more files
        {
            break;
        }
    }
    return occupation;
}

// PSRAM timing
elapsedMicros audio_update_time_micros;
volatile uint32_t audio_update_cycle = 0;

// SETUP
int key_step;
int8_t first_octave;

// GESTIONE DELLA MEMORIA FLASH ESTERNA
int verified_flash_memory_MB;

// LILLA STATE
uint8_t Lilla_state;
uint8_t Lilla_state_0;

// PATCH
DMAMEM Patch_struct Patch[PATCHES_MAX + 1]; // Operational metadata in RAM2; initialized explicitly at startup.
DMAMEM Sound_struct Sound[SOUNDS_MAX + 2];

// PERFORMANCE
uint8_t Patch_id = 0;
int volume_patch = 50; // Initial patch volume: gain 0.5 on the nonlinear curve.

float Patch_volume_gain(int volume)
{
    if (volume <= 0)
    {
        return 0.0f;
    }
    if (volume >= PATCH_VOLUME_MAX)
    {
        return 2.0f;
    }
    const int scaled = volume * 40;
    const int index = scaled / PATCH_VOLUME_MAX;
    const float fraction = static_cast<float>(scaled % PATCH_VOLUME_MAX) / PATCH_VOLUME_MAX;
    return Volume_float[index] + (Volume_float[index + 1] - Volume_float[index]) * fraction;
}
uint8_t map_instrument_for_note[16][NOTE_NUMBERS] = {0};
bool key_state[16][NOTE_NUMBERS] = {0}; // usato solo a fini statistici; key premuti su ciascun canale midi; rilevato attaverso il conteggio dei NoteOn
int8_t P_line_of_instrument[INSTRUMENTS];
float pitch_from_note[NOTE_NUMBERS] = {0};
bool display_instrument_volume_flag = false;
uint8_t instrument_volume_changed = 0;



uint8_t P_choice_menu;
bool Menu_P[5];

// Tuning tone
int tuning_tone_volume = 10;
uint8_t tuning_tone_last_note = 0;
bool tuning_tone_flag = false;
bool TT_playing = false;
bool TT_led_flag = false;

// SOUND EDIT
uint8_t trim_speed = 5;
uint16_t Noclick_max;
bool solo_flag = false;
bool slicing_mode = true; // true: slicing AB  - false: slicing A-Samples
const char name_mode[6][8] = {{"FWD"}, {"REV"}, {"FWD"}, {"FWD-REV"}, {"REV-FWD"}, {"REV"}};
char loop_mode[6][5] = {{"once"}, {"once"}, {"loop"}, {"loop"}, {"loop"}, {"loop"}};

// array compilati al setup()
float m_exp_table[10];
float m_sin_table[10];
float m_decay_table[10];
float m_release_table[10];
float pan_gain_L_table[33];
float pan_gain_R_table[33];


// PRESET
Preset_struct Preset[INSTRUMENTS];

// PLAYER
volatile uint32_t audio_player_emergency_stops = 0;

// funzioni
void Update_map_Instrument_for_notes(int from_note, int to_note, int instrument_id) // aggiorna la mappatura tra tutte Instrument e le coppie midi_channel/note_number e relative
{
    for (auto note = 0; note < NOTE_NUMBERS; ++note)
    {
        if (note >= from_note && note <= to_note)
        {
            bitWrite(map_instrument_for_note[Get_midi_channel(Patch_id, instrument_id)][note], instrument_id, 1);
        }
        else
        {
            bitWrite(map_instrument_for_note[Get_midi_channel(Patch_id, instrument_id)][note], instrument_id, 0);
        }
    }
}

void Reset_keys_state()
{
    for (auto a = 0; a < 16; ++a)
    {
        for (auto b = 0; b < NOTE_NUMBERS; ++b)
        {
            key_state[a][b] = false; // true: key pressed down
        }
    }
}

// LPF FILTER RESOLUTION DOWNSAMPLING
bool lowpass_flag;
bool lowpass_direction;
int lowpass;
int lowpass_target;
bool display_lowpass_flag;
int resolution;   // [0, 79] 0: risoluzione 16bit
int downsampling; // n. of repeated samples  1 = 44.1ksps

// PITCH BEND - AFTER TOUCH - VIBRATO
float pitch_bend_value[16] = {1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0};
float after_touch_channel_value[16] = {1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0};

// CONTROL CHANGE
uint8_t CC_Sound_gain[INSTRUMENTS] = {0};
uint8_t CC_lowpass_filter_value;
uint8_t CC_line_out_volume = 0;
bool display_line_out_volume_flag = false;
uint8_t CC_midi_controller;

// STAMPA
void PRINT(String who, String what, float value)
{
    Serial.print(who);
    Serial.print(" ");
    Serial.print(what);
    Serial.print(": ");
    Serial.println(value);
}

FLASHMEM int Compare_audio_file_names(uint16_t left, uint16_t right)
{
    char a[NAME_FILE_SIZE];
    char b[NAME_FILE_SIZE];
    Get_file_name(left, a);
    Get_file_name(right, b);
    const int order = strcasecmp(a, b);
    return order == 0 ? static_cast<int>(left) - static_cast<int>(right) : order;
}

uint16_t Get_sound_id(int patch_id, int instrument_id)
{
    return Patch[patch_id].Instrument[instrument_id].sound_id;
}

uint8_t Get_midi_channel(int patch_id, int instrument_id)
{

    // .data contains midi channel in its bits: 7 6 5 M I D I 0
    return ((Sound[Patch[patch_id].Instrument[instrument_id].sound_id].data & 30) >> 1);
}
