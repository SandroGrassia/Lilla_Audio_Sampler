/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/
#pragma once

#include <stdint.h>

// Fold higher tuned notes down by octaves, then leave room for MIDI bend and vibrato.
static constexpr float MAX_PITCH_BASE = 8.0f;
static constexpr float MAX_PITCH_BEND = 1.259921049895f; // 2^(4/12): four semitones above the unbent pitch.
static constexpr float MAX_PITCH_VIBRATO = 1.059463094359f; // 2^(1/12): one semitone at full modulation depth.
static constexpr float MAX_PITCH_MODULATION = MAX_PITCH_BEND * MAX_PITCH_VIBRATO;

// Final reader ceilings retain the lower limit for samples read directly from Flash.
static constexpr float MAX_PITCH_FLASH = 5.0f;
static constexpr float MAX_PITCH_PSRAM = MAX_PITCH_BASE * MAX_PITCH_MODULATION;
static constexpr float MAX_PITCH_LIVE = MAX_PITCH_BASE * MAX_PITCH_MODULATION;
static constexpr float MAX_PITCH_WAVETABLE = MAX_PITCH_BASE * MAX_PITCH_MODULATION;

float Sample_pitch_limit(bool cached); // Return the sample pitch ceiling for the selected storage.

float Playback_pitch_limit(bool wavetable, bool cached, bool live); // Return the pitch ceiling for wavetable, cached or live playback.

float Midi_pitch_bend_ratio(uint16_t value); // Convert a 14-bit MIDI bend to a ratio spanning -4 to +4 semitones.

float Fold_base_pitch(float ratio); // Lower the tuned note by whole octaves until it is at or below +36 semitones.
