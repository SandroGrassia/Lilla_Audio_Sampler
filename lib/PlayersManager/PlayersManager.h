/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include "SharedElements.h"
#include "SharedDelay.h"
#include "SharedMixer.h"
#include "AudioPlayer.h"
#include "LoopLedSet.h"
#include "PlayersStatistics.h"
#include "Router_16x3.h"
#include "config.h"
#include "AudioADSR.h"
#include "AudioTables.h"
#include "PatchCacheManager.h"

class PlayersManager
{
private:

    // puntatori esterni
    AudioPlayer *Player_ptr = nullptr;
    Router_16x3 *Router_L_ptr = nullptr;
    Router_16x3 *Router_R_ptr = nullptr;
    AudioTables *Audio_tables_ptr = nullptr;
    PatchCacheManager *Cache_manager_ptr = nullptr;

    // Count each current or reserved Flash/cache player once, including release tails.
    int Count_sample_voices(void) const;
    AudioADSR *ADSR = nullptr;

    // Call from the audio IRQ or with audio interrupts disabled.
    AudioTables::Pointers Get_playback_tables(uint8_t instrument_id);

    // Commit all necessary victims only after a complete feasible selection.
    bool Admit_read_budget(int target, uint8_t instrument, float incoming_us);

    // Forecast the same source and geometry used by Main_settings.
    PlayerReadBudget::Plan New_read_plan(uint8_t instrument, float note_pitch) const;

    // Play notes
    bool Player_booked[PLAYERS] = {false};

    // Independent CC1 state for active, pending and future notes on each channel.
    uint8_t modulation_value[16] = {0};

    // Each MIDI channel starts at full volume.
    float channel_volume[16] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};

    // Rotate only the individual restart-crossfade fallback; selection priorities remain unchanged.
    uint8_t restart_mix_first_player = 0;

    enum class Selection_order { First, Last, Oldest };
    struct Player_filter
    {
        int instrument = -1; // -1 means any instrument/state.
        int powered = -1;
        int playing = -1;
        bool unprotected = false;
        bool sample_only = false;
        bool other_patch = false;
    };
    bool Can_select_player(int player, const Player_filter &filter) const;
    int Find_player(const Player_filter &filter, Selection_order order);
    int Find_free_player(void);
    int Find_other_patch_player(bool sample_only, bool prefer_last);

    // Select a voice without retriggering another layer.
    int Select_player_for_note(uint8_t instrument_id, uint8_t note_number, int track, int layer = -1);

    static float Voice_volume(int instrument, int track);
    void Set_voice_routing(int player, int instrument);
    void Configure_voice_filter(int player, int instrument);

    // Convert tuning steps to a pitch ratio.
    static float Calc_pitch(float value);

    // Convert the stored attack value to seconds.
    static float Calc_attack(float value);

    // Convert the stored decay value to seconds.
    static float Calc_decay(float value);

    // Convert the stored sustain value to a gain.
    static float Calc_sustain(float value);

    // Convert the stored release value to seconds.
    static float Calc_release(float value);

public:

    // Sum current and pending reservations without stale idle costs.
    float Reserved_read_us(void) const;

    // Revalidate edits and source changes before any Player renders.
    void Prepare_read_budget(void);

    PlayersManager(AudioPlayer *P, Router_16x3 *RL, Router_16x3 *RR, AudioTables *AT, PatchCacheManager *PC) : Player_ptr(P), Router_L_ptr(RL), Router_R_ptr(RR), Audio_tables_ptr(AT), Cache_manager_ptr(PC) {} // Connect players, routers, tables and the file cache owner.
    void Set_ADSR_ptr(AudioADSR* ptr); // requires &ADSR[0] from main.cpp

    // chiamate da MidiReader
    void Begin_midi_batch(void);
    void Set_channel_volume(uint8_t midi_channel, uint8_t value);
    void Set_modulation(uint8_t midi_channel, uint8_t value);

    void MX_multicast_change_routing(int instrument_id);

    // Start a note with independent track and layer ownership.
    void Play_note(uint8_t instrument_id, uint8_t note_number, float velocity_float, int track, int layer = -1);

    void Calculate_and_set_mix_samples(void);

    // Release only notes belonging to the same input layer.
    void Multicast_stop_players_for_NoteOff(int midi_channel, int note_number, int track, int layer = -1);
    void Broadcast_pitch_bend(int midi_channel, float value);
    void Multicast_all_notes_off(int midi_channel);

    // Release lingering notes only in the layer restarting its cycle.
    void Multicast_stop_players_for_loop_layer(int track, int layer);
    void Multicast_stop_players_for_loop_track(int track);

    // Publish ready sources and promote identical current data; call with audio interrupts disabled.
    void Refresh_cache_sources(void);

    // Combine current and queued player references; call with audio interrupts disabled.
    uint16_t Get_cache_reference_mask(void);

    // Fade only readers of the cache selected for reclamation.
    uint16_t Fast_stop_players_using_cache(uint16_t mask);


    float Get_cross_mix_time(int player, int mix_samples);
    int Get_span_for_all_cross_mix(void);

    int Smartfind_oldest_player(uint8_t instrument_id, bool power_on, bool playing);
    int Simplefind_oldest_player(bool power_on);                     // "precedence" instruments are EXCLUDED

    // Reuse a shared Flash/cache slot; protected and booked players are excluded.
    int Simplefind_oldest_sample_player(bool power_on, bool playing);

    void Change_from_key(int patch_id, int instrument_id, int from_key_new);
    void Change_to_key(int patch_id, int instrument_id, int to_key_new);
    void Multicast_change_players_notes(int patch_id, int instrument_id);

    void Release_all_players_for_instrument(int instrument_id);
    void Release_all_players_for_instrument_solo(int instrument_id);

    // Stop outgoing patch voices within QUICK_RELEASE_TIME, including existing release tails.
    void Release_softly_all_players(int patch_id);

    // Stop muted playback and refresh queued-start bookkeeping with audio interrupts disabled.
    void Stop_instrument(int patch_id, int instrument_id);
    void Stop_all_players(void); // BROADCAST_stop_all_Players()

    // Return a player bitmask identifying newly requested stops. Call from the audio IRQ or with audio interrupts disabled.
    uint16_t Fast_stop_players_using_tables(uint8_t banks_mask);

    void Stop_loop_track(int track); // Stop current and queued notes with audio interrupts disabled.
    void Release_all_players_loop(int track = NO_TRACK);
    void Multicast_volume_for_MIDI_LOOP_running(int track, float value);

    void Multicast_release_players(int sound_id);
    void Broadcast_volume(void);
    void Multicast_volume_for_instrument_edit(int instrument_id); // chiamata da main e MidiReader
    void Multicast_pitch_for_sound_edit(int instrument_id);
    void Multicast_pan(int instrument_id);

    void Multicast_effects(float resolution, uint8_t downsampling);
    void Broadcast_reset_effect(float resolution, uint8_t downsampling, int effect);

    // Leave active and queued Live loop modes before restarting the recorder.
    void Resume_live_recording(int position);
    void Multicast_main_settings_editing(int patch_id, int instrument_id);

    // Publish the active instruments and refresh their pinned cache sources.
    void Update_all_Preset(int patch_id, float volume_patch);
    void Update_all_Preset_volume(int patch_id, float volume_patch);

    // Build a preset without global Preset array modifications.
    Preset_struct Build_Preset(int patch_id, int instrument_id, float volume_patch);

    // Call from main.cpp with AudioNoInterrupts(). The destination must be a separate snapshot array.
    bool Build_presets_snapshot(int patch_id, float volume_patch, Preset_struct (&presets)[INSTRUMENTS], uint16_t &tables_mask);

    // Move equivalent current and pending references, then return all referenced banks; call with audio interrupts disabled.
    uint8_t Refresh_audio_table_references(void);

    // Call with AudioNoInterrupts(), using the same snapshot passed to AudioTables::Prepare_all().
    bool Activate_prepared_presets(const Preset_struct (&presets)[INSTRUMENTS]);
    void Update_Preset(int patch_id, int instrument_id, float volume_patch);
    void Update_Preset_volume(int patch_id, int instrument_id, float volume_patch); // chiamata da main e MidiReader
    void Update_Preset_pan(int patch_id, int instrument_id);
    void Update_Preset_midi_channel(int patch_id, int instrument_id);
    void Update_Preset_pitch(int patch_id, int instrument_id);
    void Update_Preset_mode(int patch_id, int instrument_id);
    void Update_Preset_attack_type(int patch_id, int instrument_id);
    void Update_Preset_attack(int patch_id, int instrument_id);
    void Update_Preset_decay(int patch_id, int instrument_id);
    void Update_Preset_sustain(int patch_id, int instrument_id);
    void Update_Preset_release(int patch_id, int instrument_id);
    void Update_Preset_precedence(int patch_id, int instrument_id);
    void Update_Preset_lock(int patch_id, int instrument_id);

    void Multicast_IF_update_filter_type(int instrument_id);
    void Update_IF_resonance(int patch_id, int instrument_id);
    void Multicast_IF_pivot(int instrument_id);
    void Multicast_IF_frequency_filter(int instrument_id);
    void Multicast_IF_resonance(int instrument_id);
    void Multicast_IF_index(int instrument_id, float value); // chiamata da main e MidiReader
    void Update_Preset_IF(int patch_id, int instrument_id);
    void Update_Preset_IF_resonance(int patch_id, int instrument_id);
    void Update_Preset_IF_modulation(int patch_id, int instrument_id);
    void Update_Preset_IF_index(int patch_id, int instrument_id);

    void Broadcast_FIFO_stereo(int16_t *_LS_buffer_L, int16_t *_LS_buffer_R); // chiamata da main LIVE_SAMPLER
    void Broadcast_FIFO_mono(int16_t *_LS_buffer_mono);                       // chiamata da main LIVE_SAMPLER
};
