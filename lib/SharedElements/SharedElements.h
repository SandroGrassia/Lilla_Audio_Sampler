/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include <FS.h>
#include <array>
#include <AudioStream.h>
#include "config.h"
#include "FileNameRegistry.h"

static constexpr int AUDIO_BLOCK_BYTES = AUDIO_BLOCK_SAMPLES * sizeof(int16_t);

// LILLA STATE
extern uint8_t Lilla_state;
extern uint8_t Lilla_state_0;
enum LillaStates
{
    PERFORMANCE,
    SOUND_EDIT,
    SETUP,
    MIDI_MONITOR,
    CC_SETTINGS,
    DELAY_SETTINGS,
    INSTRUMENT_VCF,
    DIRECT_SAMPLING,
    LIVE_SAMPLING,
    MIXER,
    MIDI_LOOP,
};

// SETUP
extern int key_step; // 0: 1semitono - 1: 1/2semitono - 2: 1/4semitono - 3: 1/8semitono
extern int8_t first_octave;

// FILES NAMES
// .raw (imported with SD)
// .raw .rec (produced by Sampler)
// .liv (used by Live Sampler)
// FILES
static constexpr int NAME_FILE_SIZE = 36;
static constexpr int RAW_FILES = 323; // nomi dei file audio (n.raw, m.rec, x.liv) esclusi i packet (Px.raw)
static constexpr int FIRST_RECORDING_FILE = 260;
static_assert(NAME_FILE_SIZE == FileNameRegistry::FILENAME_BYTES && FIRST_RECORDING_FILE == FileNameRegistry::FILES);

// Requires a valid file ID; the returned pointer belongs to the caller buffer.
const char *Get_file_name(uint16_t file_id, char (&name)[NAME_FILE_SIZE]);

// FLASH MEMORY CHIP MANAGEMENT
extern int verified_flash_memory_MB;
FLASHMEM uint32_t Get_flash_size(void); // Read the Flash chip capacity in bytes.
FLASHMEM uint32_t Get_flash_occupation(void); // Sum the sizes of files stored in Flash, in bytes.

/*
    PSRAM MANAGEMENT

    Lilla 2026 PCB R2 includes:
    - n.2 QSPI PSRAM chips 16MB (IS66WVS16M8FBLL-104NLI) tot: 32MB

    Raw space = 33.554.432 byte;
    Metadata space = 0 --> only static allocation
    Audio space = Raw space = 380.4 sec

    Delay space = DELAY_CACHE_CHANNEL_SAMPLES x 2byte x 2channels
    Live Sampler space = LS_CACHE_TOTAL_SAMPLES X 2byte

    Patch space = Audio space - Delay space - Live Sampler space
*/

// Delay cache (for each channel)
static constexpr int DELAY_CACHE_SECONDS = 2; // Maximum delay time per channel.
static constexpr int DELAY_CACHE_CHANNEL_SAMPLES = ceil(DELAY_CACHE_SECONDS * AUDIO_SAMPLE_RATE / AUDIO_BLOCK_SAMPLES) * AUDIO_BLOCK_SAMPLES + AUDIO_BLOCK_SAMPLES;

// Live sampler cache: must be multiple of AUDIO_BLOCK_SAMPLES samples
static constexpr int LS_CACHE_SECONDS = 20;
static constexpr int LS_CACHE_CHANNEL_SAMPLES = ceil(LS_CACHE_SECONDS * AUDIO_SAMPLE_RATE / AUDIO_BLOCK_SAMPLES) * AUDIO_BLOCK_SAMPLES;
static constexpr int LS_CACHE_TOTAL_SAMPLES = 2 * LS_CACHE_CHANNEL_SAMPLES;

// Stereo recording option offers LS_CACHE_SECONDS time capacity
static constexpr int LS_CACHE_STEREO_SAMPLES = LS_CACHE_CHANNEL_SAMPLES;

// Mono recording option offers 2xLS_CACHE_SECONDS time capacity
static constexpr int LS_CACHE_MONO_SAMPLES = LS_CACHE_TOTAL_SAMPLES;

// Cache per copia .raw file
static constexpr uint32_t PSRAM_TOTAL_SAMPLES = (32 * 1024 * 1024) / 2;
static constexpr uint32_t PSRAM_MINIMUM_FREE_SAMPLES = 500;
static constexpr uint32_t PSRAM_FUTURE_USE_RESERVE_BYTES = 3174912; // Unallocated space recovered from the former 20-second Delay buffers; excluded from every application.
static constexpr uint32_t PSRAM_FUTURE_USE_RESERVE_SAMPLES = PSRAM_FUTURE_USE_RESERVE_BYTES / sizeof(int16_t);
static constexpr uint8_t PATCH_CACHE_ARRAY_COUNT = INSTRUMENTS + 1;
static constexpr uint32_t PATCH_CACHE_ARRAY_SAMPLES = (PSRAM_TOTAL_SAMPLES - PSRAM_MINIMUM_FREE_SAMPLES - PSRAM_FUTURE_USE_RESERVE_SAMPLES - LS_CACHE_TOTAL_SAMPLES - 2 * DELAY_CACHE_CHANNEL_SAMPLES) / PATCH_CACHE_ARRAY_COUNT;
static constexpr uint32_t PATCH_CACHE_ARRAY_BYTES = PATCH_CACHE_ARRAY_SAMPLES * 2;
extern volatile uint32_t audio_update_cycle; // Advances every audio cycle, including paused control callbacks.
extern elapsedMicros audio_update_time_micros; // Shared elapsed time from Trigger: Player protection, crossfades and background copies.

// PATCH
struct Instrument_filter_data_struct
{
    uint8_t use;            // yes/no
    uint8_t type;           // filter type 0 --> 3

    // Legacy 0..100 exponential frequency; 128..167 selects the shared LPF table.
    uint8_t pivot;
    uint8_t resonance;      // 0 --> 40
    uint8_t modulation;     // waveform 0 -> 3
    uint8_t index;          // 1 --> 20 modulation_index
    uint8_t frequency_time; // 0 --> 20
};
static constexpr uint8_t SIZE_OF_INSTRUMENT_FILTER_DATA = sizeof(Instrument_filter_data_struct); // 7

struct Instrument_struct
{
    bool used;
    uint16_t sound_id;
    uint8_t root_key;
    uint8_t from_note;
    uint8_t to_note;
    bool precedence;

    // Low seven bits: 0 or TONE cutoff 30..80; bit 7 enables antialiasing for base pitch up to 2.
    uint8_t lock;
    Instrument_filter_data_struct Filter;
};
static constexpr uint8_t SIZE_OF_INSTRUMENT = sizeof(Instrument_struct); // 16, including alignment for sound_id

struct Patch_struct
{
    bool used;
    uint8_t instruments;
    Instrument_struct Instrument[INSTRUMENTS];
};
static constexpr uint8_t SIZE_OF_PATCH = sizeof(Patch_struct); // 2 + 8 * 16 = 130

extern Patch_struct Patch[PATCHES_MAX + 1]; // last used by Direct Sampling for "preascolto" and Live Sampling

struct Instrument_filter_values_struct
{
    uint8_t use;          // 0/1
    uint8_t type;         // 0 --> 3
    float pivot;          // 0 --> 30
    float resonance;      // 0 --> 40
    uint8_t modulation;   // 0:none 1:rising 2:falling 3:sinus 4:Aftertouch-sinus index
    float index;          // 1 --> 10
    uint8_t periodic;     // 0: aperiodic -> 1: periodic
    float frequency_time; // 0 --> 20
};

struct Sound_struct // 24 bytes
{
    bool used;
    uint16_t file;
    uint8_t mode;
    int8_t pitch; // -128 + 127
    uint32_t A;
    uint32_t B;
    uint16_t Noclick;

    // Signed source samples per LOOP_FWD/LOOP_REV cycle at pitch 1; zero stops window motion.
    int16_t slide;
    int8_t pan;
    uint8_t data; // bit4-3-2-1: midi_channel bit0: Attack ramp ("0" Slow, "1" Fast)
    uint8_t attack;
    uint8_t decay;
    uint8_t sustain;
    uint8_t release;
    uint8_t gain;
} __attribute__((__packed__));
static constexpr uint8_t SIZE_OF_SOUND = sizeof(Sound_struct); // 24
extern Sound_struct Sound[SOUNDS_MAX + 2];                     // last 2 used by Direct Sampling for "preascolto" and Live Sampling

// == overloads
inline bool operator==(const Instrument_filter_data_struct &lhs, const Instrument_filter_data_struct &rhs)
{
    return lhs.use == rhs.use && lhs.type == rhs.type && lhs.pivot == rhs.pivot && lhs.resonance == rhs.resonance && lhs.modulation == rhs.modulation && lhs.index == rhs.index && lhs.frequency_time == rhs.frequency_time;
}

inline bool operator==(const Instrument_struct &lhs, const Instrument_struct &rhs)
{
    return lhs.used == rhs.used && lhs.sound_id == rhs.sound_id && lhs.root_key == rhs.root_key && lhs.from_note == rhs.from_note && lhs.to_note == rhs.to_note && lhs.precedence == rhs.precedence && lhs.lock == rhs.lock && lhs.Filter == rhs.Filter;
}

inline bool operator==(const Patch_struct &lhs, const Patch_struct &rhs)
{
    if (lhs.used != rhs.used || lhs.instruments != rhs.instruments)
    {
        return false;
    }

    for (int i = 0; i < INSTRUMENTS; ++i)
    {
        if (!(lhs.Instrument[i] == rhs.Instrument[i]))
        {
            return false;
        }
    }

    return true;
}

inline bool operator==(const Sound_struct &lhs, const Sound_struct &rhs)
{
    return lhs.used == rhs.used && lhs.file == rhs.file && lhs.mode == rhs.mode && lhs.pitch == rhs.pitch && lhs.A == rhs.A && lhs.B == rhs.B && lhs.Noclick == rhs.Noclick && lhs.slide == rhs.slide && lhs.pan == rhs.pan && lhs.data == rhs.data && lhs.attack == rhs.attack && lhs.decay == rhs.decay && lhs.sustain == rhs.sustain && lhs.release == rhs.release && lhs.gain == rhs.gain;
}

enum AudioFileStorage : uint8_t
{
    Flash,
    Psram
};

struct AudioFileSource
{
    int16_t file_id = -1;
    AudioFileStorage storage = Flash;
    const int16_t *psram_ptr = nullptr;
    uint32_t samples = 0;
    int8_t cache_id = -1;

    // Absolute file offset of the first cached sample.
    uint32_t first_sample = 0;
};

// PERFORMANCE
PROGMEM static constexpr char note_name[12][3] = {{"C"}, {"C#"}, {"D"}, {"D#"}, {"E"}, {"F"}, {"F#"}, {"G"}, {"G#"}, {"A"}, {"A#"}, {"B"}};
extern uint8_t Patch_id;
extern int volume_patch;
inline constexpr int PATCH_VOLUME_MAX = 100;
float Patch_volume_gain(int volume); // Interpolate the original nonlinear curve over 101 control levels.
extern uint8_t map_instrument_for_note[16][NOTE_NUMBERS];
extern bool key_state[16][NOTE_NUMBERS]; // usato solo a fini statistici; key premuti su ciascun canale midi; rilevato attaverso il conteggio dei NoteOn
extern int8_t P_line_of_instrument[INSTRUMENTS];
extern float pitch_from_note[NOTE_NUMBERS];
extern bool display_instrument_volume_flag;
extern uint8_t instrument_volume_changed; // [instrument_id]

extern uint8_t P_choice_menu;
extern bool Menu_P[5];

// TUNING
extern int tuning_tone_volume;
extern uint8_t tuning_tone_last_note;
extern bool tuning_tone_flag;
extern bool TT_playing;
extern bool TT_led_flag;

// SOUND
extern uint8_t trim_speed;
extern uint16_t Noclick_max;
extern bool solo_flag;
extern bool slicing_mode;
extern const char name_mode[6][8];
extern char loop_mode[6][5];

// Player mode
enum LillaPlayModes
{
    ONCE_FWD,     // 0
    ONCE_REV,     // 1
    LOOP_FWD,     // 2
    LOOP_FWD_REV, // 3
    LOOP_REV_FWD, // 4
    LOOP_REV      // 5
};

// ARRAY DI COSTANTI
static constexpr int16_t Sine_wave[257] =
    {0, 804, 1608, 2410, 3212, 4011, 4808, 5602, 6393, 7179,
     7962, 8739, 9512, 10278, 11039, 11793, 12539, 13279, 14010, 14732,
     15446, 16151, 16846, 17530, 18204, 18868, 19519, 20159, 20787, 21403,
     22005, 22594, 23170, 23731, 24279, 24811, 25329, 25832, 26319, 26790,
     27245, 27683, 28105, 28510, 28898, 29268, 29621, 29956, 30273, 30571,
     30852, 31113, 31356, 31580, 31785, 31971, 32137, 32285, 32412, 32521,
     32609, 32678, 32728, 32757, 32767, 32757, 32728, 32678, 32609, 32521,
     32412, 32285, 32137, 31971, 31785, 31580, 31356, 31113, 30852, 30571,
     30273, 29956, 29621, 29268, 28898, 28510, 28105, 27683, 27245, 26790,
     26319, 25832, 25329, 24811, 24279, 23731, 23170, 22594, 22005, 21403,
     20787, 20159, 19519, 18868, 18204, 17530, 16846, 16151, 15446, 14732,
     14010, 13279, 12539, 11793, 11039, 10278, 9512, 8739, 7962, 7179,
     6393, 5602, 4808, 4011, 3212, 2410, 1608, 804,
     0, -804, -1608, -2410, -3212, -4011, -4808, -5602, -6393, -7179,
     -7962, -8739, -9512, -10278, -11039, -11793, -12539, -13279, -14010, -14732,
     -15446, -16151, -16846, -17530, -18204, -18868, -19519, -20159, -20787, -21403,
     -22005, -22594, -23170, -23731, -24279, -24811, -25329, -25832, -26319, -26790,
     -27245, -27683, -28105, -28510, -28898, -29268, -29621, -29956, -30273, -30571,
     -30852, -31113, -31356, -31580, -31785, -31971, -32137, -32285, -32412, -32521,
     -32609, -32678, -32728, -32757, -32767, -32757, -32728, -32678, -32609, -32521,
     -32412, -32285, -32137, -31971, -31785, -31580, -31356, -31113, -30852, -30571,
     -30273, -29956, -29621, -29268, -28898, -28510, -28105, -27683, -27245, -26790,
     -26319, -25832, -25329, -24811, -24279, -23731, -23170, -22594, -22005, -21403,
     -20787, -20159, -19519, -18868, -18204, -17530, -16846, -16151, -15446, -14732,
     -14010, -13279, -12539, -11793, -11039, -10278, -9512, -8739, -7962, -7179,
     -6393, -5602, -4808, -4011, -3212, -2410, -1608, -804, 0};
static constexpr float waveform_attack[11] = {0, 0.0002136, 0.002106, 0.006012, 0.013886, 0.029511, 0.079989, 0.189978, 0.34, 0.600024, 1.0};
extern uint8_t Line_in_gain; // Hardware input gain 0..15, shared by all input pages.

static constexpr float Volume_float[41] =
    {0, 0.00015, 0.0005, 0.002, 0.008, 0.02, 0.037, 0.058, 0.08, 0.10125,
     0.125, 0.15125, 0.18, 0.21125, 0.245, 0.28125, 0.32, 0.36125, 0.405, 0.45125,
     0.5, 0.55125, 0.605, 0.66125, 0.72, 0.78125, 0.845, 0.91125, 0.98, 1.0,
     1.125, 1.20125, 1.28, 1.36125, 1.445, 1.53125, 1.62, 1.71125, 1.805, 1.90125, 2};
static constexpr float exp_table[11] = {0.0, 0.5000, 0.7500, 0.8750, 0.9375, 0.9688, 0.9844, 0.9922, 0.9961, 0.9980, 1.0};
static constexpr float sin_table[11] = {0.0, 0.0245, 0.0955, 0.2061, 0.3455, 0.5, 0.6545, 0.7939, 0.9045, 0.9755, 1.0};
static constexpr float decay_table[11] = {1.0, 0.9755, 0.9045, 0.7939, 0.6545, 0.5, 0.3455, 0.2061, 0.0955, 0.0245, 0.0};
static constexpr float release_table[11] = {1.0, 0.4991, 0.2487, 0.1234, 0.0608, 0.0295, 0.0139, 0.0060, 0.0021, 0.0002, 0.0};

// Other arrays of constants
extern float m_exp_table[10];
extern float m_sin_table[10];
extern float m_decay_table[10];
extern float m_release_table[10];
extern float pan_gain_L_table[33];
extern float pan_gain_R_table[33];

// funzioni
uint16_t Get_sound_id(int patch_id, int instrument_id); // Return the Sound assigned to an instrument in the selected patch.

uint8_t Get_midi_channel(int patch_id, int instrument_id); // Return the MIDI channel assigned to an instrument in the selected patch.

// PRESET
// E' il the data-set sent to a Player; it's a complete description of a sound that has to be played
struct Preset_struct
{
    bool active = false;
    AudioFileSource source;
    float volume;
    int8_t pan;
    uint16_t sound_id;
    uint16_t file;
    uint16_t midi_channel;
    float pitch;
    uint8_t mode;
    int A;
    int B;
    bool use_Wavetable;
    int Noclick;
    int16_t slide;
    uint8_t attack_type;
    float attack;
    float decay;
    float sustain;
    float release;
    bool precedence;

    // Low seven bits: 0 or TONE cutoff 30..80; bit 7 enables antialiasing for base pitch up to 2.
    uint8_t lock;
    Instrument_filter_values_struct Filter;
};
extern Preset_struct Preset[INSTRUMENTS];

// AUDIOPLAYER
extern volatile uint32_t audio_player_emergency_stops; // Saturating count of voices stopped by the audio deadline; no IRQ serial logging.

// funzioni
void Update_map_Instrument_for_notes(int from_note, int to_note, int instrument_id); // aggiorna la mappatura tra tutte Instrument e le coppie midi_channel/note_number e relative
void Reset_keys_state();

// LPF FILTER
static constexpr int LPF_MAX = 39;
extern bool lowpass_flag;
extern bool lowpass_direction;
extern int lowpass;        // 0 <= lowpass_log_value <= 39
extern int lowpass_target; // 0 <= lowpass_log_value <= 39
extern bool display_lowpass_flag;
constexpr int lowpass_value[LPF_MAX + 1] = {40, 50, 60, 80, 100, 120, 150, 170, 200, 250, 300, 350, 400, 450, 500, 600, 700, 800, 1000, 1200, 1500, 1700, 2000, 2500, 3000, 3500, 4000, 4500, 5000, 6000, 7000, 8000, 9000, 10000, 12000, 14000, 15000, 16000, 18000, 20000}; // 0 -> 39

// RESOLUTION DOWNSAMPLING
static constexpr int RES_MAX = 79;
constexpr float resolution_value[RES_MAX + 1] =
    {
        16, 15, 14, 13, 12.5, 12, 11.5, 11, 10.5, 10,
        9.9, 9.8, 9.7, 9.6, 9.5, 9.4, 9.3, 9.2, 9.1, 9,
        8.9, 8.8, 8.7, 8.6, 8.5, 8.4, 8.3, 8.2, 8.1, 8,
        7.9, 7.8, 7.7, 7.6, 7.5, 7.4, 7.3, 7.2, 7.1, 7,
        6.9, 6.8, 6.7, 6.6, 6.5, 6.4, 6.3, 6.2, 6.1, 6,
        5.9, 5.8, 5.7, 5.6, 5.5, 5.4, 5.3, 5.2, 5.1, 5,
        4.9, 4.8, 4.7, 4.6, 4.5, 4.4, 4.3, 4.2, 4.1, 4,
        3.9, 3.8, 3.7, 3.6, 3.5, 3.4, 3.3, 3.2, 3.1, 3};
extern int resolution;
extern int downsampling;

// PITCH BEND - AFTER TOUCH - VIBRATO
constexpr double VIBRATO_STEP = 32.0 * 6.0 * AUDIO_BLOCK_SAMPLES / AUDIO_SAMPLE_RATE; // Advance the 32-entry waveform at 6 Hz.
extern float pitch_bend_value[16];
extern float after_touch_channel_value[16];

// CONTROL CHANGE
extern uint8_t CC_Sound_gain[INSTRUMENTS];
extern uint8_t CC_lowpass_filter_value;
extern uint8_t CC_line_out_volume;
extern bool display_line_out_volume_flag;
extern uint8_t CC_midi_controller;

// STAMPA
void PRINT(String who, String what, float value);

/*
semitones	pitch	    delta pitch
12	        2	        1
11	        1.887748625	0.887748625
10	        1.781797436	0.781797436
9	        1,681792831	0,681792831
8	        1,587401052	0,587401052
7	        1,498307077	0,498307077
6	        1,414213562	0,414213562
5	        1,334839854	0,334839854
4	        1,25992105	0,25992105
3	        1,189207115	0,189207115
2	        1,122462048	0,122462048
1       	1,059463094	0,059463094
1/4         1.014545335 0.014545335
1/5         1.011619440 0.011619440
1/6         1.009673533 0.009673533
0	        1	        0
- 1/6       0.990419147 0.009580853
-1/5        0.988514020 0.011485980
-1	        0.943874313	-0,056125687
-2	        0,890898718	-0,109101282
-3	        0,840896415	-0,159103585
-4	        0,793700526	-0,206299474
-5	        0,749153538	-0,250846462
-6	        0,707106781	-0,292893219
-7	        0,667419927	-0,332580073
-8	        0,629960525	-0,370039475
-9	        0,594603558	-0,405396442
-10	        0,561231024	-0,438768976
-11	        0,529731547	-0,470268453
-12     	0,5	        -0,5
*/

FLASHMEM int Compare_audio_file_names(uint16_t left, uint16_t right);
