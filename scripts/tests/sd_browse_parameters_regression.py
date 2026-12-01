"""Exercise the production SD selection handler with retained settings and load failures."""
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / "src/main.cpp").read_text(encoding="utf-8")
trim = re.search(r"        auto preserve_trim = .*?^        };", source, re.M | re.S).group(0)
browse = re.search(r"        auto browse_sd = .*?^        };", source, re.M | re.S).group(0)
program = r"""
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
using std::min;
#define FLASHMEM
constexpr int SOUNDS_MAX = 1, BLOCK_MIN = 128;
constexpr uint32_t PATCH_CACHE_ARRAY_SAMPLES = 1000;
constexpr int ILI9341_WHITE = 1, ILI9341_RED = 2, WAVE_POPUP_Y_OFFSET = 3;
struct Sound_struct
{
    uint32_t A = 200, B = 599;
    int file = 7, pitch = 3, pan = -12, data = 6, attack = 9, decay = 13, sustain = 17, release = 19, mode = 0, Noclick = 4, slide = 11, gain = 8;
    bool used = true;
    bool operator==(const Sound_struct &) const = default;
} Sound[1], S_Sound_cache_P[1];
struct { bool active = true; } Preset[1];
struct { bool present = true; bool mediaPresent() { return present; } } SD;
struct
{
    int notices = 0;
    void Show_read_sd_notice() { ++notices; }
    void Show_source_notice(int) { ++notices; }
} Display_Sound;
int Sound_id = 0, Instrument_id = 0, Noclick_max = 16, redraws = 0, popups = 0, fills = 0;
uint32_t S_sd_files = 10, S_sd_index = 2, source_samples = 900;
bool audio_enabled = true, fail_fill = false, inactive_fill = false;
struct SdSoundSource
{
    static constexpr int PREVIEW = 32767;
    static inline int selected = 1024;
    static int Select_source(uint32_t, uint32_t capacity, bool (*used)(int))
    {
        assert(capacity == PATCH_CACHE_ARRAY_SAMPLES && used(7) && !used(999));
        return selected;
    }
};
uint32_t Get_samples_in_raw_file(int) { return source_samples; }
int S_Calc_Noclick_max(bool wavetable) { return wavetable ? 0 : 16; }
void AudioNoInterrupts() { audio_enabled = false; }
void AudioInterrupts() { audio_enabled = true; }
bool S_Fill_tables(int)
{
    assert(!audio_enabled);
    ++fills;
    Preset[0].active = !inactive_fill;
    inactive_fill = false;
    const bool ready = !fail_fill;
    fail_fill = false;
    return ready;
}
template<class... T> void Show_popup_text(T...) { ++popups; }
int main()
{
    auto redraw_browser = [&]() { assert(audio_enabled); ++redraws; };
""" + trim + browse + r"""
    for (int mode = 0; mode < 6; ++mode)
    {
        Sound[0] = {};
        Sound[0].mode = mode;
        Sound_struct expected = Sound[0];
        expected.file = SdSoundSource::selected;
        browse_sd(4);
        assert(Sound[0] == expected && S_sd_index == 4 && audio_enabled);
    }
    source_samples = 100;
    Sound_struct expected = Sound[0];
    expected.A = 0;
    expected.B = 99;
    expected.Noclick = 0;
    browse_sd(5);
    assert(Sound[0] == expected && S_sd_index == 5);
    source_samples = 900;
    Sound[0] = {};
    const Sound_struct original = Sound[0];
    const int previous_fills = fills;
    SdSoundSource::selected = -1;
    browse_sd(6);
    assert(Sound[0] == original && S_sd_index == 5 && fills == previous_fills && popups == 1);
    SD.present = false;
    browse_sd(6);
    assert(Sound[0] == original && Display_Sound.notices == 1);
    SD.present = true;
    SdSoundSource::selected = 1025;
    fail_fill = true;
    browse_sd(6);
    assert(Sound[0] == original && S_sd_index == 5 && fills == previous_fills + 2 && audio_enabled);
    inactive_fill = true;
    browse_sd(6);
    assert(Sound[0] == original && S_sd_index == 5 && fills == previous_fills + 4 && audio_enabled);
    S_sd_files = 0;
    browse_sd(6);
    assert(Sound[0] == original && Display_Sound.notices == 2 && fills == previous_fills + 4);
    puts("PASS: six retained playback modes, Sound parameters, trim/NOCLK bounds, selection and cache failures");
}
"""
with tempfile.TemporaryDirectory(prefix="lilla-sd-browse-") as directory:
    cpp = Path(directory) / "browse.cpp"
    exe = Path(directory) / "browse.exe"
    cpp.write_text(program, encoding="utf-8")
    compiler = shutil.which("g++") or "C:/msys64/ucrt64/bin/g++.exe"
    subprocess.run([compiler, "-std=c++20", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(exe)], check=True)
    env = os.environ.copy()
    env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
    subprocess.run([str(exe)], check=True, env=env)
