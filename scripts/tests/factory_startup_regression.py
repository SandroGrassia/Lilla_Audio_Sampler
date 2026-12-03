"""Verify the production factory setup and a cold metadata reload using simulated FRAM."""
from audio_block_fixture import AUDIO_BLOCK_FLAG
from pathlib import Path
import os
import runpy
import subprocess
import tempfile
from production_source import method

ROOT = Path(__file__).resolve().parents[2]
runtime = runpy.run_path(str(Path(__file__).with_name('fram_runtime_regression.py')))
base = runtime['base']
main = (ROOT / 'src/main.cpp').read_text(encoding='utf-8')


fixture = runtime['fixture']
prefix = base['prefix'].replace('struct SerialStub {', 'struct SerialStub {\n    void println() {}\n    void println(int) {}')
prefix = prefix.replace('struct FlashMock { bool exists(const char *) { return false; } } SerialFlash;', 'struct FlashMock { int probes = 0; bool exists(const char *) { ++probes; return false; } } SerialFlash;')
production = runtime['methods'] + r'''
int sd_accesses = 0;
bool ArchivingManager::Copy_Patch_from_RAM_to_SD(const int) { ++sd_accesses; return false; }
ArchivingManager Archive;
int Patch_id = 99, Sound_id = 99;
Delay_data_struct Delay_data{};
int erases = 0;
void Require_FRAM(byte result) { assert(result == 0); }
void VFS_Erase_all_packets()
{
    assert(Archive.Check_FRAM_archive() != 0); // Do not publish READY before packet cleanup.
    ++erases;
}
'''
for signature in ['void P_Delete_all_Patches_and_Sounds(void)', 'bool Factory_setup_FRAM(bool first_startup, bool preserve_setup)', 'uint8_t P_Get_first_Patch_id_existing(void)']:
    production += method(main, signature)

checks = r'''
int main()
{
    LillaFram.reset();
    for (int pattern : {0, 0xff, 0xa5, -1})
    {
        // Even plausible old registry contents in RAM must not survive first initialization.
        FileNameRegistry::Clear();
        assert(FileNameRegistry::Add("Stale.raw") > 0);
        for (size_t i = 0; i < LillaFram.memory.size(); ++i)
        {
            LillaFram.memory[i] = pattern < 0 ? static_cast<uint8_t>(i * 37 + 11) : pattern;
        }
        LillaFram.clear_io();
        SerialFlash.probes = 0;
        assert(Factory_setup_FRAM(true, false));
        assert(sd_accesses == 0 && erases == 0 && SerialFlash.probes == 0);
        std::vector<bool> written(LillaFRAM_2x512::TOTAL_SIZE, false);
        for (const auto &write : LillaFram.writes)
        {
            std::fill(written.begin() + write.first, written.begin() + write.first + write.second, true);
        }
        assert(std::all_of(written.begin(), written.end(), [](bool value) { return value; }));
        for (int id = 1; id < FileNameRegistry::FILES; ++id)
        {
            assert(!FileNameRegistry::Assigned(id));
        }
        assert(std::all_of(LillaFram.memory.begin() + ArchivingManager::FRAM_FIRST_FREE_ADDRESS, LillaFram.memory.end(), [](uint8_t value) { return value == 0; }));
        assert(Archive.Check_FRAM_archive() == 0);
        // Discard volatile objects, keeping only persistent FRAM, as on a power cycle.
        P_Delete_all_Patches_and_Sounds();
        Delay_data = {};
        FileNameRegistry::Clear();
        assert(Archive.Check_FRAM_archive() == 0);
        char filename[FileNameRegistry::FILENAME_BYTES];
        assert(std::strcmp(FileNameRegistry::Filename(0, filename), "0.raw") == 0);
        ArchivingManager::FRAM_Repair_report patches{};
        ArchivingManager::FRAM_Recording_repair_report recordings{};
        ArchivingManager::FRAM_System_repair_report system{};
        assert(Archive.Repair_System_in_FRAM(system) == 0 && !system.defaulted);
        assert(Archive.Repair_Recordings_in_FRAM(recordings) == 0 && recordings.cleared_recordings == 0);
        assert(Archive.Repair_Patch_Sound_in_FRAM(patches) == 0);
        assert(patches.cleared_patches == 0 && patches.cleared_sounds == 0 && patches.defaulted_sounds == 0);
        uint16_t failed_id = 0;
        bool failed_sound = false;
        assert(Archive.Load_Patch_Sound_from_FRAM(failed_id, failed_sound) == 0);
        assert(P_Get_first_Patch_id_existing() == 0);
        assert(Patch[0].used && Patch[0].instruments == 1);
        const auto &instrument = Patch[0].Instrument[0];
        assert(instrument.used && instrument.sound_id == 0 && instrument.root_key == 60);
        assert(instrument.from_note == 0 && instrument.to_note == 127 && !instrument.Filter.use);
        assert(Sound[0].used && Sound[0].file == 0 && Sound[0].A == 0 && Sound[0].B == 40000);
        assert(Sound[0].gain > 0 && Sound[0].sustain > 0);
        assert(Sound[0].B < 43996); // Built-in 0.raw bounds (also checked against its production declaration below).
        for (int id = 1; id < PATCHES_MAX; ++id)
        {
            assert(!Patch[id].used);
        }
        for (int id = 1; id < SOUNDS_MAX; ++id)
        {
            assert(!Sound[id].used);
        }
        for (int id = 0; id < RECORDINGS; ++id)
        {
            assert(Archive.Read_DS_Recording(id) == 0);
            assert(Recording[id].consistent && Recording[id].packets == 0);
        }
        int8_t octave = 0;
        uint8_t step = 255;
        assert(Archive.Read_first_octave(octave) == 0 && octave == -2);
        assert(Archive.Read_key_step(step) == 0 && step == 0);
        assert(Archive.Read_Delay(0, Delay_data) == 0);
        assert(Delay_data.samples == 24 && Delay_data.loop_gain == 65 && Delay_data.instrument_route == 0 && Delay_data.lpf_cutoff == LPF_MAX);
    }
    // Both registry copies are independently usable after first initialization.
    LillaFram.memory[FileNameRegistry::ADDRESS] ^= 1;
    assert(FileNameRegistry::Load() && FileNameRegistry::Find("0.raw") == 0);
    assert(Factory_setup_FRAM(true, false));
    LillaFram.memory[FileNameRegistry::ADDRESS + FileNameRegistry::BANK_BYTES] ^= 1;
    assert(FileNameRegistry::Load() && FileNameRegistry::Find("0.raw") == 0);

    // A normal Factory Reset keeps imported filenames and still performs its external cleanup.
    const int imported = FileNameRegistry::Add("Piano.raw");
    assert(imported > 0 && FileNameRegistry::Save());
    assert(Factory_setup_FRAM(false, false));
    assert(sd_accesses == 1 && erases == 1);
    assert(FileNameRegistry::Load() && FileNameRegistry::Find("Piano.raw") == imported);

    // Failed writes stop initialization without publishing a ready archive or touching SD/Flash.
    for (int fail_at : {1, 4, 50, 1100, 1200})
    {
        LillaFram.reset();
        LillaFram.fail_at = fail_at;
        const int probes = SerialFlash.probes;
        assert(!Factory_setup_FRAM(true, false));
        LillaFram.clear_io();
        assert(Archive.Check_FRAM_archive() != 0);
        assert(sd_accesses == 1 && erases == 1 && SerialFlash.probes == probes);
    }
    std::puts("PASS: dirty-chip initialization, both registry banks, cold reload, Patch 0/Sound 0 only, no SD/Flash access, normal reset preservation and failed writes");
}
'''
assert 'zeroraw[43996]' in (ROOT / 'include/ZeroRaw.h').read_text()
compiler = runtime['compiler']
with tempfile.TemporaryDirectory(prefix='lilla-factory-startup-') as directory:
    cpp = Path(directory) / 'factory.cpp'
    exe = Path(directory) / 'factory.exe'
    cpp.write_text(prefix + runtime['mock'] + base['runtime'] + fixture + production + checks, encoding='utf-8')
    subprocess.run([compiler, AUDIO_BLOCK_FLAG, '-include', str(Path(__file__).with_name('sd_sound_source_stub.h').resolve()), '-std=c++20', '-Wall', '-Wextra', '-Werror', str(cpp), str(Path(__file__).with_name('sd_sound_source_stub.cpp').resolve()), '-o', str(exe)], check=True)
    environment = os.environ.copy()
    environment['PATH'] = str(Path(compiler).parent) + os.pathsep + environment.get('PATH', '')
    subprocess.run([str(exe)], check=True, env=environment)
