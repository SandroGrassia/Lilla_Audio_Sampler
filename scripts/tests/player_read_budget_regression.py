"""Exercise production read forecasting, atomic admission and crossfade budgeting on the host."""
from audio_block_fixture import AUDIO_BLOCK_FLAG
from pathlib import Path
from player_state_fixture import with_player_state
import os
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
manager = (ROOT / 'lib/PlayersManager/PlayersManager.cpp').read_text(encoding='utf-8')
player = (ROOT / 'lib/AudioPlayer/AudioPlayer.cpp').read_text(encoding='utf-8')
main = (ROOT / 'src/main.cpp').read_text(encoding='utf-8')


def method(source, signature):
    """Extract the production definition, retaining its actual branches and arithmetic."""
    match = re.search(r'^' + re.escape(signature) + r'[^\n]*\n\{.*?^\}', source, re.M | re.S)
    assert match, signature
    return match.group(0) + '\n'


prefix = r'''
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <random>
#include "PlayerReadBudget.h"
#include "PlaybackProfile.h"
constexpr int PLAYERS = 16;
constexpr float AUDIO_SAMPLE_RATE = 44100.0f;
AUDIO_TIMING_CONSTANTS
constexpr int LOOP_FWD = 2, LOOP_FWD_REV = 3, LOOP_REV_FWD = 4, LOOP_REV = 5;
constexpr int FIRST_RECORDING_FILE = 100, FIRST_LIVE_SAMPLING_FILE = 200;
constexpr float MIN_PITCH = 0.1f;
constexpr int NOTE_NUMBERS = 128;
float pitch_from_note[NOTE_NUMBERS];
int Patch_id = 0, LS_XY_delta = 10000, LS_buffer_dim = 32768;
uint32_t audio_update_time_micros = 0, audio_update_cycle = 1;
enum Storage { Flash, Psram };
struct AudioFileSource { Storage storage = Flash; };
float constrain(float value, float low, float high) { return value < low ? low : (value > high ? high : value); }
struct PresetStub
{
    bool precedence = false, use_Wavetable = false;
    uint8_t lock = 0;
    int file = 0, mode = 0, A = 0, B = 9999, Noclick = 0, slide = 0;
    float pitch = 1;
    AudioFileSource source;
} Preset[16];

namespace RealVoice
{
struct AudioPlayer
{
    PLAYER_STATE_MEMBERS
    int file_id = 0, file_id_wait = 0;
    bool use_Wavetable = false, use_Wavetable_wait = false, use_Wavetable_E = false;
    uint8_t tone_filter_level = 0, tone_filter_level_wait = 0;
    AudioFileSource source_now, source_wait;
    int mode_player = 0, mode_player_wait = 0, mode_player_E = 0;
    int A_Flash_sample = 0, B_Flash_sample = 9999, A_Flash_sample_wait = 0, B_Flash_sample_wait = 9999, A_Flash_sample_E = 0, B_Flash_sample_E = 9999;
    int slide_step = 0, slide_step_wait = 0, slide_step_E = 0;
    bool slide_active = false;
    int delta_Noclick = 0, delta_Noclick_wait = 0, delta_Noclick_E = 0;
    float pitch_bend_wait = 1;
    float pitch_bend = 1, pitch_vibrato = 1, pitch_based_gain_correction = 1;
    void Update_pitch();
    float Read_pitch();
    float pitch = 1; // Already applied pitch can survive until an outgoing crossfade is harvested.
    float pitch_tune = 1, pitch_tune_wait = 1, pitch_note = 1, pitch_note_wait = 1;
    float pitch_limit = 2.8f, pitch_limit_wait = 16, pitch_limit_E = 24;
    bool live_restart_pending = false;
    bool pitch_tune_flag = false, warmup_for_play_again_flag = false, restart_flag = false, main_settings_editing_flag = false;
    bool pending_note_released = false, patch_release_pending = false;
    bool rendered_block_valid = true, budget_tail_pending = false;
    int16_t block[AUDIO_BLOCK_SAMPLES] = {}, budget_tail_sample = 0;
    float pan_gain_L = .5f, pan_gain_R = .7f, budget_tail_pan_L = 0, budget_tail_pan_R = 0;
    struct audio_block_t { int16_t data[AUDIO_BLOCK_SAMPLES] = {}; } output[2];
    unsigned allocated = 0, released = 0, transmitted = 0;
    int fail_allocation = -1;
    audio_block_t *allocate() { const unsigned index = allocated++; return static_cast<int>(index) == fail_allocation ? nullptr : &output[index % 2]; }
    void release(audio_block_t *) { ++released; }
    void transmit(audio_block_t *, int) { ++transmitted; }
    void Render_budget_tail();
    unsigned closed = 0;
    void Close_source() { ++closed; }
    void My_LED(bool) {}
    bool Has_pending_note() const { return warmup_for_play_again_flag || restart_flag; }
    PlayerReadBudget::Plan Get_read_plan(bool pending = false, bool edited = false, bool reserve_modulation = true) const;
    float Reserved_read_us() const;
    float Current_read_us(uint32_t) const;
    float Next_block_read_us() const;
    void Retire_for_read_budget();
};
'''
prefix = prefix.replace('AUDIO_TIMING_CONSTANTS', '\n'.join(line for line in (ROOT / 'lib/config/config.h').read_text(encoding='utf-8').splitlines() if line.startswith('static constexpr int AUDIO_')))
production = ''.join(method(player, signature) for signature in [
    'PlayerReadBudget::Plan AudioPlayer::Get_read_plan',
    'float AudioPlayer::Reserved_read_us',
    'float AudioPlayer::Current_read_us',
    'float AudioPlayer::Next_block_read_us',
    'void AudioPlayer::Retire_for_read_budget',
    'void AudioPlayer::Update_pitch',
    'float AudioPlayer::Read_pitch',
] )
# Execute the real source-free rendering branch with deterministic allocation failures.
update = method(player, 'void AudioPlayer::update')
tail = update[update.index('    if (budget_tail_pending)'):update.index('    if (patch_release_pending')]
production += 'void AudioPlayer::Render_budget_tail()\n{\n' + tail + '}\n}\n'
production += r'''
struct AudioPlayer
{
    float cost = 0, forecast = -1, extra_per_sample = 0.5f;
    bool playing = false, powered = true, protection = false, pending = false, editing = false;
    int instrument = 0, patch = 0, mix = 0;
    unsigned timestamp = 0, retired = 0;
    float Reserved_read_us() const { return playing ? cost : 0; }
    float Next_block_read_us() const { return playing ? (forecast < 0 ? cost : forecast) : 0; }
    float Current_read_us(uint32_t samples) const { return playing ? extra_per_sample * samples : 0; }
    bool isPlaying() const { return playing; }
    bool isPoweredOn() const { return powered; }
    bool Has_pending_note() const { return pending; }
    bool Needs_restart_mix() const { return pending; }
    bool Has_pending_edit() const { return editing; }
    int Read_instrument() const { return instrument; }
    int Assigned_patch() const { return patch; }
    bool Read_precedence() const { return protection; }
    unsigned Read_time_stamp() const { return timestamp; }
    void Retire_for_read_budget() { ++retired; playing = pending = editing = false; }
    void Set_mix_samples(uint8_t samples) { mix = samples; }
    void Set_edit_mix_samples(uint8_t samples) { if (editing) { mix = samples; } }
};
uint32_t millis() { return 20; }
struct PlayersManager
{

    AudioPlayer voices[PLAYERS];
    AudioPlayer *Player_ptr = voices;
    bool Player_booked[PLAYERS] = {};
    uint8_t restart_mix_first_player = 0;
    PlayerReadBudget::Plan New_read_plan(uint8_t, float) const;
    float Reserved_read_us() const;
    bool Admit_read_budget(int, uint8_t, float);
    void Prepare_read_budget();
    void Calculate_and_set_mix_samples();
    int Get_span_for_all_cross_mix();
    float Get_cross_mix_time(int, int);
};
'''

production += ''.join(method(manager, signature) for signature in [
    'PlayerReadBudget::Plan PlayersManager::New_read_plan',
    'float PlayersManager::Reserved_read_us',
    'bool PlayersManager::Admit_read_budget',
    'void PlayersManager::Prepare_read_budget',
    'void PlayersManager::Calculate_and_set_mix_samples',
    'int PlayersManager::Get_span_for_all_cross_mix',
    'float PlayersManager::Get_cross_mix_time',
])

tests = r'''
int main()
{
    using namespace PlayerReadBudget;
    Plan p;
    p.span = 10000;
    const float flash = Estimate(p, AUDIO_BLOCK_SAMPLES);
    p.source = PlayerReadSource::Psram;
    const float psram = Estimate(p, AUDIO_BLOCK_SAMPLES);
    p.source = PlayerReadSource::Ram;
    assert(flash > psram && psram > Estimate(p, AUDIO_BLOCK_SAMPLES));
    p.pitch = 80;
    assert(std::isinf(Estimate(p, AUDIO_BLOCK_SAMPLES)));
    p.pitch = 1;
    p.source = PlayerReadSource::Psram;
    p.loop = true; p.span = 300; p.crossfade = 100;
    assert(Estimate(p, AUDIO_BLOCK_SAMPLES) > psram);
    p.span = 1; p.pingpong = true;
    assert(std::isinf(Estimate(p, AUDIO_BLOCK_SAMPLES)));

    // Live FWD plans reserve the dynamic 32-sample mix for active, pending and edited voices.
    RealVoice::AudioPlayer live_loop;
    live_loop.file_id = live_loop.file_id_wait = FIRST_LIVE_SAMPLING_FILE;
    live_loop.mode_player = live_loop.mode_player_wait = live_loop.mode_player_E = LOOP_FWD;
    live_loop.delta_Noclick = live_loop.delta_Noclick_wait = live_loop.delta_Noclick_E = 128;
    assert(live_loop.Get_read_plan().crossfade == 32);
    assert(live_loop.Get_read_plan(true).crossfade == 32);
    assert(live_loop.Get_read_plan(false, true).crossfade == 32);

    // Forecast the maximum modulation and clamp it to the actual source ceiling.
    RealVoice::AudioPlayer real;
    real.pitch_note = 2;
    const float unlocked_cost = real.Reserved_read_us();
    real.tone_filter_level = 80 | 128;
    assert(real.Get_read_plan().antialias && real.Get_read_plan(false, true).antialias);
    assert(!real.Get_read_plan(true).antialias && real.Reserved_read_us() > unlocked_cost);
    real.tone_filter_level = false;
    real.tone_filter_level_wait = 38 | 128;
    assert(!real.Get_read_plan().antialias && real.Get_read_plan(true).antialias);
    real.tone_filter_level_wait = false;
    real.pitch_limit = 2.5f; // Place the source ceiling below the reduced maximum bend reservation.
    assert(real.Get_read_plan().pitch == real.pitch_limit);
    real.pitch = 4; assert(real.Get_read_plan().pitch == 4); // Lowering a setting cannot hide the outgoing applied pitch.
    real.pitch = 1;
    real.source_now.storage = Psram; real.pitch_limit = 16;
    assert(std::abs(real.Get_read_plan().pitch - 2 * Maximum_modulation) < .0001f);
    real.source_wait.storage = Psram; real.pitch_note_wait = 8;
    const float old = real.Reserved_read_us();
    real.warmup_for_play_again_flag = true;
    const float pending = Estimate(real.Get_read_plan(true), AUDIO_BLOCK_SAMPLES);
    assert(real.Reserved_read_us() == pending && pending > old);
    assert(real.Reserved_read_us() < old + pending); // Sequential restart reserves max, crossfade adds the old segment separately.
    real.main_settings_editing_flag = true; real.pitch_limit_E = 24;
    real.block[AUDIO_BLOCK_SAMPLES - 1] = 1234;
    real.Retire_for_read_budget();
    assert(real.Reserved_read_us() == 0 && real.closed == 1 && real.budget_tail_pending);
    assert(real.budget_tail_sample == 1234 && real.budget_tail_pan_L == .5f);
    assert(!real.Has_pending_note() && !real.main_settings_editing_flag && !real.isPoweredOn());
    real.Retire_for_read_budget(); assert(real.closed == 1);
    real.fail_allocation = 1; real.Render_budget_tail();
    assert(real.budget_tail_pending && real.released == 1 && real.transmitted == 0);
    real.allocated = real.released = 0; real.fail_allocation = -1;
    real.Render_budget_tail();
    assert(!real.budget_tail_pending && real.transmitted == 2 && real.released == 2);
    assert(real.output[0].data[0] == 617 && real.output[0].data[AUDIO_BLOCK_SAMPLES - 1] == 0);
    assert(real.output[1].data[AUDIO_BLOCK_SAMPLES - 1] == 0 && real.closed == 1);

    RealVoice::AudioPlayer bend_test;
    bend_test.tone_filter_level = 50 | 128;
    bend_test.pitch_note = 1.9f;
    bend_test.pitch_bend = MAX_PITCH_BEND;
    assert(bend_test.Get_read_plan().antialias);
    bend_test.pitch_note = 2.1f;
    bend_test.pitch_bend = 1.0f / MAX_PITCH_BEND;
    assert(!bend_test.Get_read_plan().antialias);
    bend_test.pitch_tune_flag = true;
    bend_test.pitch_tune_wait = 0.9f;
    assert(bend_test.Get_read_plan().antialias); // A queued downward tune can re-enable filtering.
    bend_test.pitch_note = 1.9f;
    bend_test.pitch_tune_wait = 1.2f;
    assert(bend_test.Get_read_plan().antialias); // Keep the outgoing filtered block reserved.
    RealVoice::AudioPlayer limit_test;
    for (const float ceiling : {MAX_PITCH_FLASH, MAX_PITCH_PSRAM, MAX_PITCH_WAVETABLE, MAX_PITCH_LIVE})
    {
        limit_test.pitch_limit = ceiling;
        limit_test.pitch_note = 40;
        limit_test.pitch_tune = 1.6f;
        limit_test.pitch_bend = MAX_PITCH_BEND;
        limit_test.pitch_vibrato = MAX_PITCH_VIBRATO;
        limit_test.Update_pitch();
        assert(limit_test.pitch == ceiling);
    }
    RealVoice::AudioPlayer preview_limit;
    preview_limit.file_id = SdSoundSource::PREVIEW;
    preview_limit.pitch_limit = MAX_PITCH_PSRAM;
    preview_limit.pitch_note = 128.0f;
    preview_limit.pitch_tune = 2.0f;
    preview_limit.pitch_bend = MAX_PITCH_BEND;
    preview_limit.pitch_vibrato = MAX_PITCH_VIBRATO;
    preview_limit.Update_pitch();
    assert(preview_limit.pitch == 8.0f);
    preview_limit.source_now.storage = Psram;
    const auto preview_plan = preview_limit.Get_read_plan();
    assert(!preview_plan.live && preview_plan.pitch == 8.0f && preview_plan.source == PlayerReadSource::Psram);
    preview_limit.file_id = SdSoundSource::FIRST;
    preview_limit.Update_pitch();
    assert(preview_limit.pitch == MAX_PITCH_PSRAM);
    assert(MAX_PITCH_BASE == 8 && MAX_PITCH_FLASH == 5);
    assert(std::abs(MAX_PITCH_PSRAM - 10.678719f) < 0.00001f);
    assert(MAX_PITCH_LIVE == MAX_PITCH_PSRAM && MAX_PITCH_WAVETABLE == MAX_PITCH_PSRAM);
    assert(Playback_pitch_limit(false, false, true) == MAX_PITCH_LIVE);
    assert(Playback_pitch_limit(false, true, true) == MAX_PITCH_LIVE);
    assert(Playback_pitch_limit(true, true, true) == MAX_PITCH_LIVE);
    assert(Playback_pitch_limit(false, true, false) == MAX_PITCH_PSRAM);
    assert(Playback_pitch_limit(true, true, false) == MAX_PITCH_WAVETABLE);

    // Exercise the real keyboard table: 36 keys mean 36, 18, 9 or 4.5 semitones.
    PlayersManager keyboard_forecast;
    RealVoice::AudioPlayer keyboard;
    keyboard.source_now.storage = keyboard.source_wait.storage = Psram;
    keyboard.pitch_limit = keyboard.pitch_limit_wait = keyboard.pitch_limit_E = MAX_PITCH_PSRAM;
    Preset[0].source.storage = Psram;
    for (int step = 0; step < 4; ++step)
    {
        Calc_pitch_from_note(step);
        keyboard.pitch_note = pitch_from_note[96];
        keyboard.Update_pitch();
        assert(std::abs(12.0f * std::log2(keyboard.pitch) - 36.0f / (1 << step)) < 0.0001f);
        for (int note = 0; note < NOTE_NUMBERS; ++note)
        {
            keyboard.pitch_note = keyboard.pitch_note_wait = pitch_from_note[note];
            for (float tuning : {0.5f, 1.0f, 2.0f, 8.0f})
            {
                keyboard.pitch_tune = keyboard.pitch_tune_wait = Preset[0].pitch = tuning;
                const double semitones = (note - 60.0) / (1 << step) + 12.0 * std::log2(tuning);
                const double folded = semitones > 36.0 ? semitones - 12.0 * std::ceil((semitones - 36.0) / 12.0) : semitones;
                const double base = std::exp2(folded / 12.0);
                const float reserved = std::max(static_cast<double>(MIN_PITCH), base * std::exp2(5.0 / 12.0));
                assert(std::abs(keyboard_forecast.New_read_plan(0, pitch_from_note[note]).pitch - reserved) < 0.00001f);
                for (float bend : {1.0f / MAX_PITCH_BEND, 1.0f, MAX_PITCH_BEND})
                {
                    keyboard.pitch_bend = keyboard.pitch_bend_wait = bend;
                    for (float vibrato : {1.0f / MAX_PITCH_VIBRATO, 1.0f, MAX_PITCH_VIBRATO})
                    {
                        keyboard.pitch_vibrato = vibrato;
                        keyboard.Update_pitch();
                        const float expected = std::max(static_cast<double>(MIN_PITCH), base * bend * vibrato);
                        assert(std::abs(keyboard.pitch - expected) < 0.00001f);
                        assert(keyboard.Read_pitch() == keyboard.pitch);
                        assert(std::abs(keyboard.Get_read_plan().pitch - reserved) < 0.00001f);
                        assert(std::abs(keyboard.Get_read_plan(true).pitch - reserved) < 0.00001f);
                        assert(std::abs(keyboard.Get_read_plan(false, true).pitch - reserved) < 0.00001f);
                        assert(keyboard.Get_read_plan(false, false, false).pitch >= keyboard.pitch);
                    }
                }
            }
        }
        keyboard.pitch_tune = keyboard.pitch_bend = keyboard.pitch_vibrato = 1;
    }
    Preset[0] = {};

    // Octave crossings must reserve the larger folded pitch on either side of a queued tuning edit.
    RealVoice::AudioPlayer crossing;
    crossing.pitch_limit = crossing.pitch_limit_wait = crossing.pitch_limit_E = MAX_PITCH_PSRAM;
    crossing.pitch_note = crossing.pitch_note_wait = 8;
    crossing.pitch_tune_flag = true;
    for (bool upwards : {false, true})
    {
        crossing.pitch_tune = upwards ? 0.99f : 1.01f;
        crossing.pitch_tune_wait = upwards ? 1.01f : 0.99f;
        crossing.Update_pitch();
        assert(std::abs(crossing.Get_read_plan().pitch - 7.92f * Maximum_modulation) < 0.00001f);
        assert(std::abs(crossing.Get_read_plan(false, true).pitch - 7.92f * Maximum_modulation) < 0.00001f);
        crossing.warmup_for_play_again_flag = true;
        const float incoming = upwards ? 4.04f : 7.92f;
        assert(std::abs(crossing.Get_read_plan(true).pitch - incoming * Maximum_modulation) < 0.00001f);
        crossing.warmup_for_play_again_flag = false;
    }
    for (const int requested : {24, 35, 36, 37, 48, 49, 60, 61, 96})
    {
        const int expected = requested <= 36 ? requested : 25 + (requested - 37) % 12;
        const float folded = Fold_base_pitch(std::exp2(requested / 12.0f));
        assert(std::abs(12.0f * std::log2(folded) - expected) < 0.0001f);
    }

    const int live_prefetch = static_cast<int>(std::ceil((AUDIO_BLOCK_SAMPLES - 1) * MAX_PITCH_LIVE)) + 2 + PlayerAntialias::History(MAX_PITCH_LIVE);
    assert(live_prefetch < 5292 - PlayerReadBudget::Live_noclick_samples); // Even fractional/filter context stays below the minimum 120 ms loop.
    const float cost_scale = AUDIO_BLOCK_SAMPLES / 64.0f;
    assert(AUDIO_READ_BUDGET_US == 900 * cost_scale);
    Plan sliding;
    sliding.source = PlayerReadSource::Flash;
    sliding.loop = true;
    sliding.span = 600;
    sliding.crossfade = 300;
    const float static_cost = Estimate(sliding, AUDIO_BLOCK_SAMPLES);
    sliding.dynamic_crossfade = true;
    assert(Estimate(sliding, AUDIO_BLOCK_SAMPLES) > static_cost);
    RealVoice::AudioPlayer moving;
    moving.slide_step = 10;
    moving.slide_active = true;
    moving.slide_step_wait = -10;
    moving.slide_step_E = 20;
    assert(moving.Get_read_plan().dynamic_crossfade);
    assert(moving.Get_read_plan(true).dynamic_crossfade);
    assert(moving.Get_read_plan(false, true).dynamic_crossfade);
    moving.mode_player = moving.mode_player_E = LOOP_REV;
    moving.slide_step_E = 0;
    assert(moving.Get_read_plan(false, true).dynamic_crossfade); // Trimming a frozen sliding window still blends directly from the source.
    moving.mode_player_E = LOOP_FWD;
    assert(!moving.Get_read_plan(false, true).dynamic_crossfade); // A direction change with zero SLIDE returns to a stationary reader.
    Plan high;
    high.pitch = (PlayerAntialias::Basket_capacity - PlayerAntialias::History_base - 2) / (AUDIO_BLOCK_SAMPLES - 1 + PlayerAntialias::History_per_pitch); high.span = 10000;
    high.antialias = true;
    high.source = PlayerReadSource::Psram;
    assert(std::isfinite(Estimate(high, AUDIO_BLOCK_SAMPLES)));
    high.source = PlayerReadSource::Ram;
    assert(std::isfinite(Estimate(high, AUDIO_BLOCK_SAMPLES)));
    high.pitch += 1;
    assert(std::isinf(Estimate(high, AUDIO_BLOCK_SAMPLES)));
    PlayersManager forecast;
    Preset[0].source.storage = Psram; Preset[0].pitch = 8;
    assert(!forecast.New_read_plan(0, 8).antialias);
    Preset[0].lock = 80 | 128;
    assert(!forecast.New_read_plan(0, 8).antialias);
    assert(forecast.New_read_plan(0, 0.25f).antialias);
    assert(forecast.New_read_plan(0, 8).pitch == MAX_PITCH_PSRAM);
    Preset[0].use_Wavetable = true;
    assert(forecast.New_read_plan(0, 8).source == PlayerReadSource::Ram);
    Preset[0].file = FIRST_LIVE_SAMPLING_FILE;
    assert(forecast.New_read_plan(0, 8).source == PlayerReadSource::Psram);
    assert(forecast.New_read_plan(0, 8).pitch == MAX_PITCH_LIVE);
    Preset[0] = {};

    for (int mode : {LOOP_FWD, LOOP_FWD_REV, LOOP_REV_FWD, LOOP_REV})
    {
        Preset[0].mode = mode;
        Preset[0].Noclick = 100;
        const auto stationary = forecast.New_read_plan(0, 1);
        Preset[0].slide = -25;
        const auto sliding_plan = forecast.New_read_plan(0, 1);
        assert(sliding_plan.dynamic_crossfade == (mode == LOOP_FWD || mode == LOOP_REV));
        if (sliding_plan.dynamic_crossfade)
        {
            assert(Estimate(sliding_plan, AUDIO_BLOCK_SAMPLES) > Estimate(stationary, AUDIO_BLOCK_SAMPLES));
        }
        Preset[0].slide = 0;
    }
    Preset[0] = {};

    // A lower next-block forecast grants fades without changing admission reservations.
    RealVoice::AudioPlayer bounded;
    const float admission = bounded.Reserved_read_us();
    assert(bounded.Next_block_read_us() < admission);
    bounded.pitch_bend_wait = MAX_PITCH_BEND;
    assert(std::abs(bounded.Next_block_read_us() - admission) < .001f);
    bounded.pitch_bend_wait = 1;
    bounded.pitch = 2.5f;
    assert(bounded.Get_read_plan(false, false, false).pitch >= 2.5f);
    bounded.warmup_for_play_again_flag = true;
    bounded.pitch_note_wait = 2;
    assert(bounded.Next_block_read_us() >= Estimate(bounded.Get_read_plan(true, false, false), AUDIO_BLOCK_SAMPLES));
    bounded.main_settings_editing_flag = true;
    bounded.mode_player_E = LOOP_FWD;
    assert(bounded.Next_block_read_us() >= Estimate(bounded.Get_read_plan(false, true, false), AUDIO_BLOCK_SAMPLES));
    bounded.state = RealVoice::AudioPlayer::PlayerState::Idle;
    assert(bounded.Next_block_read_us() == 0 && bounded.Current_read_us(64) == 0);
    PlayersManager spare;
    spare.voices[0].playing = spare.voices[1].playing = true;
    spare.voices[0].cost = spare.voices[1].cost = (AUDIO_READ_BUDGET_US - 50) / 2;
    spare.voices[0].forecast = spare.voices[1].forecast = 225;
    spare.voices[0].pending = spare.voices[1].pending = true;
    spare.Prepare_read_budget();
    assert(spare.Reserved_read_us() == AUDIO_READ_BUDGET_US - 50);
    assert(spare.voices[0].mix == AUDIO_BLOCK_SAMPLES && spare.voices[1].mix == AUDIO_BLOCK_SAMPLES);
    assert(spare.voices[0].retired + spare.voices[1].retired == 0);

    // Insufficient eligible budget rejects atomically: no partial voice theft.
    PlayersManager denied;
    for (int i = 0; i < 3; ++i)
    {
        denied.voices[i].playing = true; denied.voices[i].cost = 300 * cost_scale;
        denied.voices[i].instrument = i == 0 ? 0 : 1;
        denied.voices[i].protection = i != 0;
    }
    assert(!denied.Admit_read_budget(3, 0, 500 * cost_scale));
    for (int i = 0; i < 3; ++i) { assert(denied.voices[i].playing); }
    assert(!denied.Admit_read_budget(3, 0, INFINITY));

    // Multiple victims, preserving unrelated protected and already booked voices.
    PlayersManager multiple;
    for (int i = 0; i < 4; ++i)
    {
        multiple.voices[i].playing = true; multiple.voices[i].cost = 200 * cost_scale;
        multiple.voices[i].timestamp = i; multiple.voices[i].powered = false;
    }
    multiple.voices[0].instrument = 1; multiple.voices[0].protection = true;
    multiple.Player_booked[1] = true;
    assert(multiple.Admit_read_budget(4, 0, 500 * cost_scale));
    assert(multiple.voices[0].playing && multiple.voices[1].playing);
    assert(!multiple.voices[2].playing && !multiple.voices[3].playing);
    assert(multiple.voices[2].retired == 1 && multiple.voices[3].retired == 1);

    // Both budget paths prefer the older voice across the 32-bit millisecond rollover.
    for (bool revalidate : {false, true})
    {
        PlayersManager rollover;
        for (int i = 0; i < 2; ++i)
        {
            rollover.voices[i].playing = true;
            rollover.voices[i].cost = AUDIO_READ_BUDGET_US / 2 + (revalidate ? 1 : 0);
        }
        rollover.voices[0].timestamp = 5;
        rollover.voices[1].timestamp = UINT32_MAX - 9;
        if (revalidate)
        {
            rollover.Prepare_read_budget();
        }
        else
        {
            assert(rollover.Admit_read_budget(2, 0, 1));
        }
        assert(rollover.voices[0].playing && !rollover.voices[1].playing);
    }

    // A cheaper replacement can retire its expensive old source immediately.
    PlayersManager cheaper;
    cheaper.voices[0].playing = cheaper.voices[1].playing = true;
    cheaper.voices[0].cost = 700 * cost_scale; cheaper.voices[1].cost = 250 * cost_scale;
    assert(cheaper.Admit_read_budget(0, 0, 200 * cost_scale));
    assert(!cheaper.voices[0].playing && cheaper.voices[1].playing);

    // Runtime growth is caught before reads, including edits of protected notes.
    PlayersManager edited;
    for (int i = 0; i < 3; ++i)
    {
        edited.voices[i].playing = true; edited.voices[i].cost = 500 * cost_scale;
        edited.voices[i].protection = i != 0;
    }
    edited.Prepare_read_budget();
    assert(edited.Reserved_read_us() <= AUDIO_READ_BUDGET_US);
    assert(edited.voices[0].retired == 1 && edited.voices[1].retired + edited.voices[2].retired == 1);

    // Share the same spare time between restarts and edits; elapsed control work caps it further.
    PlayersManager fades;
    fades.voices[0].playing = fades.voices[1].playing = true;
    fades.voices[0].cost = fades.voices[1].cost = (AUDIO_READ_BUDGET_US - 50) / 2;
    fades.voices[0].pending = true; fades.voices[1].editing = true;
    fades.Prepare_read_budget();
    assert(fades.Reserved_read_us() + fades.Get_cross_mix_time(0, fades.voices[0].mix) + fades.Get_cross_mix_time(1, fades.voices[1].mix) <= AUDIO_READ_BUDGET_US);
    assert(fades.voices[0].mix == 64 && fades.voices[1].mix == 0);
    assert(std::abs(fades.Get_cross_mix_time(0, fades.voices[0].mix) + fades.Get_cross_mix_time(1, fades.voices[1].mix) - 44.8f) < .001f);
    audio_update_time_micros = AUDIO_PLAYER_DEADLINE_US;
    fades.Prepare_read_budget();
    assert(fades.voices[0].mix == 0 && fades.voices[1].mix == 0);
    fades.voices[0].playing = fades.voices[1].playing = false;
    fades.voices[0].pending = fades.voices[1].editing = false;
    fades.Prepare_read_budget(); assert(fades.Reserved_read_us() == 0);
    audio_update_time_micros = 0;

    // Randomized admission: either commit a fitting set or leave every incumbent intact.
    std::mt19937 rng(20260917);
    for (int iteration = 0; iteration < 10000; ++iteration)
    {
        PlayersManager trial;
        for (int i = 0; i < PLAYERS; ++i)
        {
            auto &v = trial.voices[i];
            v.playing = true; v.cost = rng() % 300;
            v.powered = rng() % 2; v.protection = rng() % 2;
            v.instrument = rng() % 3; v.patch = rng() % 2;
            v.timestamp = rng(); trial.Player_booked[i] = rng() % 5 == 0;
        }
        const float incoming = rng() % 2000;
        const bool accepted = trial.Admit_read_budget(0, 0, incoming);
        if (accepted)
        {
            float total = fmaxf(trial.voices[0].Reserved_read_us(), incoming);
            for (int i = 1; i < PLAYERS; ++i) { total += trial.voices[i].Reserved_read_us(); }
            assert(total <= AUDIO_READ_BUDGET_US);
        }
        else
        {
            for (const auto &v : trial.voices) { assert(v.playing && v.retired == 0); }
        }
    }
    std::cout << "PASS: read forecasts, retirement, atomic admission, protection, runtime growth and shared crossfade budget (10000 randomized admissions)\n";
}
'''

compiler = shutil.which('g++') or r'C:\msys64\ucrt64\bin\g++.exe'
with tempfile.TemporaryDirectory(prefix='lilla-read-budget-') as directory:
    cpp = Path(directory) / 'budget.cpp'
    exe = Path(directory) / ('budget.exe' if os.name == 'nt' else 'budget')
    cpp.write_text(with_player_state(prefix + production + method(main, 'void Calc_pitch_from_note') + tests, "Playing"), encoding='utf-8', newline='\r\n')
    subprocess.run([compiler, AUDIO_BLOCK_FLAG, '-include', str(Path(__file__).resolve().parent / 'sd_sound_source_stub.h'), '-std=c++20', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'lib/AudioPlayer'), '-I' + str(ROOT / 'lib/config'), str(cpp), str(ROOT / 'lib/AudioPlayer/PlayerReadBudget.cpp'), str(ROOT / 'lib/config/PlaybackProfile.cpp'), str(ROOT / 'lib/AudioPlayer/PlayerAntialias.cpp'), str(Path(__file__).with_name('sd_sound_source_stub.cpp').resolve()), '-o', str(exe)], check=True)
    environment = os.environ.copy()
    environment['PATH'] = str(Path(compiler).parent) + os.pathsep + environment.get('PATH', '')
    subprocess.run([str(exe)], check=True, env=environment)
