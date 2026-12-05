"""Exercise the real MIDI parser, production collector and pending-note control methods on the host."""
from audio_block_fixture import AUDIO_BLOCK_FLAG
from pathlib import Path
from player_state_fixture import with_player_state
import os
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
MIDI_LIB = Path(os.environ.get('USERPROFILE', str(Path.home()))) / '.platformio/packages/framework-arduinoteensy/libraries/MIDI/src'
reader = (ROOT / 'lib/MidiReader/MidiReader.cpp').read_text(encoding='utf-8')
player = (ROOT / 'lib/AudioPlayer/AudioPlayer.cpp').read_text(encoding='utf-8')
manager = (ROOT / 'lib/PlayersManager/PlayersManager.cpp').read_text(encoding='utf-8')
player_header = (ROOT / 'lib/AudioPlayer/AudioPlayer.h').read_text(encoding='utf-8')
clock_source = (ROOT / 'lib/LillaClock/LillaClock.cpp').read_text(encoding='utf-8')
config = (ROOT / 'lib/config/config.h').read_text(encoding='utf-8')


def method(source, signature):
    match = re.search(r'^' + re.escape(signature) + r'[^\n]*\n\{.*?^\}', source, re.M | re.S)
    assert match, signature
    return match.group(0) + '\n'


prefix = r'''
#include <cassert>
#include <cmath>
#include "PlayerReadBudget.h"
#include <cstdint>
#include <deque>
#include <vector>
#include <iostream>
#include "MIDI.h"
#include "MidiInputBatch.h"
constexpr float AUDIO_SAMPLE_RATE = 44100.0f;
uint32_t clock_us = 0, clock_step = 0;
uint32_t audio_update_time_micros = 0;
uint32_t audio_update_cycle = 0, audio_player_emergency_stops = 0;
struct CallbackStub { unsigned calls = 0; void Update() { ++calls; } void Prepare_read_budget() {} } callbacks;
struct LillaClock
{
    CallbackStub *Players_Manager_ptr = &callbacks;
    bool stop_flag = true;
    CallbackStub *Filter_Biquad_Manager_ptr = &callbacks, *Delay_Manager_ptr = &callbacks, *Midi_reader_ptr = &callbacks;
    void update();
};
struct DebugSerial { template<class T> void print(T) {} template<class T> void println(T) {} void println() {} } Serial;
uint32_t micros() { const auto now = clock_us; clock_us += clock_step; return now; }
uint32_t millis() { return clock_us / 1000; }
struct Transport
{
    static constexpr bool thruActivated = false;
    std::deque<uint8_t> bytes;
    std::vector<uint8_t> inject;
    unsigned reads = 0;
    void begin() {}
    bool beginTransmission(midi::MidiType) { return true; }
    void endTransmission() {}
    void write(uint8_t) {}
    unsigned available() { return bytes.size(); }
    uint8_t read()
    {
        assert(!bytes.empty());
        const auto value = bytes.front();
        bytes.pop_front();
        ++reads;
        for (auto byte : inject) { bytes.push_back(byte); }
        inject.clear();
        return value;
    }
} Serial1;
midi::MidiInterface<Transport> MIDI(Serial1);
constexpr int CC_SETTINGS = 1, MIDI_LOOP = 2;
constexpr int MASTER_TRACK = 0;
constexpr uint32_t LOOP_MAX_DURATION_MS = 120000;
int Lilla_state = 0, LOOP_learning_track = 0;
bool display_wait = false, LOOP_learn_flag = false;
uint32_t LOOP_elements = 0, LOOP_learn_clock = 0, LOOP_time = 1000, LOOP_learn_end_time = 1000;
unsigned long LOOP_Clock() { return 0; }
bool LOOP_Is_master_recording() { return LOOP_learning_track == MASTER_TRACK; }
uint8_t CC_midi_controller = 0;
struct FakeManager
{
    unsigned begin = 0;
    void Begin_midi_batch() { ++begin; }
};
struct MidiReader
{
    bool midi_stop_flag = false;
    MidiInputBatch batch;
    FakeManager manager;
    FakeManager *Players_Manager = &manager;
    std::vector<MidiInputMessage> applied;
    unsigned loop_calls = 0;
    void Collect_messages();
    void Update();
    void Handle_message(const MidiInputMessage &message) { applied.push_back(message); }
    void Update_loops() { ++loop_calls; }
};
struct Envelope
{
    unsigned releases = 0;
    void Release_note() { ++releases; }
};
struct AudioPlayer
{
    PLAYER_STATE_MEMBERS
    bool warmup_for_play_again_flag = false, restart_flag = false, main_settings_editing_flag = false, pending_note_released = false;
    bool vibrato_flag = false;
    bool patch_release_pending = false;
    unsigned closes = 0;
    void Close_source() { ++closes; }
    void Enforce_cycle_deadline();
    float modulation_depth = 0;
    float pitch = 1.0f;
    int update_time = 0, mix_samples = 0;
    bool wavetable = false;
    float Current_read_us(uint32_t samples) { return 0.4f * pitch * samples; }
    float Next_block_read_us() const { return 0; } // Isolate batching and crossfade assignment from source reservation costs.
    bool Has_pending_edit() { return main_settings_editing_flag; }
    void Set_edit_mix_samples(uint8_t) {}
    float Read_pitch() { return pitch; }
    int Read_use_Wavetable() { return wavetable; }
    int Read_update_time() { return update_time; }
    void Set_mix_samples(uint8_t value) { mix_samples = value; }
    float pitch_note_wait = 0, velocity_gain_wait = 0;
    int patch_id_wait = 0, instrument_id_wait = 0, sound_id_wait = 0, note_wait = 0, track_wait = -1;
    int local_patch = 0, instrument_id = 0, note = 0, track = -1, channel = 0;
    uint32_t time_stamp = 0;
    Envelope envelope;
    Envelope *ADSR = &envelope;
    bool Has_pending_note(void) const;
    bool Needs_restart_mix(void) const;
    int Assigned_note(void) const;
    int Assigned_track(void) const;
    int Assigned_layer(void) const;
    int loop_layer = -1, loop_layer_wait = -1;
    int Assigned_instrument(void) const;
    int Assigned_patch(void) const;
    float target_volume = 0, target_bend = 1;
    void Update_volume(float volume) { target_volume = volume; }
    void Set_pitch_bend(float bend) { target_bend = bend; }
    void Panic_stop() { warmup_for_play_again_flag = restart_flag = pending_note_released = false; Finish_block(); }
    int Read_midi_channel() { return channel; }
    void Write_time_stamp(uint32_t value) { time_stamp = value; }
    void My_LED(bool) {}
    void Set_vibrato_flag(bool value) { vibrato_flag = value; }
    void Set_modulation(uint8_t value);
    void Get_ready_to_play(float, float, int, uint8_t, uint16_t, uint8_t);
    void Release_note();
    void Start_playing();
};
int Patch_id = 0;
constexpr int NO_TRACK = -1;
float LOOP_volume[4] = {0.25f, 0.5f, 1, 1};
struct PresetData { float volume; } Preset[2] = {{0.5f}, {1}};
constexpr int PLAYERS = 16;
struct PlayersManager
{
    AudioPlayer voices[PLAYERS];
    AudioPlayer *Player_ptr = voices;
    bool Player_booked[PLAYERS] = {};
    uint8_t restart_mix_first_player = 0;
    uint8_t modulation_value[16] = {};
    void Calculate_and_set_mix_samples();
    float Reserved_read_us() const { return 0; }
    int Get_span_for_all_cross_mix();
    float Get_cross_mix_time(int, int);
    void Begin_midi_batch();
    void Set_modulation(uint8_t, uint8_t);
    void Multicast_stop_players_for_NoteOff(int, int, int, int = -1);
    void Multicast_stop_players_for_loop_track(int);
    void Multicast_stop_players_for_loop_layer(int, int);
    void Multicast_all_notes_off(int);
    void Release_all_players_loop(int track = NO_TRACK);
    void Broadcast_pitch_bend(int channel, float bend);
    void Broadcast_volume();
    void Multicast_volume_for_instrument_edit(int instrument);
    static float Voice_volume(int instrument, int track);
};
'''


production = '\n'.join(line for line in config.splitlines() if line.startswith('static constexpr int AUDIO_')) + '\n'
production += method(clock_source, 'void LillaClock::update')
production += method(reader, 'void MidiReader::Collect_messages') + method(reader, 'void MidiReader::Update')
for name in ['Has_pending_note', 'Needs_restart_mix', 'Assigned_note', 'Assigned_track', 'Assigned_layer', 'Assigned_instrument', 'Assigned_patch']:
    return_type = 'bool' if name in ['Has_pending_note', 'Needs_restart_mix'] else 'int'
    production += method(player, return_type + ' AudioPlayer::' + name)
for name in ['Get_ready_to_play', 'Release_note', 'Set_modulation', 'Enforce_cycle_deadline']:
    production += method(player, 'void AudioPlayer::' + name)
for name in ['Begin_midi_batch', 'Set_modulation', 'Multicast_stop_players_for_NoteOff', 'Multicast_stop_players_for_loop_track', 'Multicast_stop_players_for_loop_layer', 'Multicast_all_notes_off', 'Release_all_players_loop', 'Broadcast_pitch_bend', 'Broadcast_volume', 'Multicast_volume_for_instrument_edit']:
    production += method(manager, 'void PlayersManager::' + name)
for signature in ['float PlayersManager::Voice_volume', 'int PlayersManager::Get_span_for_all_cross_mix', 'float PlayersManager::Get_cross_mix_time']:
    production += method(manager, signature)
production += method(manager, 'void PlayersManager::Calculate_and_set_mix_samples')
# Test the production pending-release completion block without mocking the complete audio renderer.
start = method(player, 'void AudioPlayer::Start_playing')
tail = start[start.index('    if (pending_note_released)'):]
production += 'void AudioPlayer::Start_playing()\n{\n    note = note_wait; track = track_wait; loop_layer = loop_layer_wait; instrument_id = instrument_id_wait; local_patch = patch_id_wait; state = isPoweredOn() ? PlayerState::Playing : PlayerState::Released;\n' + tail

tests = r'''
void reset()
{
    Serial1.bytes.clear(); Serial1.inject.clear(); Serial1.reads = 0;
    clock_us = 0; clock_step = 0; Lilla_state = 0; display_wait = false;
    LOOP_learn_flag = false; MIDI.begin(MIDI_CHANNEL_OMNI); MIDI.turnThruOff();
}
int main()
{
    reset();
    MidiReader reader;
    reader.Collect_messages();
    assert(Serial1.reads == 0 && reader.batch.count == 0);
    // Real parser: partial NoteOn persists between cycles; zero velocity is normalized to NoteOff.
    Serial1.bytes = {0x90, 60}; reader.Collect_messages();
    assert(reader.batch.count == 0 && Serial1.reads == 2);
    Serial1.bytes = {100, 60, 0}; reader.Collect_messages();
    assert(reader.batch.count == 2 && reader.batch.ordered[0].type == 0x90 && reader.batch.ordered[1].type == 0x80);
    reset();
    for (int value = 0; value < 20; ++value) { Serial1.bytes.insert(Serial1.bytes.end(), {0xB0, 1, static_cast<uint8_t>(value)}); }
    Serial1.bytes.insert(Serial1.bytes.end(), {0x90, 64, 100});
    reader.Collect_messages();
    assert(Serial1.reads == 63 && reader.batch.count == 1 && reader.batch.controls[0][2].data2 == 19);
    reset();
    for (int value = 0; value < 100; ++value) { Serial1.bytes.insert(Serial1.bytes.end(), {0xB0, 1, static_cast<uint8_t>(value)}); }
    reader.Collect_messages();
    assert(Serial1.reads == MidiInputBatch::Max_rx_bytes && reader.batch.count == 0 && Serial1.bytes.size() == 236);
    // Snapshot: bytes injected during a read are left for the following cycle.
    reset(); Serial1.bytes = {0x90}; Serial1.inject = {62, 100}; reader.Collect_messages();
    assert(Serial1.reads == 1 && Serial1.bytes.size() == 2 && reader.batch.count == 0);
    reader.Collect_messages(); assert(reader.batch.count == 1);
    // Capacity: ninth ordered message is untouched, not lost.
    reset();
    for (int note = 0; note < 9; ++note) { Serial1.bytes.insert(Serial1.bytes.end(), {0x90, static_cast<uint8_t>(note), 100}); }
    reader.Collect_messages(); assert(reader.batch.count == 8 && Serial1.bytes.size() == 3);
    reader.Collect_messages(); assert(reader.batch.count == 1 && reader.batch.ordered[0].data1 == 8);
    // Parse time is a maximum, including timer wraparound; there is no waiting loop.
    reset(); Serial1.bytes = {0x90, 60, 100}; clock_step = 50; reader.Collect_messages();
    assert(Serial1.reads == 1 && Serial1.bytes.size() == 2);
    reset(); clock_us = UINT32_MAX - 20; clock_step = 25; Serial1.bytes = {0x90, 60, 100}; reader.Collect_messages();
    assert(reader.batch.count == 1);
    reset();
    Serial1.bytes.insert(Serial1.bytes.end(), 100, 0xF8); reader.Collect_messages();
    assert(Serial1.reads <= MidiInputBatch::Max_rx_bytes && reader.batch.Full());
    reset();
    // Two independent channels and final values, preserving ordered notes and non-coalescible CCs.
    Serial1.bytes = {0xE0, 0, 64, 0xE1, 0, 70, 0xE0, 1, 65, 0xD0, 50, 0xD0, 60, 0x90, 60, 100, 0x80, 60, 0, 0xB0, 123, 0};
    reader.applied.clear(); reader.Update();
    assert(reader.batch.controls[0][0].data2 == 65 && reader.batch.controls[1][0].data2 == 70);
    assert(reader.batch.controls[0][1].data1 == 60 && reader.batch.count == 3);
    assert(reader.applied[3].type == 0x90 && reader.applied[4].type == 0x80 && reader.applied[5].data1 == 123);
    assert(reader.manager.begin == 1 && reader.loop_calls == 1);
    reset(); reader.midi_stop_flag = true; Serial1.bytes = {0x90, 60, 100}; reader.Update();
    assert(Serial1.reads == 0 && reader.loop_calls == 2);
    reader.midi_stop_flag = false; Lilla_state = CC_SETTINGS; Serial1.bytes = {0xB0, 7, 100, 0xB0, 8, 90}; reader.Collect_messages();
    assert(display_wait && CC_midi_controller == 7 && Serial1.bytes.size() == 3 && reader.batch.count == 0);
    reader.Collect_messages(); assert(Serial1.bytes.size() == 3);
    PlayersManager pm;
    auto &voice = pm.voices[0];
    voice.Get_ready_to_play(1, 1, 0, 0, 0, 60);
    voice.track_wait = 2; voice.Get_ready_to_play(1, 1, 0, 0, 0, 62);
    {
        PlayersManager layers;
        for (int id = 0; id < 4; ++id)
        {
            auto &item = layers.voices[id];
            item.state = AudioPlayer::PlayerState::Playing;
            item.note = 60;
            item.channel = 0;
            item.track = 1;
            item.loop_layer = id;
        }
        layers.Multicast_stop_players_for_NoteOff(0, 60, 1, 2);
        assert(!layers.voices[2].isPoweredOn());
        assert(layers.voices[0].isPoweredOn() && layers.voices[1].isPoweredOn() && layers.voices[3].isPoweredOn());
        layers.Multicast_stop_players_for_loop_layer(1, 1);
        assert(!layers.voices[1].isPoweredOn() && layers.voices[0].isPoweredOn() && layers.voices[3].isPoweredOn());
        auto &pending = layers.voices[3];
        pending.restart_flag = true;
        pending.track_wait = 1;
        pending.note_wait = 60;
        pending.loop_layer_wait = 0;
        layers.Multicast_stop_players_for_NoteOff(0, 60, 1, 3);
        assert(pending.isPoweredOn() && !pending.pending_note_released);
        layers.Multicast_stop_players_for_NoteOff(0, 60, 1, 0);
        assert(!pending.isPoweredOn() && pending.pending_note_released);
    }
    {
        PlayersManager routing;
        auto &queued = routing.voices[0];
        queued.Get_ready_to_play(1, 1, 0, 0, 0, 60);
        queued.track = 0;
        queued.track_wait = 1;
        queued.Get_ready_to_play(1, 1, 0, 1, 0, 65);
        queued.channel = 3;
        routing.Release_all_players_loop(0);
        assert(queued.Has_pending_note() && !queued.pending_note_released);
        routing.Broadcast_volume();
        assert(queued.target_volume == 0.5f);
        Preset[1].volume = 0.25f;
        routing.Multicast_volume_for_instrument_edit(1);
        assert(queued.target_volume == 0.125f);
        routing.Broadcast_pitch_bend(0, 2);
        assert(queued.target_bend == 1);
        routing.Broadcast_pitch_bend(3, 1.25f);
        assert(queued.target_bend == 1.25f);
        routing.Release_all_players_loop(1);
        assert(!queued.Has_pending_note());
        queued.track_wait = NO_TRACK;
        queued.Get_ready_to_play(1, 1, 0, 1, 0, 67);
        routing.Release_all_players_loop();
        assert(queued.Has_pending_note());
    }
    assert(voice.Read_midi_channel() == 0 && voice.Assigned_note() == 62 && voice.Assigned_track() == 2);
    pm.Multicast_stop_players_for_NoteOff(0, 62, -1); assert(voice.isPoweredOn());
    pm.Multicast_stop_players_for_NoteOff(0, 60, 2); assert(voice.isPoweredOn());
    pm.Multicast_stop_players_for_NoteOff(0, 62, 2); assert(!voice.isPoweredOn() && voice.pending_note_released);
    voice.Start_playing(); assert(voice.state == AudioPlayer::PlayerState::Released && voice.envelope.releases == 1);
    voice.Get_ready_to_play(1, 1, 0, 0, 0, 62); assert(voice.isPoweredOn() && !voice.pending_note_released);
    pm.Begin_midi_batch(); assert(pm.Player_booked[0]);
    pm.Calculate_and_set_mix_samples();
    assert(voice.mix_samples == AUDIO_BLOCK_SAMPLES); // The full-block tier must assign and account for one complete block.
    audio_update_time_micros = 3000;
    pm.Begin_midi_batch(); pm.Calculate_and_set_mix_samples(); assert(voice.mix_samples == 0);
    assert(pm.Get_span_for_all_cross_mix() == 0);
    audio_update_time_micros = 2685;
    pm.Begin_midi_batch(); pm.Calculate_and_set_mix_samples();
    assert(pm.Get_cross_mix_time(0, voice.mix_samples) <= 15);
    audio_update_time_micros = 0;
    pm.Multicast_all_notes_off(0); assert(voice.pending_note_released);
    voice.Get_ready_to_play(1, 1, 0, 0, 0, 62);
    pm.Multicast_stop_players_for_loop_track(2); assert(voice.pending_note_released);
    pm.voices[1].channel = 1;
    pm.Set_modulation(0, 127); pm.Set_modulation(1, 32);
    assert(pm.voices[0].modulation_depth == 1.0f && pm.voices[1].modulation_depth == 32 / 127.0f);
    pm.Set_modulation(0, 0); assert(!pm.voices[0].vibrato_flag && pm.voices[1].vibrato_flag);
    // The shared cycle clock is reset even while control callbacks are paused.
    LillaClock clock;
    audio_update_time_micros = 5000;
    clock.update(); assert(audio_update_time_micros == 0 && audio_update_cycle == 1 && callbacks.calls == 0);
    clock.stop_flag = false; clock.update(); assert(audio_update_cycle == 2 && callbacks.calls == 3);
    // Emergency protection includes time spent before Player 0 and discards queued restarts safely.
    voice.state = AudioPlayer::PlayerState::Playing;
    voice.warmup_for_play_again_flag = true; voice.restart_flag = true;
    voice.pending_note_released = true; voice.main_settings_editing_flag = true; voice.patch_release_pending = true;
    audio_update_time_micros = AUDIO_PLAYER_DEADLINE_US - 1;
    voice.Enforce_cycle_deadline(); assert(voice.state == AudioPlayer::PlayerState::Playing && voice.closes == 0);
    audio_update_time_micros = AUDIO_PLAYER_DEADLINE_US;
    voice.Enforce_cycle_deadline();
    assert(voice.state == AudioPlayer::PlayerState::Idle && !voice.isPlaying() && !voice.isPoweredOn() && voice.closes == 1);
    assert(!voice.warmup_for_play_again_flag && !voice.restart_flag && !voice.pending_note_released && !voice.main_settings_editing_flag && !voice.patch_release_pending);
    assert(audio_player_emergency_stops == 1 && audio_update_time_micros == AUDIO_PLAYER_DEADLINE_US);
    voice.Enforce_cycle_deadline(); assert(audio_player_emergency_stops == 1 && voice.closes == 1);
    audio_player_emergency_stops = UINT32_MAX; voice.state = AudioPlayer::PlayerState::Playing;
    voice.Enforce_cycle_deadline(); assert(audio_player_emergency_stops == UINT32_MAX);
    // One individual crossfade fits: rotate through all voices instead of favoring low indices.
    PlayersManager fair;
    for (auto &candidate : fair.voices)
    {
        candidate.Get_ready_to_play(1, 1, 0, 0, 0, 60);
        candidate.Get_ready_to_play(1, 1, 0, 0, 0, 62);
    }
    audio_update_time_micros = AUDIO_PLAYER_DEADLINE_US - AUDIO_PLAYER_PROCESSING_US - 20;
    for (int first = 0; first < PLAYERS; ++first)
    {
        fair.Begin_midi_batch(); fair.Calculate_and_set_mix_samples();
        for (int id = 0; id < PLAYERS; ++id)
        {
            assert(fair.voices[id].mix_samples == (id == first ? 32 : 0));
        }
    }
    assert(fair.restart_mix_first_player == 0);
    audio_update_time_micros = 0;
    fair.Begin_midi_batch(); fair.Calculate_and_set_mix_samples();
    assert(fair.restart_mix_first_player == 1); // Every scheduled transition block advances the fairness cursor.
    for (const auto &candidate : fair.voices) { assert(candidate.mix_samples == AUDIO_BLOCK_SAMPLES); }
    std::cout << "PASS: real MIDI parsing, bounded non-blocking collection, coalescing, order, backpressure, CC learn, pending NoteOff and batch accounting\n";
}
'''

compiler = shutil.which('g++') or r'C:\msys64\ucrt64\bin\g++.exe'
with tempfile.TemporaryDirectory(prefix='lilla-midi-') as directory:
    cpp = Path(directory) / 'midi.cpp'
    exe = Path(directory) / ('midi.exe' if os.name == 'nt' else 'midi')
    cpp.write_text(with_player_state(prefix + production + tests, "Idle"), encoding='utf-8', newline='\r\n')
    subprocess.run([compiler, AUDIO_BLOCK_FLAG, '-std=c++20', '-Wall', '-Wextra', '-I' + str(MIDI_LIB), '-I' + str(ROOT / 'lib/MidiReader'), '-I' + str(ROOT / 'lib/AudioPlayer'), '-I' + str(ROOT / 'lib/config'), str(cpp), str(ROOT / 'lib/AudioPlayer/PlayerAntialias.cpp'), str(ROOT / 'lib/AudioPlayer/PlayerReadBudget.cpp'), str(ROOT / 'lib/MidiReader/MidiInputBatch.cpp'), '-o', str(exe)], check=True)
    environment = os.environ.copy()
    environment['PATH'] = str(Path(compiler).parent) + os.pathsep + environment.get('PATH', '')
    subprocess.run([str(exe)], check=True, env=environment)
