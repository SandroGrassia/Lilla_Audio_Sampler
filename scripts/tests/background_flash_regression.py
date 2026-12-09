"""Check bounded background reads, IRQ restoration and SPI ownership across MIDI activity."""
from audio_block_fixture import AUDIO_BLOCK_FLAG
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / 'lib/LillaSerialFlash/LillaSerialFlash.cpp').read_text(encoding='utf-8')
method = re.search(r'^bool LillaSerialFlashFile::Read_audio_samples_background\(.*?^}', source, re.M | re.S).group(0)
wave_source = (ROOT / 'lib/InfoMaster/InfoMaster.cpp').read_text(encoding='utf-8')
wave_method = re.search(r'^void InfoMaster::Read_samples\(.*?^}', wave_source, re.M | re.S).group(0)
prefix = r'''
#include <cassert>
#include <cstdint>
#include <algorithm>
#include <cstring>
bool enabled = true;
int owners = 0, calls = 0, fail_at = -1, serviced = 0, reservations = 0;
constexpr int IRQ_SOFTWARE = 0;
bool NVIC_IS_ENABLED(int) { return enabled; }
void NVIC_DISABLE_IRQ(int) { enabled = false; }
void NVIC_ENABLE_IRQ(int) { enabled = true; }
void AudioStartUsingSPI() { assert(!enabled); ++owners; ++reservations; }
void AudioStopUsingSPI() { assert(!enabled && owners > 0); --owners; }
struct LillaSerialFlashFile
{
    static bool Read_audio_samples_background(int, int16_t *, int, int);
    static bool Read_audio_samples(int, int16_t *out, int first, int count)
    {
        assert(owners > 0 && count > 0 && count <= AUDIO_BLOCK_SAMPLES);
        if (enabled)
        {
            // A pending audio callback can run between transfers, start a Flash voice and stop it again.
            enabled = false;
            AudioStartUsingSPI();
            AudioStopUsingSPI();
            enabled = true;
            ++serviced;
        }
        assert(owners > 0);
        if (calls++ == fail_at)
        {
            return false;
        }
        for (int i = 0; i < count; ++i)
        {
            out[i] = first + i;
        }
        return true;
    }
};
constexpr int FIRST_LIVE_SAMPLING_FILE = 320;
struct SdSoundSource
{
    static bool Is_sd(int id) { return id == 400; }
    static bool Read(int, int16_t *out, int, int) { out[0] = 123; return false; }
};
int16_t ring[] = {5, 6, 7, 8};
const int16_t *Capture_find(int id) { return id == 2 ? ring : nullptr; }
bool Capture_read(int, int16_t *, int, int) { return false; }
struct InfoMaster
{
    const int16_t *FIFO = ring;
    int FIFO_dim = 4;
    void Read_samples(int, int16_t *, int, int);
};
'''
tests = r'''
int main()
{
    for (bool initial_irq : {false, true})
    {
        for (int initial_owners : {0, 2})
        {
            for (int failure : {-1, 0, 2})
            {
                enabled = initial_irq;
                owners = initial_owners;
                calls = serviced = 0;
                fail_at = failure;
                int16_t samples[502];
                std::fill_n(samples, 502, -1);
                reservations = 0;
                assert(!LillaSerialFlashFile::Read_audio_samples_background(1, nullptr, 37, -1));
                assert(LillaSerialFlashFile::Read_audio_samples_background(1, nullptr, 37, 0));
                assert(reservations == 0 && calls == 0 && enabled == initial_irq && owners == initial_owners);
                const bool success = LillaSerialFlashFile::Read_audio_samples_background(1, samples + 1, 37, 500);
                assert(success == (failure < 0));
                assert(enabled == initial_irq && owners == initial_owners);
                assert(calls == (failure < 0 ? (500 + AUDIO_BLOCK_SAMPLES - 1) / AUDIO_BLOCK_SAMPLES : failure + 1));
                assert(serviced == (initial_irq ? calls : 0));
                assert(samples[0] == -1 && samples[501] == -1);
                const int copied = failure < 0 ? 500 : failure * AUDIO_BLOCK_SAMPLES;
                for (int i = 0; i < copied; ++i)
                {
                    assert(samples[i + 1] == 37 + i);
                }
            }
        }
    }
    InfoMaster info;
    constexpr int count = AUDIO_BLOCK_SAMPLES + 1;
    int16_t wave[count + 2];
    for (int id : {1, 2, 400})
    {
        std::fill_n(wave, count + 2, -1);
        calls = 0;
        fail_at = 1;
        info.Read_samples(id, wave + 1, 10, count);
        assert(std::all_of(wave + 1, wave + count + 1, [](int16_t sample) { return sample == 0; }));
        assert(wave[0] == -1 && wave[count + 1] == -1);
        assert(calls == (id == 1 ? 2 : 0));
    }
    fail_at = -1;
    info.Read_samples(1, wave, 10, count);
    assert(wave[0] == 10 && wave[count - 1] == 10 + count - 1);
    info.Read_samples(FIRST_LIVE_SAMPLING_FILE, wave, 3, 3);
    assert(wave[0] == 8 && wave[1] == 5 && wave[2] == 6);
}
'''
compiler = shutil.which('g++') or r'C:\msys64\ucrt64\bin\g++.exe'
with tempfile.TemporaryDirectory(prefix='lilla-background-flash-') as directory:
    cpp = Path(directory) / 'test.cpp'
    exe = Path(directory) / 'test.exe'
    cpp.write_text(prefix + method + '\n' + wave_method + tests, encoding='utf-8', newline='\r\n')
    subprocess.run([compiler, AUDIO_BLOCK_FLAG, '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', str(cpp), '-o', str(exe)], check=True)
    environment = os.environ.copy()
    environment['PATH'] = str(Path(compiler).parent) + os.pathsep + environment.get('PATH', '')
    subprocess.run([str(exe)], check=True, env=environment)
print('PASS: bounded reads, audio service between chunks, IRQ/SPI restoration and read failures')
