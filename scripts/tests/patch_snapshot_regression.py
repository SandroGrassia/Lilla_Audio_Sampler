"""Exercise production sparse rollback, allocation failures and nested snapshots."""
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'src/main.cpp').read_text(encoding='utf-8')
snapshot = re.search(r'^struct PatchEditSnapshot\n\{.*?^\};', source, re.M | re.S).group(0)
snapshot += '\n' + '\n\n'.join(re.findall(r'^[^\n]*PatchEditSnapshot::[^\n]+\n\{.*?^\}', source, re.M | re.S))

def method(signature):
    return re.search(r'^(?:FLASHMEM )?' + re.escape(signature) + r'\n\{.*?^\}', source, re.M | re.S).group(0)

prefix = r'''
#include <cassert>
#define FLASHMEM
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <new>
#include <iostream>
constexpr int SOUNDS_MAX = 800, INSTRUMENTS = 8, IRQ_SOFTWARE = 0;
bool irq_enabled = true, audio_tables_error_pending = false;
int allocations_until_failure = -1, live_allocations = 0, map_updates = 0;
void *operator new[](std::size_t size, const std::nothrow_t &) noexcept
{
    if (allocations_until_failure == 0)
    {
        return nullptr;
    }
    if (allocations_until_failure > 0)
    {
        --allocations_until_failure;
    }
    void *memory = std::malloc(size);
    if (memory != nullptr)
    {
        ++live_allocations;
    }
    return memory;
}
void operator delete[](void *memory) noexcept
{
    if (memory != nullptr)
    {
        --live_allocations;
        std::free(memory);
    }
}
void operator delete[](void *memory, std::size_t) noexcept
{
    operator delete[](memory);
}
bool NVIC_IS_ENABLED(int) { return irq_enabled; }
void AudioNoInterrupts() { irq_enabled = false; }
void AudioInterrupts() { irq_enabled = true; }
void P_Update_all_maps_Instrument_for_notes() { ++map_updates; }
struct Sound_struct { int value = 0; bool used = false; int gain = 0; };
struct Instrument { bool used = false; int sound_id = 0; };
struct Patch_struct { ::Instrument Instrument[INSTRUMENTS]; int instruments = 0; bool used = false; };
Sound_struct Sound[SOUNDS_MAX + 2], S_Sound_cache_P[SOUNDS_MAX];
Patch_struct Patch[3];
int Patch_id = 0;
int Get_sound_id(int patch_id, int instrument_id) { return Patch[patch_id].Instrument[instrument_id].sound_id; }
int S_Get_sound_free()
{
    for (int id = 0; id < SOUNDS_MAX; ++id)
    {
        if (!Sound[id].used)
        {
            return id;
        }
    }
    return -1;
}
namespace LillaFRAM_2x512 { constexpr int ERROR_0 = 0; }
#define F(x) x
using byte = uint8_t;
struct { template<class T> void println(T) {} template<class T> void print(T) {} } Serial;
constexpr int ILI9341_WHITE = 1, ILI9341_RED = 2, PATCHES_MAX = 3, TRACKS = 4;
std::string notice;
bool D_save_error_pending = false;
void Show_popup_text(const char *text, int, int) { notice = text; }
void Show_popup_text(const char *first, const char *second, int, int) { notice = std::string(first) + " / " + second; }
int loop_stops = 0, page_entries = 0;
int LOOP_events[TRACKS] = {1, 0, 3, 0};
bool LOOP_track_run[TRACKS] = {}, LOOP_track_run_memo[TRACKS] = {};
void LOOP_stop_all_midi_tracks() { ++loop_stops; }

int Capture_new_patch = -1, Capture_target = -1, Capture_return_patch = 0, Capture_patch_delay = 0;
int patch_error = 0, delay_error = 0, sound_error_id = -1, patch_writes = 0, delay_writes = 0, sound_writes = 0;
bool sound_save_ok = true;
struct ArchiveStub
{
    int Read_Sound(int id) { Sound[id].value = -id - 1; return 0; }
    int Save_Patch(int)
    {
        ++patch_writes;
        if (!patch_error)
        {
            Capture_new_patch = -1;
        }
        return patch_error;
    }
    int Save_Delay(int, int) { ++delay_writes; return delay_error; }
    int Save_Sound(int id) { ++sound_writes; return id == sound_error_id ? 2 : 0; }
    void Copy_Patch_from_RAM_to_SD(int) {}
} Archive;
void Require_FRAM(int result) { assert(result == 0); }
using Delay_data_struct = int;
int Delay_data = 1;
Patch_struct Patch_cache_P;
bool tables_succeed = true;
int persisted_sounds = 0;
struct ManagerStub
{
    void Release_softly_all_players(int) {}
} Players_Manager;
struct StatisticsStub
{
    void Reset_total_Players_per_instrument() {}
} Players_statistics;
int S_Get_Patch_id_free() { return 1; }
bool S_Fill_all_tables() { return tables_succeed; }
bool capture_save_succeeds = true;
bool LS_Capture_materialize() { return capture_save_succeeds; }
void LS_Capture_finish_save() {}
bool S_Save_all_Sounds_changed() { ++persisted_sounds; return sound_save_ok; }
bool S_Verify_is_Sound_original(int id) { return Sound[id].value == S_Sound_cache_P[id].value; }
void P_Update_Patches_number() {}
void S_Copy_all_Sound_to_Sound_cache_P() { memcpy(S_Sound_cache_P, Sound, sizeof(S_Sound_cache_P)); }
void P_Update_line_of_all_instruments() {}
void Golive_with_PERFORMANCE(int) { ++page_entries; notice.clear(); }
void Print_Patch(int) {}
'''

production = '\n'.join([snapshot, method('bool S_Pull_all_Sound_from_Sound_cache_P(PatchEditSnapshot *snapshot)'), method('bool S_Clone_Instrument(const int instrument_id, int &new_instrument, PatchEditSnapshot &snapshot)'), method('bool P_Delete_saved_patch(int patch_id)'), method('void D_Save_current_delay(void)'), method('void D_Show_save_error(void)'), method('void Switch_from_MIDI_LOOP_to_PERFORMANCE(void)'), method('bool P_Save_current_patch(void)'), method('bool P_Save_current_patch_as_new(void)'), method('bool S_Save_all_Sounds_changed(void)').replace('S_Save_all_Sounds_changed(void)', 'Test_Save_all_Sounds_changed(void)', 1)])

checks = r'''
void reset()
{
    assert(live_allocations == 0);
    allocations_until_failure = -1;
    irq_enabled = true;
    audio_tables_error_pending = false;
    tables_succeed = true;
    capture_save_succeeds = true;
    Capture_new_patch = Capture_target = -1;
    notice.clear();
    D_save_error_pending = false;
    loop_stops = page_entries = 0;
    persisted_sounds = patch_writes = delay_writes = sound_writes = patch_error = delay_error = 0;
    sound_save_ok = true;
    sound_error_id = -1;
    Patch_id = 0;
    for (auto &patch : Patch)
    {
        patch = {};
    }
    for (int id = 0; id < SOUNDS_MAX + 2; ++id)
    {
        Sound[id] = {id + 10, false, 4};
        if (id < SOUNDS_MAX)
        {
            S_Sound_cache_P[id] = Sound[id];
        }
    }
    Sound[3].used = true;
    S_Sound_cache_P[3] = Sound[3];
    Patch[0].Instrument[0] = {true, 3};
    Patch[0].Instrument[1] = {true, 3};
    Patch[0].instruments = 2;
    Patch[0].used = true;
    Patch_cache_P = Patch[0];
}
int main()
{
    reset();
    {
        PatchEditSnapshot snapshot;
        assert(snapshot.valid && snapshot.count == 1 && snapshot.capacity == INSTRUMENTS);
        assert(irq_enabled);
        Sound[3].value = 900;
        assert(snapshot.Capture_sound(3));
        assert(snapshot.Find_sound(3)->value == 13);
        Sound[700].value = 777;
        assert(S_Pull_all_Sound_from_Sound_cache_P(&snapshot));
        assert(snapshot.count == 2);
        Sound[600].value = 888;
        Patch_id = 1;
        snapshot.Restore();
        assert(Patch_id == 0 && Sound[3].value == 13 && Sound[700].value == 777);
        assert(Sound[600].value == 888);
    }
    reset();
    {
        PatchEditSnapshot outer;
        Sound[3].value = 25;
        {
            PatchEditSnapshot inner;
            Sound[3].value = 26;
            inner.Restore();
            assert(Sound[3].value == 25);
        }
        outer.Restore();
        assert(Sound[3].value == 13);
    }
    reset();
    {
        PatchEditSnapshot snapshot;
        int instrument_id = -1;
        assert(S_Clone_Instrument(0, instrument_id, snapshot));
        const int new_sound = Patch[0].Instrument[instrument_id].sound_id;
        assert(new_sound == 0 && Sound[new_sound].used && Sound[new_sound].gain == Sound[Patch[Patch_id].Instrument[0].sound_id].gain);
        snapshot.Restore();
        assert(!Sound[0].used && Sound[0].value == 10 && Sound[0].gain == 4);
        assert(!Patch[0].Instrument[instrument_id].used && Patch[0].instruments == 2);
    }
    reset();
    {
        PatchEditSnapshot snapshot;
        assert(snapshot.Capture_sound(SOUNDS_MAX));
        assert(snapshot.Capture_sound(SOUNDS_MAX + 1));
        Sound[SOUNDS_MAX].value = 0;
        Sound[SOUNDS_MAX + 1].value = 0;
        snapshot.Restore();
        assert(Sound[SOUNDS_MAX].value == SOUNDS_MAX + 10);
        assert(Sound[SOUNDS_MAX + 1].value == SOUNDS_MAX + 11);
    }
    reset();
    {
        PatchEditSnapshot snapshot;
        for (int id = 0; id < SOUNDS_MAX; ++id)
        {
            assert(snapshot.Capture_sound(id));
            Sound[id].value = 0;
        }
        assert(snapshot.count == SOUNDS_MAX);
        snapshot.Restore();
        for (int id = 0; id < SOUNDS_MAX + 2; ++id)
        {
            assert(Sound[id].value == id + 10);
        }
    }
    reset();
    {
        irq_enabled = false;
        allocations_until_failure = 0;
        PatchEditSnapshot snapshot;
        assert(!snapshot.valid && audio_tables_error_pending && !irq_enabled);
        snapshot.Restore();
        assert(!irq_enabled && Sound[3].value == 13);
    }
    reset();
    {
        PatchEditSnapshot snapshot;
        allocations_until_failure = 0;
        int next_sound = 0;
        while (snapshot.count < snapshot.capacity)
        {
            assert(snapshot.Capture_sound(next_sound));
            Sound[next_sound++].value = 0;
        }
        while (snapshot.Find_sound(next_sound) != nullptr)
        {
            ++next_sound;
        }
        assert(!snapshot.Capture_sound(next_sound));
        assert(!snapshot.valid && audio_tables_error_pending && irq_enabled);
        snapshot.Restore();
        for (int id = 0; id < SOUNDS_MAX; ++id)
        {
            assert(Sound[id].value == id + 10);
        }
    }
    reset();
    {
        PatchEditSnapshot snapshot;
        for (int id = 0; id < 30; ++id)
        {
            Sound[id].value += 1000;
        }
        allocations_until_failure = 0;
        assert(!S_Pull_all_Sound_from_Sound_cache_P(&snapshot));
        snapshot.Restore();
        for (int id = 0; id < 30; ++id)
        {
            assert(Sound[id].value == id + 10 + (id == 3 ? 0 : 1000));
        }
    }
    reset();
    {
        Sound[3].value = 999;
        assert(P_Save_current_patch_as_new());
        assert(Patch_id == 1 && persisted_sounds == 1 && irq_enabled);
        assert(Sound[3].value == 13);
        const int first = Patch[1].Instrument[0].sound_id;
        const int second = Patch[1].Instrument[1].sound_id;
        assert(first != second && Sound[first].value == 999 && Sound[second].value == 999);
    }
    reset();
    {
        Sound[3].value = 999;
        Sound[700].value = 777;
        tables_succeed = false;
        assert(!P_Save_current_patch_as_new());
        assert(Patch_id == 0 && !Patch[1].used && persisted_sounds == 0 && irq_enabled);
        assert(Sound[3].value == 999 && Sound[700].value == 777);
        assert(!Sound[0].used && Sound[0].value == 10 && !Sound[1].used && Sound[1].value == 11);
    }
    reset();
    {
        for (int id = 0; id < INSTRUMENTS; ++id)
        {
            Patch[0].Instrument[id] = {true, id};
            Sound[id].used = true;
        }
        Patch[0].instruments = INSTRUMENTS;
        Patch_cache_P = Patch[0];
        S_Copy_all_Sound_to_Sound_cache_P();
        allocations_until_failure = 1;
        assert(!P_Save_current_patch_as_new());
        assert(Patch_id == 0 && !Patch[1].used && !Sound[INSTRUMENTS].used && persisted_sounds == 0);
    }
    reset();
    {
        Capture_new_patch = Capture_target = 0;
        capture_save_succeeds = false;
        const auto original = Patch[0];
        assert(!P_Save_current_patch_as_new());
        assert(Patch_id == 0 && persisted_sounds == 0 && !Patch[1].used && Capture_new_patch == 0);
        assert(memcmp(&original, &Patch[0], sizeof(original)) == 0);
        capture_save_succeeds = true;
        assert(P_Save_current_patch_as_new());
        assert(Patch_id == 1 && Capture_new_patch == -1 && Capture_target == 1);
    }
    reset();
    for (int failure = 0; failure < 3; ++failure)
    {
        reset();
        sound_save_ok = failure != 0;
        delay_error = failure == 1 ? 2 : 0;
        patch_error = failure == 2 ? 2 : 0;
        assert(!P_Save_current_patch_as_new());
        assert(Patch_id == 1 && Capture_new_patch == 1 && Capture_return_patch == 0);
        assert(!Patch_cache_P.used && Patch[0].used && Patch[1].used);
        assert(delay_writes == (failure == 0 ? 0 : 1));
        assert(patch_writes == (failure == 2 ? 1 : 0));
        sound_save_ok = true;
        delay_error = patch_error = 0;
        assert(P_Save_current_patch() && Patch_id == 1 && Capture_new_patch == -1);
    }
    for (bool usage_change : {false, true})
    {
        reset();
        Sound[3].used = !usage_change;
        Sound[3].value = 999;
        Sound[700].used = true;
        sound_error_id = 3;
        assert(!Test_Save_all_Sounds_changed() && sound_writes == 1);
        sound_error_id = -1;
        sound_writes = 0;
        assert(Test_Save_all_Sounds_changed() && sound_writes == 2);
    }
    reset();
    reset();
    Patch_id = 1;
    Patch[1].used = true;
    patch_error = 2;
    assert(!P_Delete_saved_patch(0));
    assert(Patch_id == 1 && Patch[1].used && Patch[0].used && Sound[3].used && persisted_sounds == 0);
    assert(notice == "PATCH DELETE FAILED");
    patch_error = 0;
    sound_save_ok = false;
    assert(!P_Delete_saved_patch(0));
    assert(Patch_id == 1 && Patch[1].used && !Patch[0].used && !Sound[3].used && persisted_sounds == 1);
    assert(notice == "PATCH DELETED / SOUND CLEANUP FAILED");
    reset();
    assert(P_Delete_saved_patch(0) && !Patch[0].used && !Sound[3].used && persisted_sounds == 1);
    reset();
    delay_error = 2;
    LOOP_track_run[0] = true;
    Switch_from_MIDI_LOOP_to_PERFORMANCE();
    assert(delay_writes == 1 && loop_stops == 1 && page_entries == 1 && !LOOP_track_run[0]);
    assert(D_save_error_pending && notice.empty());
    D_Show_save_error();
    assert(!D_save_error_pending && notice == "DELAY SAVE FAILED");
    notice = "UNCHANGED";
    D_Show_save_error();
    assert(notice == "UNCHANGED");
    delay_error = 0;
    Switch_from_MIDI_LOOP_to_PERFORMANCE();
    assert(delay_writes == 2 && loop_stops == 2 && page_entries == 2 && !LOOP_track_run[0]);
    assert(!D_save_error_pending && notice.empty());
    assert(LOOP_track_run_memo[0] && !LOOP_track_run_memo[1] && LOOP_track_run_memo[2]);
    reset();
    std::cout << "PASS: sparse rollback, clone, allocation failures, checked writes, unsaved-clone retry, deletion ordering and nonblocking delay-save notices\n";
}
'''

compiler = shutil.which('g++') or 'C:/msys64/ucrt64/bin/g++.exe'
environment = os.environ.copy()
environment['PATH'] = str(Path(compiler).parent) + os.pathsep + environment.get('PATH', '')
with tempfile.TemporaryDirectory(prefix='patch-snapshot-') as folder:
    cpp = Path(folder) / 'test.cpp'
    exe = Path(folder) / 'test.exe'
    cpp.write_text(prefix + production + checks, encoding='utf-8')
    subprocess.run([compiler, '-std=c++20', '-Wall', '-Wextra', '-Werror', str(cpp), '-o', str(exe)], check=True, env=environment)
    subprocess.run([str(exe)], check=True, env=environment)
