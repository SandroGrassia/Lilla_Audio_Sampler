/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include <AudioStream.h>
#include "PlaybackProfile.h"

// Firmware version
constexpr char FIRMWARE_VERSION[] = "7.8.2";
#if AUDIO_BLOCK_SAMPLES == 128
constexpr char FIRMWARE_VARIANT[] = "Lilla_128";
#elif AUDIO_BLOCK_SAMPLES == 64
constexpr char FIRMWARE_VARIANT[] = "Lilla_64";
#else
#error Unsupported LILLA audio block size
#endif

// Both firmware variants reserve CC7 for MIDI channel volume.
constexpr bool FIXED_SOUND_CC = true;
constexpr uint8_t SOUND_VOLUME_CC = 7;

// Hardware versions
/*
Lilla PCB2026_R1
This model includes 5 Shift Registers (Shifters) MCP23S17 (SPI communication)
- each Shifter address matches with its id (0 to 4)
- Shiters' channels are configured with INPUT_PULLUP
- each Encoder (DT,CLK,PB) is connected to a single Shifter
*/

// PREFERENCIES
static constexpr bool STARTUP_LED_PULSES = false; // Set false to skip the two LED pulses before the logo.
static constexpr bool STARTUP_LILLA_COVER = true; // Set false to skip the two LED pulses before the logo.

// Bus SPI1 pins
// Communication with Display and Shift register chips
static constexpr int SPI1_SCLK = 27;        // SCK
static constexpr int SPI1_MOSI = 26;        // SDA
static constexpr int SPI1_MISO = 39;        // only Shift Registers
static constexpr int SPI1_DC = 29;          // A0
static constexpr int SPI1_RST = 30;         // RESET
static constexpr int SPI1_DISPLAY_CS = 38;  // Display
static constexpr int SPI1_SHIFTERS_CS = 37; // Shift Registers

// GateIn and GateOut pins
static constexpr int GATE_IN_pin = 31;
static constexpr int GATE_OUT_pin = 22;

// Configure GateIn and GateOut GPIO pins
void Setup_GATE_pins(void);

// MAIN CONSTANTS
static constexpr int AUDIO_CYCLE_BUDGET_US = static_cast<int>(1000000.0f * AUDIO_BLOCK_SAMPLES / AUDIO_SAMPLE_RATE); // Complete microseconds available per audio update.
static constexpr int AUDIO_READ_BUDGET_US = 900 * AUDIO_BLOCK_SAMPLES / 64; // Source transfers, including interpolation and split reads.
static constexpr int AUDIO_PLAYER_PROCESSING_US = 350 * AUDIO_BLOCK_SAMPLES / 64; // Player processing reserved before assigning crossfades.
static constexpr int AUDIO_POST_PLAYER_RESERVE_US = 200; // Restored downstream margin for the audio chain without reverb; validate under worst-case hardware load.
static constexpr int AUDIO_PLAYER_DEADLINE_US = AUDIO_CYCLE_BUDGET_US - AUDIO_POST_PLAYER_RESERVE_US; // Emergency cutoff measured from Trigger, including MIDI preparation.
static constexpr int PLAYERS = 16;
static constexpr int INSTRUMENTS = 8;   // mux number of Instruments per Patch
static constexpr int SAMPLES_VOLUME = 5000; // rampa per cambio gain - deve essere pari
static constexpr int BLOCK_MIN = 674;       // Maximum span stored in AudioTables as a wavetable; longer loops are read in bounded segments.
static constexpr int NOCLICK_DIM = 300;     // max number of samples included in cross-fade time in NoClick array creation
static constexpr int PATCHES_MAX = 200;     // FRAM Patch capacity
static constexpr int SOUNDS_MAX = 800;      // FRAM Sound capacity
static constexpr int NOTE_NUMBERS = 128;

// POLYPHONY AND MAX-PITCH
static constexpr double MIN_PITCH = 0.01;                     // minimum value for pitch

// MIDI_LOOP
static constexpr int TRACKS = 4; // MIDI Loop encoders and pushbuttons 
