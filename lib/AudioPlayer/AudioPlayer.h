/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include <AudioStream.h>
#include <SerialFlash.h>
#include <spi_interrupt.h>
#include <Wire.h>
#include <utility/dspinst.h>
#include "config.h"
#include "PlayerLoopSlide.h"
#include "LillaSerialFlash.h"
#include "SharedElements.h"
#include "AudioVCF.h"
#include "WaveLFO.h"
#include "StereoLiveSampler.h"
#include "SharedLiveSampler.h"
#include "PlayersStatistics.h"
#include "Functions.h"
#include "AudioADSR.h"
#include "AudioTables.h"
#include "PlayerReadBudget.h"
#include "PlayerInterpolator.h"
#include "PlayerToneFilter.h"
#include "PlayerAntialias.h"

class AudioPlayer : public AudioStream
{
public:
    enum class PlayerState : uint8_t
    {
        Idle, // No active source; a cached budget-retirement tail may still be emitted.
        Playing, // Rendering with the assigned note still on, including a queued replacement.
        Released, // Rendering after NoteOff for the assigned current or queued note.
        Finishing, // Complete the final block with the assigned note still on.
        FinishingReleased, // Complete the final block after the assigned note was released.
        Finished, // Source ended and voice is available; final block cleanup is still pending.
        FinishedWithPendingNote // Source ended, but a new NoteOn arrived before final block cleanup.
    };

private:
    static constexpr int BASKET_DIM = PlayerAntialias::Basket_capacity; // Includes source-domain IIR history at the maximum playback pitch.
    static_assert(BASKET_DIM >= AUDIO_BLOCK_SAMPLES * MAX_PITCH_WAVETABLE + PlayerAntialias::History_base + PlayerAntialias::History_per_pitch * MAX_PITCH_WAVETABLE + 2);
    static_assert(MAX_PITCH_PSRAM <= MAX_PITCH_WAVETABLE && MAX_PITCH_FLASH <= MAX_PITCH_WAVETABLE);
    PlayerLoopSlide loop_slide;
    bool slide_active = false; // Retain the moving reader and its reached window even when SLIDE becomes zero.
    int8_t slide_rendered_ahead = -1; // Last static-reader lookahead relative to its next source position.
    int16_t slide_step = 0;
    int16_t slide_step_wait = 0;
    int16_t slide_step_E = 0;
    void Reset_loop_slide(void);
    void Harvest_slide_samples(int left, int right, float distance);
    static int16_t samples_basket[BASKET_DIM]; // cache array unico per samples copiati dai Player
    int16_t block[AUDIO_BLOCK_SAMPLES];
    PlayerToneFilter tone_filter;
    uint8_t tone_filter_level = 0;
    uint8_t tone_filter_level_wait = 0;
    int16_t budget_tail_sample = 0;    // Last rendered mono sample for a continuous source-free retirement ramp.
    bool budget_tail_pending = false;  // Emit one fading cached block before the replacement renders.
    bool rendered_block_valid = false; // Never read an uninitialized output block when retiring a new voice.
    float budget_tail_pan_L = 0.0f;    // Preserve outgoing routing gains across a replacement start.
    float budget_tail_pan_R = 0.0f;    // Preserve outgoing routing gains across a replacement start.
    uint8_t mix_samples = 32;
    uint8_t identity;
    volatile PlayerState state = PlayerState::Idle; // Single source of truth for rendering, availability and assigned-note gate.
    bool Is_finishing(void) const; // Identify every final-block state requiring cleanup.
    void Finish_block(void); // Request final-block cleanup while preserving availability and the note gate.
    void Set_note_on(bool on); // Change the assigned-note gate without losing pending final-block cleanup.
    bool patch_release_pending = false;
    void Enforce_cycle_deadline(void);
    uint32_t patch_release_started = 0;
    static constexpr uint32_t QUICK_RELEASE_TIME = 2000; // Maximum lifetime in milliseconds of outgoing patch voices.
    static constexpr uint32_t PATCH_RELEASE_BLOCK_MS = (1000u * AUDIO_BLOCK_SAMPLES + static_cast<uint32_t>(AUDIO_SAMPLE_RATE) - 1u) / static_cast<uint32_t>(AUDIO_SAMPLE_RATE);
    static_assert(QUICK_RELEASE_TIME > 2u * PATCH_RELEASE_BLOCK_MS);
    LillaSerialFlashFile rawfile; // SerialFlashFile rawfile;
    int file_id;
    uint32_t samples_counter; // starting from play()


    float *vibrato_array_ptr;
    float vibrato_array_element_float = 0;
    uint8_t *vibrato_array_last_element_ptr;
    float pitch_vibrato = 1.0;

    // ADSR
    AudioADSR *ADSR = nullptr;

    // MIDI_LOOP
    int track;
    int track_wait;
    int loop_layer = -1; // Layer owning the current loop voice, or -1 for live input.
    int loop_layer_wait = -1; // Layer owning the queued loop voice.

    // VCF
    AudioVCF VCF; // Own the filter processing state for this voice.
    WaveLFO LFO; // Own the filter modulation oscillator for this voice.
    bool VCF_connect = false;
    bool VCF_modulated = false;
    float VCF_frequency_pivot = 5000.0;
    float VCF_central_frequency;
    float VCF_frequency_array[4];
    int8_t VCF_pivot_steps = 0;
    float VCF_pivot_grain;
    float VCF_pivot_target = 5000.0f;
    void Send_LFO_to_VCF(void);
    int LFO_modulation = 0;
    float LFO_index = 1.0;
    uint8_t LFO_periodic = 0;
    float LFO_seconds = 1.0;
    int LFO_index_steps = 0;
    float LFO_index_grain = 0;

    // check performance
    elapsedMicros local_timer;

    // Edit variables
    uint8_t mode_player_E;
    int16_t *Wavetable_E_ptr;
    int16_t *Noclick_E_ptr;
    int A_Flash_sample_E;
    int B_Flash_sample_E;
    int C_Flash_sample_E;
    int B_Flash_sample_shifted_E;
    uint16_t delta_Noclick_E;
    bool use_Wavetable_E;
    int32_t Wavetable_length_E;
    int32_t Flash_first_RAM_sample_E;
    float pitch_limit_E;

    // Operation variables
    bool precedence = false;
    int midi_channel = 0;
    int local_patch = 0;
    int instrument_id = 0;
    int sound_id = 0;
    int note = 0;
    unsigned long time_stamp = 0;
    int update_time;

    float pitch = 0.0;
    float pitch_note;
    float velocity_gain; // 0 <= velocity_gain <= 1.0
    float pitch_based_gain_correction;
    float pitch_tune = 1.0;
    float pitch_limit;
    float pitch_bend = 1.0;

    float ADSR_gain;
    float volume_gain = 1.0;
    static constexpr float VOLUME_GAIN_STEP = 0.00005f; // Gain per sample; the final step stops exactly at the target.
    int8_t pan_int;
    float pan_gain_L;
    float pan_gain_R;
    float K_pan_gain_L, K_pan_gain_R;
    uint32_t JP0;
    float K_resolution_step = 1;
    uint8_t downsampling;
    int16_t stored_sample;
    uint8_t sliding;
    float raw_first_value_cache[AUDIO_BLOCK_SAMPLES];
    float fast_stop_gain;
    uint8_t mode_player;
    int A_Flash_sample;
    int B_Flash_sample;
    int B_Flash_sample_0;
    int C_Flash_sample;
    int B_Flash_sample_shifted;
    float a_sample;
    float b_sample;
    float a_first_sample;
    float initial_index_offset;
    int16_t *Wavetable_ptr;
    bool use_Wavetable_old;
    int16_t INT_Wavetable_B_sample;
    int16_t INT_Wavetable_C_sample;
    int32_t Wavetable_length;
    int32_t Flash_first_RAM_sample;
    int16_t *Noclick_ptr;
    uint16_t delta_Noclick = 0;

    // AudioTables: banco corrente, prossima partenza e modifica in attesa.
    uint8_t tables_bank_mask = 0;
    uint8_t tables_bank_mask_wait = 0;
    uint8_t tables_bank_mask_E = 0;

    // PSRAM operation
    AudioFileSource source_now;
    AudioFileSource source_wait;
    bool spi_in_use = false;
    void Close_source(void); // Close the current Flash handle and release its SPI lease exactly once.

    // wait variables
    int file_id_wait;
    float volume_gain_wait;
    int patch_id_wait;
    int instrument_id_wait;
    int sound_id_wait;
    int note_wait;
    float pitch_note_wait;    // 0.5=half speed 1=original speed 2=double speed
    float velocity_gain_wait; // 0 <= velocity_gain <= 1.0
    float pitch_tune_wait;
    float pitch_bend_wait;
    uint8_t mode_player_wait;
    int pan_int_wait;
    float pan_gain_L_wait;
    float pan_gain_R_wait;
    int A_Flash_sample_wait;
    int B_Flash_sample_wait;
    int C_Flash_sample_wait;
    int B_Flash_sample_shifted_wait;
    float a_first_sample_wait;
    int16_t *Wavetable_wait_ptr;
    int16_t *Noclick_wait_ptr;
    int delta_Noclick_wait;
    int Wavetable_length_wait;
    int Flash_first_RAM_sample_wait;
    float pitch_limit_wait;
    bool use_Wavetable_wait;
    int K_resolution_step_wait;
    int downsampling_wait;

    // flags
    bool warmup_for_play_again_flag = false; // Queue a replacement until the outgoing crossfade can be harvested.
    bool restart_flag = false;
    bool pending_note_released = false; // A NoteOff for the replacement must survive until Start_playing().
    float modulation_depth = 0.0f;
    bool main_settings_editing_flag = false;
    bool vibrato_flag = false;
    bool pitch_tune_flag = false;
    bool pitch_bend_flag = false;
    bool resolution_flag_wait = false;
    bool downsampling_flag_wait = false;
    bool volume_flag = false;
    bool volume_gain_warmup_flag = false;
    bool pan_flag = false;
    bool pan_gain_warmup_flag = false;
    bool set_effects_flag = false;
    bool resolution_flag = false;
    bool downsampling_flag = false;
    bool use_Wavetable = false;

    // DIRECT_SAMPLIG
    int recording;
    bool recording_flag = false;
    bool stereo_flag = false;
    int packet_delta = 0;
    int first_packet = 0;

    // LIVE_SAMPLING
    bool LS_flag = false;
    inline static volatile bool live_unrecorded_notice = false; // Segnala al loop principale un tentativo di riproduzione di audio non ancora registrato nel buffer Live Sampler.
    bool live_forward_end = false;                              // Fade the final block when FWD reaches never-recorded samples.
    bool live_forward_empty = false;
    int16_t live_forward_last_sample = 0;
    bool live_start_pending = false; // Resolve the mobile or fixed start with the first rendered block's pitch.
    bool live_restart_pending = false; // Complete the booked restart even if recording stops.
    bool live_fade_out = false; // Fade the current output block before the booked jump.
    bool live_fade_in = false; // Fade the first output block after the booked jump.
    bool live_slow_read_blocked = false; // Fade the last output value if an unpredicted slow collision prevents a cache read.
    float live_restart_sample = 0.0f; // Saved restart position, preserving the fractional playback phase.
    int live_last_read_sample = 0; // Last source sample actually harvested, including filter lookahead.
    int16_t *FIFO;
    int FIFO_dim;

    float interpolation_mix = 0.0f; // Full sinc below 0.75x; blend continuously to linear at 1x.
    bool live_sinc_start_pending = false; // Use linear interpolation until a first-fill SYNC attack has recorded sinc context.
    float live_sinc_mix_start = 0.0f; // Blend from the previous block mix when the complete sinc window becomes available.
    PlayerAntialias::Settings antialias;
    static float resampled_basket[AUDIO_BLOCK_SAMPLES]; // Each harvest is consumed before the next.
    int harvested_samples = 0;
    void Harvest_filtered_samples(int left, int right, float distance); // Source context does not advance the logical playhead.
    void Harvest_samples(int outputs = AUDIO_BLOCK_SAMPLES);            // Includes source-domain anti-alias processing in diagnostics.
    float Read_rendered_sample(int sample, float position) const; // Read the filtered output or interpolate the current source window.
    void Update_pitch(void);
    void Update_volume_gain(void);
    void Update_pan_gain(void);
    void Start_playing(void); // Acquire the prepared source and replace the old note without leaking its SPI lease.

    int Live_loop_segment(int phase, int first, int last, int &source, int &blend_source) const; // Map an attack or repeated loop phase to its raw or mixed source segment.
    bool Live_loop_samples_recorded(int phase, int count, int write_position) const; // Check a loop prefetch against the recorded prefix, including loop and cache wrap.
    void Prepare_live_forward_block(void); // Resolve the initial start and consume a booked jump before harvesting.
    int Live_slow_read_rewind(float start, int outputs, int write_position) const; // Return the backward shift needed to keep the full sinc window outside the latest written block.
    void Check_live_forward_boundary(void); // Predict slow ONCE FWD collisions one block ahead; retain the fast crossing rule.
    void Shape_live_forward_block(void); // Apply the output ramp after effects without changing cached audio.
    bool Harvest_live_continuous(void); // Circular FWD reading continues after STOP when the live cache is full.
    bool Harvest_live_forward_end(void); // Read only valid first-pass samples and hold the last value for the fade.
    void Fade_live_forward_end(void);
    void Flash_memory_harvest(void);
    int Loop_period(int first, int last, int crossfade, uint8_t mode) const;                                                                                  // Return the sample period for forward, reverse or ping-pong loops.
    bool Fill_loop_samples(int16_t *destination, int count, int phase, int first, int last, int crossfade, uint8_t mode, const int16_t *noclick, int period); // Caller supplies a valid buffer, positive count, nonnegative phase and the positive Loop_period() already validated for this geometry. Fill through the active sample reader.
    void Loop_memory_harvest(void);                                                                                                                           // Fill repeated file loops from Flash/cache without reading beyond A/B or NoClick.
    void Wavetable_harvest(void);
    void Read_samples(int16_t *destination, int first_sample, int total_samples); // Read logical samples from Flash, a complete cache or the live circular buffer.

    float Mirror(float pivot, float value);
    void Append_reversed(int16_t *target_ptr, uint16_t first_index, int16_t *source_ptr, uint16_t N);
    void Append(int16_t *target_ptr, uint16_t first_index, int16_t *source_ptr, uint16_t N);

    bool myLED = false;
    int led_instrument_id = 0;
    int led_track = -1; // Captured at registration; -1 identifies the Performance counter.
    void My_LED(bool on);

public:
    AudioPlayer(void) : AudioStream(0, NULL)
    {
        begin();
    }

    PlayerReadBudget::Plan Get_read_plan(bool pending = false, bool edited = false, bool reserve_modulation = true) const;     // Capture source geometry without reading samples; caller owns the audio IRQ.
    float Reserved_read_us(void) const;                                                        // Maximum current/pending/edited full-block cost, with idle voices excluded.
    float Next_block_read_us(void) const; // Current/queued bend with bounded vibrato; admission keeps the full modulation reserve.
    float Current_read_us(uint32_t output_samples) const;                                      // Cost of an outgoing crossfade segment.
    void Retire_for_read_budget(void);                                                         // Release source ownership now and fade previously computed audio without further source reads.
    void Set_edit_mix_samples(uint8_t value);                                                  // Override only a pending edit crossfade before its next render.
    bool Has_pending_edit(void) const; // Return whether source geometry has a pending edit.
    static bool Take_live_unrecorded_notice(void);                                             // Consume from the main loop with audio interrupts disabled by the caller.
    void Set_tone_filter(uint8_t level); // Stage the TONE cutoff and antialias flag for the next note.
    void Update_tone_filter(int patch, int instrument, uint8_t level);
    void begin(void);
    virtual void update(void);
    PlayerState State(void) const; // Return the named rendering and assigned-note state.

    // Settati alla creazione di ciascuna istanza
    void Set_identity(uint8_t value); // Set the voice and its modulation oscillator identity.
    static StereoLiveSampler *Live_Sampler; // Shared live recorder used by every voice.
    static PlayersStatistics *Players_statistics_ptr; // Shared voice statistics service.

    // Received when Live Sampler buffer is created
    static int16_t *LS_buffer_mono_ptr; // Shared mono Live Sampler buffer.
    static int16_t *LS_buffer_L_ptr; // Shared left-channel Live Sampler buffer.
    static int16_t *LS_buffer_R_ptr; // Shared right-channel Live Sampler buffer.

    // Received after ADS moduls
    void Set_ADSR_ptr(AudioADSR *ptr);

    // received before playing
    void Connect_VCF(bool use, int type, float pivot, float resonance, bool modulated);
    void Connect_LFO_TO_VCF(uint8_t modulation, float index, uint8_t periodic, float frequency_time); // used by Midi_Reader
    void Start_VCF(void);
    void Update_VCF_pivot(float new_pivot);
    void Update_LFO_index(float new_index);
    void Update_VCF_resonance(float resonance);

    bool isPlaying(void) const; // Report voice occupancy, including final-block rendering before source completion.
    bool isPoweredOn(void) const; // Report the gate of the assigned current or queued note.
    bool Has_pending_note(void) const; // Return whether an active voice has a queued replacement note.
    bool Needs_restart_mix(void) const; // Return whether the queued note needs an outgoing crossfade.
    int Assigned_note(void) const; // Return the queued note number, or the current note when none is pending.
    int Assigned_layer(void) const; // Return the layer owning the queued or current note.
    int Assigned_track(void) const; // Return the track owning the queued or current note.
    int Assigned_instrument(void) const; // Return the instrument owning the queued or current note.
    int Assigned_patch(void) const; // Return the patch owning the queued or current note.
    void Set_modulation(uint8_t value);
    void Set_source(const AudioFileSource &source);            // Attach the prepared source before configuring the next note.
    void Refresh_cached_source(const AudioFileSource &source); // Promote identical data and refresh current/pending pitch limits; call with audio interrupts disabled.
    bool Uses_flash(void) const;                               // Reserve Flash capacity for current playback and queued starts or edits.
    bool Uses_sample_voice(void) const;                        // Reserve one shared Flash/cache voice across current playback, queued starts and edits.
    bool Fast_stop_using_cache(uint16_t cache_mask);           // Fade a current cache reader after pending edits and restarts complete.

    void Set_volume(float volume_gain_value);
    void Update_volume(float volume_gain_value);
    void Set_pan(int pan_int_value);
    void Set_effects(float resolution_exp, uint8_t downsampling_in);
    void Set_pitch(float pitch_tune_in);
    void Set_note(float pitch_note_in);
    void Set_pitch_bend(float pitch_bend_in);
    void Write_loop_track(int track, int layer = -1); // Queue track and layer ownership for the next note.
    void Update_pan(float pan_int_value);
    void Set_vibrato_pointers(float *p_vibrato_array_in, uint8_t *p_vibrato_array_last_element_in);
    void Set_vibrato_flag(bool value);
    void Set_mix_samples(uint8_t value);

    void Resume_live_recording(int position); // Switch active or queued Live loops to ONCE FWD at position, preserving A; call with audio interrupts disabled.
    void Main_settings(uint8_t mode_in, int A_value_in, int B_value_in, uint16_t delta_Noclick_in, bool use_Wavetable_in, int16_t *p_Noclick_in, int16_t *p_Wavetable_in, uint8_t tables_bank_mask_in = 0, int16_t slide_in = 0);         // Prepare the next start from precomputed preset parameters and table references.
    void Get_ready_to_play(float pitch_note_in, float velocity_in, int patch_in, uint8_t instrument_in, uint16_t sound_id_in, uint8_t note_in);                                                                     // setta una serie di valori e flag, individuati col suffisso "wait", utilizzati alla successiva partenza/ripartenza del Player, comandata da update()
    FLASHMEM void Main_settings_editing(uint8_t mode_in, int A_value_in, int B_value_in, uint16_t delta_Noclick_in, bool use_Wavetable_in, int16_t *p_Noclick_in, int16_t *p_Wavetable_in, uint8_t tables_bank_mask_in = 0, int16_t slide_in = 0); // Prepare edits from Flash, preserving fast RAM for audio rendering.

    void Release_note(void);          // release note, fires ADSR "release"
    void Release_patch(int patch_id); // Cancel outgoing queued notes and bound current patch voices, including voices already fading; call with audio interrupts disabled.
    void Fast_stop(void);
    void Stop_loop_track(int deleted_track); // Cancel matching queued notes and stop the matching current voice.
    void Panic_stop(void);                           // Cancel pending replacement notes before requesting the fast release.
    bool Fast_stop_using_tables(uint8_t banks_mask); // Request a fast stop when current playback uses one of the specified banks. Call from the audio IRQ or with audio interrupts disabled.

    float Read_pitch(void);
    int Read_loop_track(void);
    int Read_update_time(void);
    bool Read_precedence(void);
    int Read_patch_wait(void);
    int Read_midi_channel(void);
    int Read_instrument(void);
    int Read_sound_id(void);
    int Read_note(void);
    unsigned long Read_time_stamp(void);
    int Read_use_Wavetable(void);

    void Write_midi_channel(int value);
    void Write_precedence(bool value);
    void Write_time_stamp(unsigned long value);

    // PSRAM cache management
    uint16_t Get_cache_reference_mask(void); // Protect current audio, queued starts and edits that keep using the current source.

    // AudioTables: chiamare nell'IRQ audio oppure con IRQ audio disabilitati.
    uint8_t Get_tables_reference_mask(void);                                                                             // Include current playback, pending starts and pending edits.
    void Refresh_audio_table_references(AudioTables &tables);                                                            // Move equivalent table references without restarting playback; call with audio interrupts disabled.
    FLASHMEM bool Apply_preset_edit(int patch, int instrument, const Preset_struct &preset, const AudioTables::Pointers &tables); // Prepare current/pending edits from Flash; return whether the current note needs a crossmix.
};
