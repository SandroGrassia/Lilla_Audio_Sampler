"""Check production vibrato tables and per-voice depth against the one-semitone limits."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
header = (ROOT / 'lib/WaveVibrato/WaveVibrato.h').read_text(encoding='utf-8')
source = (ROOT / 'lib/WaveVibrato/WaveVibrato.cpp').read_text(encoding='utf-8')
player = (ROOT / 'lib/AudioPlayer/AudioPlayer.cpp').read_text(encoding='utf-8')
modulation = next(line for line in player.splitlines() if 'pitch_vibrato = 1.0f +' in line)
prefix = '#include <cassert>\n#include <cmath>\n#include <iostream>\n#include "PlaybackProfile.h"\n#ifndef M_PI\n#define M_PI 3.14159265358979323846\n#endif\n'
production = header[header.index('class WaveVibrato'):]
production += source[source.index('void WaveVibrato::Make_vibrato_table'):]
production += 'float Apply_vibrato(float *vibrato_array_ptr, uint8_t vibrato_array_element, float modulation_depth)\n{\nfloat pitch_vibrato;\n' + modulation + '\nreturn pitch_vibrato;\n}\n'
checks = r'''
int main()
{
    WaveVibrato full, scaled;
    full.Make_vibrato_table();
    scaled.Make_vibrato_table();
    full.Update_vibrato_array(127);
    float *wave = full.Get_vibrato_array_pointer();
    assert(wave[0] == 1 && wave[16] == 1);
    assert(std::abs(12.0 * std::log2(wave[8]) - 1.0) < 0.000002);
    assert(std::abs(12.0 * std::log2(wave[24]) + 1.0) < 0.000002);
    float previous_upper = 1, previous_lower = 1;
    for (int value = 0; value <= 127; ++value)
    {
        scaled.Update_vibrato_array(value);
        float *table = scaled.Get_vibrato_array_pointer();
        for (int phase = 0; phase < 32; ++phase)
        {
            const float ratio = Apply_vibrato(wave, phase, value / 127.0f);
            assert(std::abs(ratio - table[phase]) < 0.000001f);
            assert(ratio <= MAX_PITCH_VIBRATO && ratio >= 1.0f / MAX_PITCH_VIBRATO);
            if (value == 0)
            {
                assert(ratio == 1);
            }
            if (phase < 16)
            {
                assert(ratio >= 1);
            }
            else
            {
                assert(ratio <= 1);
            }
        }
        assert(table[8] >= previous_upper && table[24] <= previous_lower);
        previous_upper = table[8];
        previous_lower = table[24];
    }
    assert(std::abs(12.0 * std::log2(MAX_PITCH_BASE * MAX_PITCH_BEND * wave[8]) - 41.0) < 0.00001);
    assert(MAX_PITCH_PSRAM >= MAX_PITCH_BASE * MAX_PITCH_BEND * wave[8]);
    std::cout << "PASS: +/-1 semitone peaks, all 128 depths and 32 phases, zero-depth neutrality and +41-semitone combined maximum\n";
}
'''
compiler = shutil.which('g++') or 'C:/msys64/ucrt64/bin/g++.exe'
environment = os.environ.copy()
environment['PATH'] = str(Path(compiler).parent) + os.pathsep + environment.get('PATH', '')
with tempfile.TemporaryDirectory(prefix='lilla-vibrato-') as folder:
    cpp = Path(folder) / 'test.cpp'
    exe = Path(folder) / ('test.exe' if os.name == 'nt' else 'test')
    cpp.write_text(prefix + production + checks, encoding='utf-8')
    subprocess.run([compiler, '-std=c++20', '-O2', '-Wall', '-Wextra', '-Werror', '-I' + str(ROOT / 'lib/config'), str(cpp), '-o', str(exe)], check=True, env=environment)
    subprocess.run([str(exe)], check=True, env=environment)
