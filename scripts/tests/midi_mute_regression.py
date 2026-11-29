"""Verify production MIDI dispatch for muted, zero-gain and enabled instruments."""
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
reader = (root / 'lib/MidiReader/MidiReader.cpp').read_text(encoding='utf-8')
loops = re.findall(r'for \(auto instrument_id = 0; instrument_id < INSTRUMENTS; \+\+instrument_id\)\s*\{\s*if \([^\n]*\)\s*\{\s*Players_Manager->Play_note\([^;]+;\s*\}\s*\}', reader)
assert len(loops) == 2
code = r'''
#include <cassert>
#include <cstdio>
constexpr int INSTRUMENTS = 8, NO_TRACK = -1;
int Patch_id = 0, midi_channel = 0, note_number = 60, track = 2, layer = 1;
float velocity_float = 1;
struct InstrumentData { bool used = true; int sound_id = 0; };
struct PatchData { InstrumentData Instrument[INSTRUMENTS]; } Patch[1];
struct SoundData { int gain = 20; } Sound[INSTRUMENTS];
bool MX_mute[INSTRUMENTS] = {};
unsigned map_instrument_for_note[16][128] = {};
int Get_sound_id(int patch, int instrument) { return Patch[patch].Instrument[instrument].sound_id; }
bool bitRead(unsigned value, int bit) { return (value >> bit) & 1u; }
struct Manager {
    unsigned played = 0;
    void Play_note(int instrument, int, float, int, int = -1) { played |= 1u << instrument; }
} manager;
Manager *Players_Manager = &manager;
'''
code += '\nvoid live() {\n' + loops[0] + '\n}\nvoid loop() {\n' + loops[1] + '\n}\n'
code += r'''
int main()
{
    for (int i = 0; i < INSTRUMENTS; ++i)
    {
        Patch[0].Instrument[i].sound_id = INSTRUMENTS - 1 - i;
    }
    for (int muted = 0; muted < 256; ++muted)
    {
        for (int zero = 0; zero < 256; ++zero)
        {
            for (int i = 0; i < INSTRUMENTS; ++i)
            {
                MX_mute[i] = bitRead(muted, i);
                Sound[Get_sound_id(0, i)].gain = bitRead(zero, i) ? 0 : 20;
                Patch[0].Instrument[i].used = i != 6;
            }
            map_instrument_for_note[0][60] = 0xBF;
            const unsigned expected = 0xBF & ~muted & ~zero;
            manager.played = 0;
            live();
            assert(manager.played == expected);
            manager.played = 0;
            loop();
            assert(manager.played == expected);
        }
    }
    std::puts("PASS: live and loop NoteOn filtering for every mute/zero-gain combination");
}
'''
compiler = shutil.which('g++') or 'C:/msys64/ucrt64/bin/g++.exe'
env = os.environ.copy()
env['PATH'] = str(Path(compiler).parent) + os.pathsep + env.get('PATH', '')
with tempfile.TemporaryDirectory(prefix='midi-mute-') as folder:
    cpp = Path(folder) / 'test.cpp'
    exe = Path(folder) / 'test.exe'
    cpp.write_text(code, encoding='utf-8')
    subprocess.run([compiler, '-std=c++20', '-Wall', '-Wextra', '-Werror', str(cpp), '-o', str(exe)], check=True, env=env)
    subprocess.run([str(exe)], check=True, env=env)
