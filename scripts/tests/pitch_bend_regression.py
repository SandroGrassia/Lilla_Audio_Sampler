"""Exercise the production MIDI bend handler over every wheel value and MIDI channel."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
reader = (ROOT / 'lib/MidiReader/MidiReader.cpp').read_text(encoding='utf-8')
start = reader.index('    case midi::PitchBend:')
end = reader.index('    case midi::AfterTouchChannel:', start)
prefix = r'''
#include <cassert>
#include <cmath>
#include <iostream>
#include "PlaybackProfile.h"
namespace midi { constexpr int PitchBend = 0xe0; }
struct Message { int type, channel, data1, data2; };
struct Manager
{
    int channel = -1, calls = 0;
    float ratio = 0;
    void Broadcast_pitch_bend(int ch, float value) { channel = ch; ratio = value; ++calls; }
} manager;
Manager *Players_Manager = &manager;
float pitch_bend_value[16] = {};
int midi_channel = 0, Lilla_state = 0;
constexpr int MIDI_MONITOR = 1;
bool display_wait = false;
int midi_message_received = 0, MM_midi_channel = -1, MM_pitch_bend_least = -1, MM_pitch_bend_most = -1;
void Handle_message(const Message &message)
{
    switch (message.type)
    {
'''
checks = r'''
    }
}
int main()
{
    assert(Midi_pitch_bend_ratio(8192) == 1.0f);
    assert(Midi_pitch_bend_ratio(16383) == MAX_PITCH_BEND);
    for (int channel = 1; channel <= 16; ++channel)
    {
        for (auto &value : pitch_bend_value) { value = 0; }
        float previous = 0;
        for (int wheel = 0; wheel < 16384; ++wheel)
        {
            Handle_message({midi::PitchBend, channel, wheel & 127, wheel >> 7});
            const double semitones = 4.0 * (wheel - 8192) / (wheel < 8192 ? 8192.0 : 8191.0);
            const double actual = 12.0 * std::log2(manager.ratio);
            assert(std::abs(actual - semitones) < 0.00001);
            assert(manager.ratio > previous);
            assert(manager.channel == channel - 1);
            assert(pitch_bend_value[channel - 1] == manager.ratio);
            for (int other = 0; other < 16; ++other)
            {
                if (other != channel - 1)
                {
                    assert(pitch_bend_value[other] == 0);
                }
            }
            previous = manager.ratio;
        }
    }
    assert(manager.calls == 16 * 16384);
    assert(!display_wait);
    Lilla_state = MIDI_MONITOR;
    Handle_message({midi::PitchBend, 16, 127, 127});
    assert(display_wait && midi_message_received == 3 && MM_midi_channel == 15);
    assert(MM_pitch_bend_least == 127 && MM_pitch_bend_most == 127);
    assert(std::abs(12.0 * std::log2(MAX_PITCH_PSRAM) - 41.0) < 0.00001);
    std::cout << "PASS: all 16384 bend values on all 16 channels, exact center, +/-4 semitones, monotonic curve and MIDI monitor\n";
}
'''
compiler = shutil.which('g++') or 'C:/msys64/ucrt64/bin/g++.exe'
environment = os.environ.copy()
environment['PATH'] = str(Path(compiler).parent) + os.pathsep + environment.get('PATH', '')
with tempfile.TemporaryDirectory(prefix='lilla-pitch-bend-') as folder:
    cpp = Path(folder) / 'test.cpp'
    exe = Path(folder) / ('test.exe' if os.name == 'nt' else 'test')
    cpp.write_text(prefix + reader[start:end] + checks, encoding='utf-8')
    subprocess.run([compiler, '-std=c++20', '-O2', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'lib/config'), str(cpp), str(ROOT / 'lib/config/PlaybackProfile.cpp'), '-o', str(exe)], check=True, env=environment)
    subprocess.run([str(exe)], check=True, env=environment)
