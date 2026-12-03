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

    // Retain the moving reader and its reached window even when SLIDE becomes zero.
    bool slide_active = false;

    // Last static-reader lookahead relative to its next source position.
    int8_t slide_rendered_ahead = -1;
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

    // Last rendered mono sample for a continuous source-free retirement ramp.
    int16_t budget_tail_sample = 0;

    // Emit one fading cached block before the replacement renders.
    bool budget_tail_pending = false;

    // Never read an uninitialized output block when retiring a new voice.
    bool rendered_block_valid = false;

    // Preserve outgoing routing gains across a replacement start.
    float budget_tail_pan_L = 0.0f;

    // Preserve outgoing routing gains across a replacement start.
    float budget_tail_pan_R = 0.0f;
    uint8_t mix_samples = AUDIO_BLOCK_SAMPLES / 2;
    uint8_t identity;

    // Single source of truth for rendering, availability and assigned-note gate.
    volatile PlayerState state = PlayerState::Idle;

    // Identify every final-block state requiring cleanup.
    bool Is_finishing(void) const;

    // Request final-block cleanup while preserving availability and the note gate.
    void Finish_block(void);

    // Change the assigned-note gate without losing pending final-block cleanup.
    void Set_note_on(bool on);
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

    // Layer owning the current loop voice, or -1 for live input.
    int loop_layer = -1;

    // Layer owning the queued loop voice.
    int loop_layer_wait = -1;

    // VCF

    // Own the filter processing state for this voice.
    AudioVCF VCF;

    // Own the filter modulation oscillator for this voice.
    WaveLFO LFO;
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

    // Close the current Flash handle and release its SPI lease exactly once.
    void Close_source(void);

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

    // Queue a replacement until the outgoing crossfade can be harvested.
    bool warmup_for_play_again_flag = false;
    bool restart_flag = false;

    // A NoteOff for the replacement must survive until Start_playing().
    bool pending_note_released = false;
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

    // Segnala al loop principale un tentativo di riproduzione di audio non ancora registrato nel buffer Live Sampler.
    inline static volatile bool live_unrecorded_notice = false;

    // Fade the final block when FWD reaches never-recorded samples.
    bool live_forward_end = false;
    bool live_forward_empty = false;
    int16_t live_forward_last_sample = 0;

    // Resolve the mobile or fixed start with the first rendered block's pitch.
    bool live_start_pending = false;

    // Complete the booked restart even if recording stops.
    bool live_restart_pending = false;

    // Fade the current output block before the booked jump.
    bool live_fade_out = false;

    // Fade the first output block after the booked jump.
    bool live_fade_in = false;

    // Fade the last output value if an unpredicted slow collision prevents a cache read.
    bool live_slow_read_blocked = false;

    // Saved restart position, preserving the fractional playback phase.
    float live_restart_sample = 0.0f;

    // Last source sample actually harvested, including filter lookahead.
    int live_last_read_sample = 0;
    int16_t *FIFO;
    int FIFO_dim;

    // Full sinc below 0.75x; blend continuously to linear at 1x.
    float interpolation_mix = 0.0f;

    // Use linear interpolation until a first-fill SYNC attack has recorded sinc context.
    bool live_sinc_start_pending = false;

    // Blend from the previous block mix when the complete sinc window becomes available.
    float live_sinc_mix_start = 0.0f;
    PlayerAntialias::Settings antialias;

    // Each harvest is consumed before the next.
    static float resampled_basket[AUDIO_BLOCK_SAMPLES];
    int harvested_samples = 0;

    // Source context does not advance the logical playhead.
    void Harvest_filtered_samples(int left, int right, float distance);

    // Includes source-domain anti-alias processing in diagnostics.
    void Harvest_samples(int outputs = AUDIO_BLOCK_SAMPLES);

    // Read the filtered output or interpolate the current source window.
    float Read_rendered_sample(int sample, float position) const;
    void Update_pitch(void);
    void Update_volume_gain(void);
    void Update_pan_gain(void);

    // Acquire the prepared source and replace the old note without leaking its SPI lease.
    void Start_playing(void);

    // Map an attack or repeated loop phase to its raw or mixed source segment.
    int Live_loop_segment(int phase, int first, int last, int &source, int &blend_source) const;

    // Check a loop prefetch against the recorded prefix, including loop and cache wrap.
    bool Live_loop_samples_recorded(int phase, int count, int write_position) const;

    // Resolve the initial start and consume a booked jump before harvesting.
    void Prepare_live_forward_block(void);

    // Return the backward shift needed to keep the full sinc window outside the latest written block.
    int Live_slow_read_rewind(float start, int outputs, int write_position) const;

    // Predict slow ONCE FWD collisions one block ahead; retain the fast crossing rule.
    void Check_live_forward_boundary(void);

    // Apply the output ramp after effects without changing cached audio.
    void Shape_live_forward_block(void);

    // Circular FWD reading continues after STOP when the live cache is full.
    bool Harvest_live_continuous(void);

    // Read only valid first-pass samples and hold the last value for the fade.
    bool Harvest_live_forward_end(void);
    void Fade_live_forward_end(void);
    void Flash_memory_harvest(void);

    // Return the sample period for forward, reverse or ping-pong loops.
    int Loop_period(int first, int last, int crossfade, uint8_t mode) const;

    // Caller supplies a valid buffer, positive count, nonnegative phase and the positive Loop_period() already validated for this geometry. Fill through the active sample reader.
    bool Fill_loop_samples(int16_t *destination, int count, int phase, int first, int last, int crossfade, uint8_t mode, const int16_t *noclick, int period);

    // Fill repeated file loops from Flash/cache without reading beyond A/B or NoClick.
    void Loop_memory_harvest(void);
    void Wavetable_harvest(void);

    // Read logical samples from Flash, a complete cache or the live circular buffer.
    void Read_samples(int16_t *destination, int first_sample, int total_samples);

    float Mirror(float pivot, float value);
    void Append_reversed(int16_t *target_ptr, uint16_t first_index, int16_t *source_ptr, uint16_t N);
    void Append(int16_t *target_ptr, uint16_t first_index, int16_t *source_ptr, uint16_t N);

    bool myLED = false;
    int led_instrument_id = 0;

    // Captured at registration; -1 identifies the Performance counter.
    int led_track = -1;
    void My_LED(bool on);

public:
    AudioPlayer(void) : AudioStream(0, NULL)
    {
        begin();
    }

    // Capture source geometry without reading samples; caller owns the audio IRQ.
    PlayerReadBudget::Plan Get_read_plan(bool pending = false, bool edited = false, bool reserve_modulation = true) const;

    // Maximum current/pending/edited full-block cost, with idle voices excluded.
    float Reserved_read_us(void) const;

    // Current/queued bend with bounded vibrato; admission keeps the full modulation reserve.
    float Next_block_read_us(void) const;

    // Cost of an outgoing crossfade segment.
    float Current_read_us(uint32_t output_samples) const;

    // Release source ownership now and fade previously computed audio without further source reads.
    void Retire_for_read_budget(void);

    // Override only a pending edit crossfade before its next render.
    void Set_edit_mix_samples(uint8_t value);

    // Return whether source geometry has a pending edit.
    bool Has_pending_edit(void) const;

    // Consume from the main loop with audio interrupts disabled by the caller.
    static bool Take_live_unrecorded_notice(void);

    // Stage the TONE cutoff and antialias flag for the next note.
    void Set_tone_filter(uint8_t level);
    void Update_tone_filter(int patch, int instrument, uint8_t level);
    void begin(void);
    virtual void update(void);

    // Return the named rendering and assigned-note state.
    PlayerState State(void) const;

    // Settati alla creazione di ciascuna istanza

    // Set the voice and its modulation oscillator identity.
    void Set_identity(uint8_t value);

    // Shared live recorder used by every voice.
    static StereoLiveSampler *Live_Sampler;
    static PlayersStatistics *Players_statistics_ptr; // Shared voice statistics service.

    // Received when Live Sampler buffer is created

    // Shared mono Live Sampler buffer.
    static int16_t *LS_buffer_mono_ptr;

    // Shared left-channel Live Sampler buffer.
    static int16_t *LS_buffer_L_ptr;

    // Shared right-channel Live Sampler buffer.
    static int16_t *LS_buffer_R_ptr;

    // Received after ADS moduls
    void Set_ADSR_ptr(AudioADSR *ptr);

    // received before playing
    void Connect_VCF(bool use, int type, float pivot, float resonance, bool modulated);
    void Connect_LFO_TO_VCF(uint8_t modulation, float index, uint8_t periodic, float frequency_time); // used by Midi_Reader
    void Start_VCF(void);
    void Update_VCF_pivot(float new_pivot);
    void Update_LFO_index(float new_index);
    void Update_VCF_resonance(float resonance);

    // Report voice occupancy, including final-block rendering before source completion.
    bool isPlaying(void) const;

    // Report the gate of the assigned current or queued note.
    bool isPoweredOn(void) const;

    // Return whether an active voice has a queued replacement note.
    bool Has_pending_note(void) const;

    // Return whether the queued note needs an outgoing crossfade.
    bool Needs_restart_mix(void) const;

    // Return the queued note number, or the current note when none is pending.
    int Assigned_note(void) const;

    // Return the layer owning the queued or current note.
    int Assigned_layer(void) const;

    // Return the track owning the queued or current note.
    int Assigned_track(void) const;

    // Return the instrument owning the queued or current note.
    int Assigned_instrument(void) const;

    // Return the patch owning the queued or current note.
    int Assigned_patch(void) const;
    void Set_modulation(uint8_t value);

    // Attach the prepared source before configuring the next note.
    void Set_source(const AudioFileSource &source);

    // Promote identical data and refresh current/pending pitch limits; call with audio interrupts disabled.
    void Refresh_cached_source(const AudioFileSource &source);

    // Reserve Flash capacity for current playback and queued starts or edits.
    bool Uses_flash(void) const;

    // Reserve one shared Flash/cache voice across current playback, queued starts and edits.
    bool Uses_sample_voice(void) const;

    // Fade a current cache reader after pending edits and restarts complete.
    bool Fast_stop_using_cache(uint16_t cache_mask);

    void Set_volume(float volume_gain_value);
    void Update_volume(float volume_gain_value);
    void Set_pan(int pan_int_value);
    void Set_effects(float resolution_exp, uint8_t downsampling_in);
    void Set_pitch(float pitch_tune_in);
    void Set_note(float pitch_note_in);
    void Set_pitch_bend(float pitch_bend_in);

    // Queue track and layer ownership for the next note.
    void Write_loop_track(int track, int layer = -1);
    void Update_pan(float pan_int_value);
    void Set_vibrato_pointers(float *p_vibrato_array_in, uint8_t *p_vibrato_array_last_element_in);
    void Set_vibrato_flag(bool value);
    void Set_mix_samples(uint8_t value);

    // Switch active or queued Live loops to ONCE FWD at position, preserving A; call with audio interrupts disabled.
    void Resume_live_recording(int position);

    // Prepare the next start from precomputed preset parameters and table references.
    void Main_settings(uint8_t mode_in, int A_value_in, int B_value_in, uint16_t delta_Noclick_in, bool use_Wavetable_in, int16_t *p_Noclick_in, int16_t *p_Wavetable_in, uint8_t tables_bank_mask_in = 0, int16_t slide_in = 0);
    void Get_ready_to_play(float pitch_note_in, float velocity_in, int patch_in, uint8_t instrument_in, uint16_t sound_id_in, uint8_t note_in);                                                                     // setta una serie di valori e flag, individuati col suffisso "wait", utilizzati alla successiva partenza/ripartenza del Player, comandata da update()

    // Prepare edits from Flash, preserving fast RAM for audio rendering.
    FLASHMEM void Main_settings_editing(uint8_t mode_in, int A_value_in, int B_value_in, uint16_t delta_Noclick_in, bool use_Wavetable_in, int16_t *p_Noclick_in, int16_t *p_Wavetable_in, uint8_t tables_bank_mask_in = 0, int16_t slide_in = 0);

    void Release_note(void);          // release note, fires ADSR "release"

    // Cancel outgoing queued notes and bound current patch voices, including voices already fading; call with audio interrupts disabled.
    void Release_patch(int patch_id);
    void Fast_stop(void);

    // Cancel matching queued notes and stop the matching current voice.
    void Stop_loop_track(int deleted_track);

    // Cancel matching queued notes and fade matching playback without discarding other queued instruments.
    void Stop_instrument(int patch_id, int instrument);

    // Cancel pending replacement notes before requesting the fast release.
    void Panic_stop(void);

    // Request a fast stop when current playback uses one of the specified banks. Call from the audio IRQ or with audio interrupts disabled.
    bool Fast_stop_using_tables(uint8_t banks_mask);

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

    // Protect current audio, queued starts and edits that keep using the current source.
    uint16_t Get_cache_reference_mask(void);

    // AudioTables: chiamare nell'IRQ audio oppure con IRQ audio disabilitati.

    // Include current playback, pending starts and pending edits.
    uint8_t Get_tables_reference_mask(void);

    // Move equivalent table references without restarting playback; call with audio interrupts disabled.
    void Refresh_audio_table_references(AudioTables &tables);

    // Prepare current/pending edits from Flash; return whether the current note needs a crossmix.
    FLASHMEM bool Apply_preset_edit(int patch, int instrument, const Preset_struct &preset, const AudioTables::Pointers &tables);
};
