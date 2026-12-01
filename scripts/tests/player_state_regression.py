"""Verify named voice states, final-block cleanup and queued NoteOff transitions."""
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile
from player_state_fixture import with_player_state

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / "lib/AudioPlayer/AudioPlayer.cpp").read_text(encoding="utf-8")


def method(name):
    return re.search(r"^void AudioPlayer::" + name + r"\([^\n]*\n\{.*?^\}", source, re.M | re.S).group(0)


code = r"""
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
uint32_t millis() { return 123; }
struct Envelope
{
    int releases = 0, stops = 0;
    void Release_note() { ++releases; }
    void Fast_stop() { ++stops; }
};
struct AudioPlayer
{
    PLAYER_STATE_MEMBERS
    Envelope envelope;
    Envelope *ADSR = &envelope;
    bool warmup_for_play_again_flag = false, restart_flag = false, pending_note_released = false;
    bool main_settings_editing_flag = false;
    int local_patch = 3, instrument_id = 1, patch_id_wait = 3, instrument_id_wait = 2;
    uint32_t time_stamp = 0;
    int led_off = 0;
    void My_LED(bool on) { led_off += !on; }
    bool Has_pending_note() const { return state != PlayerState::Idle && (warmup_for_play_again_flag || restart_flag); }
    void Release_note();
    void Fast_stop();
    int track = -1, track_wait = -1;
    void Stop_loop_track(int deleted_track);
    void Panic_stop();
    void Stop_instrument(int patch_id, int instrument);
};
"""
code += "\n".join(method(name) for name in ("Release_note", "Fast_stop", "Panic_stop", "Stop_loop_track", "Stop_instrument"))
code += r"""
int main()
{
    using State = AudioPlayer::PlayerState;
    struct Expected
    {
        State state;
        bool playing, powered, finishing;
    };
    const Expected cases[] = {
        {State::Idle, false, false, false},
        {State::Playing, true, true, false},
        {State::Released, true, false, false},
        {State::Finishing, true, true, true},
        {State::FinishingReleased, true, false, true},
        {State::Finished, false, false, true},
        {State::FinishedWithPendingNote, false, true, true}
    };
    for (const auto &expected : cases)
    {
        AudioPlayer player;
        player.state = expected.state;
        assert(player.State() == expected.state);
        assert(player.isPlaying() == expected.playing);
        assert(player.isPoweredOn() == expected.powered);
        assert(player.Is_finishing() == expected.finishing);
        player.Finish_block();
        assert(player.isPlaying() == expected.playing && player.isPoweredOn() == expected.powered);
        assert(player.Is_finishing() == (expected.state != State::Idle));
        const auto completed = player.State();
        player.Finish_block();
        assert(player.State() == completed);
    }

    AudioPlayer voice;
    voice.Release_note();
    assert(voice.State() == State::Idle && voice.envelope.releases == 0);
    voice.Set_note_on(true);
    assert(voice.State() == State::Playing);
    voice.Release_note();
    assert(voice.State() == State::Released && voice.isPlaying() && voice.envelope.releases == 1);

    voice.Set_note_on(true);
    voice.warmup_for_play_again_flag = true;
    voice.Release_note();
    assert(voice.pending_note_released && !voice.isPoweredOn() && voice.isPlaying());
    assert(voice.envelope.releases == 1); // A queued NoteOff must not release the outgoing envelope.
    voice.Fast_stop();
    assert(voice.State() == State::FinishingReleased && voice.envelope.stops == 1);
    voice.Set_note_on(true);
    assert(voice.State() == State::Finishing); // A new gate must retain final-block cleanup.
    voice.Panic_stop();
    assert(!voice.Has_pending_note() && !voice.pending_note_released && voice.Is_finishing());

    voice.state = State::Finished;
    voice.Set_note_on(true);
    assert(voice.State() == State::FinishedWithPendingNote && !voice.isPlaying());
    voice.warmup_for_play_again_flag = true;
    voice.Release_note();
    assert(voice.State() == State::Finished && voice.pending_note_released);
    voice.Finish_block();
    assert(voice.State() == State::Finished); // Never make an already completed source busy again.
    voice.state = State::Idle; // Same final cleanup performed by update().
    assert(!voice.isPlaying() && !voice.isPoweredOn());
    // Deletion must cancel both pending states, including a queued released note.
    for (bool warmup : {false, true})
    {
        AudioPlayer queued;
        queued.state = State::Playing;
        queued.track = 2;
        queued.track_wait = 1;
        queued.warmup_for_play_again_flag = warmup;
        queued.restart_flag = !warmup;
        queued.pending_note_released = true;
        queued.Stop_loop_track(1);
        assert(!queued.Has_pending_note() && !queued.pending_note_released);
        assert(queued.envelope.stops == 0 && queued.led_off == 0);
        queued.warmup_for_play_again_flag = true;
        queued.track_wait = 3;
        queued.Stop_loop_track(2);
        assert(queued.Has_pending_note() && queued.envelope.stops == 1 && queued.led_off == 1);
        queued.Stop_loop_track(3);
        assert(!queued.Has_pending_note());
    }
    AudioPlayer same;
    same.state = State::Playing;
    same.track = same.track_wait = 1;
    same.restart_flag = true;
    same.Stop_loop_track(1);
    assert(!same.Has_pending_note() && same.envelope.stops == 1 && same.led_off == 1);
    // Muting an active voice must retain a replacement owned by another instrument.
    for (const auto &expected : cases)
    {
        for (int pending = 0; pending < 3; ++pending)
        {
            AudioPlayer current;
            current.state = expected.state;
            current.warmup_for_play_again_flag = pending == 1;
            current.restart_flag = pending == 2;
            const bool has_pending = current.Has_pending_note();
            current.Stop_instrument(3, 1);
            assert(current.Has_pending_note() == has_pending);
            if (has_pending)
            {
                assert(current.restart_flag && !current.warmup_for_play_again_flag);
                assert(current.envelope.stops == 0);
            }
            else
            {
                assert(current.envelope.stops == (expected.state != State::Idle));
            }

            // Cancelling a queued replacement must prevent both warmup and restart paths.
            AudioPlayer queued;
            queued.state = expected.state;
            queued.warmup_for_play_again_flag = pending == 1;
            queued.restart_flag = pending == 2;
            queued.Stop_instrument(3, 2);
            assert(!queued.Has_pending_note());
            assert(queued.envelope.stops == has_pending);

            // Instrument numbers belonging to a different patch must remain untouched.
            AudioPlayer other;
            other.state = expected.state;
            other.warmup_for_play_again_flag = pending == 1;
            other.restart_flag = pending == 2;
            other.Stop_instrument(4, 1);
            other.Stop_instrument(4, 2);
            assert(other.state == expected.state && other.envelope.stops == 0);
            assert(other.warmup_for_play_again_flag == (pending == 1));
            assert(other.restart_flag == (pending == 2));
        }
    }

    std::puts("PASS: all seven state contracts, final-block idempotence, gate changes, queued NoteOff and Panic");
}
"""
compiler = shutil.which("g++") or "C:/msys64/ucrt64/bin/g++.exe"
env = os.environ.copy()
env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
with tempfile.TemporaryDirectory(prefix="lilla-player-state-") as directory:
    cpp = Path(directory) / "state.cpp"
    exe = Path(directory) / "state.exe"
    cpp.write_text(with_player_state(code, "Idle"), encoding="utf-8", newline="\r\n")
    subprocess.run([compiler, "-std=c++20", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(exe)], check=True, env=env)
    subprocess.run([str(exe)], check=True, env=env)
