"""Exercise rapid mute and tuning-tone retrigger commands through the production audio callbacks."""
from audio_block_fixture import AUDIO_BLOCK_FLAG
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def source(name):
    return re.sub(r'^#(?:include|pragma).*$', '', (ROOT / name).read_text(encoding='utf-8'), flags=re.M)


prefix = r'''
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iterator>

using std::abs;
using std::floor;
#define constrain(x, low, high) std::clamp(x, low, high)
constexpr int AUDIO_SAMPLE_RATE = 44100;
int32_t multiply_32x32_rshift32(int32_t a, int32_t b) { return (int64_t(a) * b) >> 32; }
constexpr float AUDIO_SAMPLE_RATE_EXACT = 44100.0f;
struct audio_block_t { alignas(4) int16_t data[AUDIO_BLOCK_SAMPLES] = {}; };
struct AudioStream
{
    AudioStream(int, audio_block_t **) {}
    audio_block_t inputs[4], output;
    unsigned mask = 0;
    audio_block_t *receiveWritable(int channel) { return mask & (1u << channel) ? &inputs[channel] : nullptr; }
    audio_block_t *receiveReadOnly(int channel) { return receiveWritable(channel); }
    audio_block_t *allocate() { return &inputs[0]; }
    void transmit(audio_block_t *block) { output = *block; }
    void release(audio_block_t *) {}
};

int signed_multiply_32x16b(int m, uint32_t v) { return (int64_t(m) * int16_t(v)) >> 16; }
int signed_multiply_32x16t(int m, uint32_t v) { return (int64_t(m) * int16_t(v >> 16)) >> 16; }
int signed_saturate_rshift(int v, int, int) { return std::clamp(v, -32768, 32767); }
uint32_t pack_16b_16b(int high, int low) { return (uint32_t(high) << 16) | uint16_t(low); }
uint32_t signed_add_16_and_16(uint32_t a, uint32_t b)
{
    return pack_16b_16b(std::clamp(int16_t(a >> 16) + int16_t(b >> 16), -32768, 32767), std::clamp(int16_t(a) + int16_t(b), -32768, 32767));
}
'''

checks = r'''
void feed(AmpliOutMuteIn &mixer)
{
    for (auto &input : mixer.inputs)
    {
        std::fill_n(input.data, AUDIO_BLOCK_SAMPLES, 0);
    }
    std::fill_n(mixer.inputs[1].data, AUDIO_BLOCK_SAMPLES, 30000);
    mixer.update();
}

void expect_level(const AmpliOutMuteIn &mixer, int expected)
{
    for (int value : mixer.output.data)
    {
        assert(value == expected);
    }
}

void check_mixer(unsigned mask)
{
    AmpliOutMuteIn mixer;
    mixer.mask = mask;
    mixer.gain(1, 1.0f);
    mixer.gain(1, 0.0f);
    feed(mixer);
    expect_level(mixer, 0);

    mixer.gain(1, 1.0f);
    feed(mixer);
    const int partial = mixer.output.data[AUDIO_BLOCK_SAMPLES - 1];
    assert(partial > 0 && partial < 30000);
    mixer.Mute(1);
    feed(mixer);
    assert(mixer.output.data[0] > 0 && mixer.output.data[0] < partial);
    feed(mixer);
    assert(mixer.output.data[AUDIO_BLOCK_SAMPLES - 1] == 0);
    mixer.unmute(1);
    for (int i = 0; i < 20; ++i) { feed(mixer); }
    expect_level(mixer, 30000);

    mixer.gain(0.0f);
    mixer.gain(1.0f);
    feed(mixer);
    expect_level(mixer, 30000);
    mixer.gain(0.0f);
    for (int i = 0; i < 20; ++i) { feed(mixer); }
    expect_level(mixer, 0);
    mixer.gain(0.001f);
    feed(mixer);
    for (int i = 1; i < AUDIO_BLOCK_SAMPLES; ++i) { assert(mixer.output.data[i] == 29); }
    mixer.gain(0.0f);
    feed(mixer);
    for (int i = 1; i < AUDIO_BLOCK_SAMPLES; ++i) { assert(mixer.output.data[i] == 0); }
}

void check_tone()
{
    WaveSine tone;
    tone.Amplitude(1);
    tone.Frequency(440);
    tone.Start();
    for (int i = 0; i < 32; ++i) { tone.update(); }
    tone.Stop();
    tone.update();
    tone.Frequency(660);
    tone.Start();
    for (int i = 0; i < 40; ++i) { tone.update(); }
    assert(tone.playing);

    int crossings = 0;
    int previous = tone.output.data[AUDIO_BLOCK_SAMPLES - 1];
    for (int i = 0; i < 64; ++i)
    {
        tone.update();
        for (int sample : tone.output.data)
        {
            crossings += previous <= 0 && sample > 0;
            previous = sample;
        }
    }
    assert(std::abs(crossings - 660.0 * 64 * AUDIO_BLOCK_SAMPLES / AUDIO_SAMPLE_RATE_EXACT) <= 1);
    tone.Start();
    tone.update();
    tone.Stop();
    for (int i = 0; i < 32; ++i) { tone.update(); }
    assert(!tone.playing);
    assert(tone.output.data[AUDIO_BLOCK_SAMPLES - 1] == 0);
}

int main()
{
    check_mixer(2);
    check_mixer(3);
    check_tone();

    // Decreasing phase offsets must match an oscillator set directly to the target.
    WaveLFO left, reference;
    left.Set_amplitude(1000);
    reference.Set_amplitude(1000);
    left.Set_frequency(3);
    reference.Set_frequency(3);
    left.Set_phase(270);
    left.Update();
    reference.Update();
    left.Set_phase(90);
    reference.Set_phase(90);
    left.Update();
    reference.Update();
    assert(std::equal(std::begin(left.block), std::end(left.block), reference.block));

    // The mono feedback ramp must decrease in sample order and hold zero within the last block.
    AudioGain feedback;
    feedback.mask = 1;
    feedback.Set_gain(0.0f);
    int previous = 15000;
    for (int i = 0; i < 512 / AUDIO_BLOCK_SAMPLES; ++i)
    {
        std::fill_n(feedback.inputs[0].data, AUDIO_BLOCK_SAMPLES, 30000);
        feedback.update();
        for (int value : feedback.output.data)
        {
            assert(value >= 0 && value <= previous);
            previous = value;
        }
    }
    assert(previous == 0);
}
'''

table_source = source('lib/SharedElements/SharedElements.h')
attack = re.search(r'static constexpr float waveform_attack\[11\].*?};', table_source, re.S).group()
table = re.search(r'static constexpr int16_t Sine_wave\[257\].*?};', table_source, re.S).group()
production = '\n'.join(source(f'lib/{name}/{name}.{ext}') for name in ('AmpliOutMuteIn', 'AudioGain', 'WaveLFO', 'WaveSine') for ext in ('h', 'cpp'))
compiler = shutil.which('g++') or r'C:\msys64\ucrt64\bin\g++.exe'
environment = os.environ.copy()
environment['PATH'] = str(Path(compiler).parent) + os.pathsep + environment.get('PATH', '')
with tempfile.TemporaryDirectory(prefix='lilla-audio-retrigger-') as directory:
    cpp = Path(directory) / 'test.cpp'
    exe = Path(directory) / 'test.exe'
    cpp.write_text(prefix + attack + table + '\n' + production + checks, encoding='utf-8')
    subprocess.run([compiler, AUDIO_BLOCK_FLAG, '-std=c++20', '-Wall', '-Wextra', '-Werror', str(cpp), '-o', str(exe)], check=True, env=environment)
    subprocess.run([str(exe)], check=True, env=environment)
