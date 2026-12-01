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

    // statistiche
    int players_playing = 0;
    int players_using_Flash = 0;
    int players_using_Wavetable = 0;
    int players_using_Psram = 0;
    uint8_t players_to_restart = 0; // numero di Player che devono ripartire; la ripartenza richiede una doppia lettura di campioni da vecchio e nuovo file ed il calcolo di mix_samples fatto dalla funzione Calculate_and_set_mix_samples

    // Notes rejected without modifying the selected voices.
    uint32_t budget_rejected_notes = 0;

    // Source-free retirements required by admission or later edits.
    uint32_t budget_retired_players = 0;

    // Last-resort retirements after an edit exceeds the budget with only protected voices left.
    uint32_t budget_forced_protected = 0;

    // Full-block reservation at the last scheduling pass.
    float budget_reserved_us = 0.0f;

    // Additional outgoing reads assigned for that block.
    float budget_crossfade_us = 0.0f;

    // Commit all necessary victims only after a complete feasible selection.
    bool Admit_read_budget(int target, uint8_t instrument, float incoming_us);

    // Forecast the same source and geometry used by Main_settings.
    PlayerReadBudget::Plan New_read_plan(uint8_t instrument, float note_pitch) const;

    // Play notes
    bool Player_booked[PLAYERS] = {false};

    // Independent CC1 state for active, pending and future notes on each channel.
    uint8_t modulation_value[16] = {0};
    bool midi_batch_active = false;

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
    bool restart_Player[PLAYERS] = {false}; // questo array serve per contare, ad ogni ciclo, il numero di Player che devono ripartire; la ripartenza richiede una doppia lettura di campioni da vecchio e nuovo file ed il calcolo di mix_samples fatto dalla funzione Calculate_and_set_mix_samples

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

    // Select seek+read, zero+copy, or RAM2 copy into RAM1 respectively.
    using ReadSource = PlayerReadSource;

    // Linear cold-cache estimate in us; zero samples cost zero, 1..9 use 10. Requires a valid source; count >4500 returns false and infinity. Sum separate calls for multiple reads; this excludes other Player processing.
    [[nodiscard]] static bool Get_read_time_us(ReadSource source, uint32_t samples, float &time_us);


    PlayersManager(AudioPlayer *P, Router_16x3 *RL, Router_16x3 *RR, AudioTables *AT, PatchCacheManager *PC) : Player_ptr(P), Router_L_ptr(RL), Router_R_ptr(RR), Audio_tables_ptr(AT), Cache_manager_ptr(PC) {} // Connect players, routers, tables and the file cache owner.
    void Set_ADSR_ptr(AudioADSR* ptr); // requires &ADSR[0] from main.cpp

    // chiamate da MidiReader
    void Reset_booked_and_restart_player(void);
    void Begin_midi_batch(void);
    void End_midi_batch(void);
    void Set_modulation(uint8_t midi_channel, uint8_t value);
    void Reset_players_to_restart(void);

    /*
    Play_note, chiamata da:
    MidiReader a seguito di
    - NoteOn da MIDI
    - evento NoteOn da Midi Loop

    Compiti:
    - individua il Player (id_player) da utilizzare
    - se Player(id_player).isPlaying() incrementa players_to_restart, utilizzata da void Calculate_and_set_mix_samples()
    - chiama le funzioni di AudioPlayer che inizializzano Player(id_player) utilizzando i valori di Preset
    - chiama le funzioni di AudioPlayer che loro volta inizializzano immediatamente il VCF (anche se il Player(id_player) va in restart)
    - chiama la funzione AudioPlayer::Get_ready_to_play
    - aggiorna Router_L_ptr/R per instradamento verso Delay si/no
    - aggiorna PlayersStatistics per l'aggiornamento dei led degli Instrument
    - richiede a main() di aggiornare i led
    */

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

    // Count Wavetable, Flash and PSRAM readers separately.
    void Update_players_stistics(void);

    // Publish ready sources and promote identical current data; call with audio interrupts disabled.
    void Refresh_cache_sources(void);

    // Combine current and queued player references; call with audio interrupts disabled.
    uint16_t Get_cache_reference_mask(void);

    // Fade only readers of the cache selected for reclamation.
    uint16_t Fast_stop_players_using_cache(uint16_t mask);
    void Release_Player_noteOff(uint8_t player, int track = NO_TRACK);

    bool Get_restart_player(int player);
    void Cancel_restart_player(int player);

    float Get_cross_mix_time(int player, int mix_samples);
    int Get_span_for_all_cross_mix(void);

    int Smartfind_oldest_player(uint8_t instrument_id, bool power_on, bool playing);
    int Simplefind_oldest_player(bool power_on);                     // "precedence" instruments are EXCLUDED

    // Reuse a shared Flash/cache slot; protected and booked players are excluded.
    int Simplefind_oldest_sample_player(bool power_on, bool playing);

    void Change_from_key(int patch_id, int instrument_id, int from_key_new);
    void Change_to_key(int patch_id, int instrument_id, int to_key_new);
    void Multicast_change_players_notes(int patch_id, int instrument_id);

    void Release_player(int player);
    void Release_all_players_for_instrument(int instrument_id);
    void Release_all_players_for_instrument_solo(int instrument_id);

    // Stop outgoing patch voices within QUICK_RELEASE_TIME, including existing release tails.
    void Release_softly_all_players(int patch_id);

    // Stop muted playback and refresh queued-start bookkeeping with audio interrupts disabled.
    void Stop_instrument(int patch_id, int instrument_id);
    void Stop_all_players(void); // BROADCAST_stop_all_Players()

    // Return a player bitmask identifying newly requested stops. Call from the audio IRQ or with audio interrupts disabled.
    uint16_t Fast_stop_players_using_tables(uint8_t banks_mask);

    void Release_player(int player, int track);
    void Stop_loop_track(int track); // Stop current and queued notes with audio interrupts disabled.
    void Release_all_players_loop(void);
    void Release_all_players_loop(int track);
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
