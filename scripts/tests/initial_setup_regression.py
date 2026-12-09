"""Exercise first-start checkpoints, real FRAM initialization and the existing VFS selection UI."""
from audio_block_fixture import AUDIO_BLOCK_FLAG
from pathlib import Path
import os
import runpy
import subprocess
import tempfile
from production_source import method

factory = runpy.run_path(str(Path(__file__).with_name('factory_startup_regression.py')))
ROOT = factory['ROOT']
source = (ROOT / 'src/main.cpp').read_text(encoding='utf-8')
production = factory['production'].replace('bool Factory_setup_FRAM(', 'bool Actual_factory_setup_FRAM(')
fixture = r'''
int factory_calls = 0, imports = 0, formats = 0, creates = 0, conversions = 0;
int upload_audio = 0, sd_audio = 0, selected_packets = -1;
bool import_ok = true, create_ok = true, conversion_ok = true, card_present = true;
bool Factory_setup_FRAM(bool first, bool preserve)
{
    ++factory_calls;
    return Actual_factory_setup_FRAM(first, preserve);
}
int Startup_audio_folder(const char *path) { return std::string(path) == "/UPLOAD_AUDIO_FILES" ? upload_audio : sd_audio; }
bool Startup_erase_flash() { ++formats; return true; }
bool SET_Copy_audio_files_from_SD_to_Flash(bool &changed, bool confirm)
{
    assert(!confirm);
    ++imports;
    changed = true;
    return import_ok;
}
bool VFS_Create_packets(int count) { ++creates; selected_packets = count; return create_ok; }
struct { void Read_all_file_data() {} } File_scanner;
struct SdStorage { static bool Begin() { return card_present; } };
struct DisplaySetup { static void SETUP_show_read_progress(const char *) {} };
struct UserAudioImport
{
    struct Report { int errors; bool index_ready; };
    template<class... T> static Report Run(T...)
    {
        ++conversions;
        return {conversion_ok ? 0 : 1, conversion_ok};
    }
};
void SET_WAV_raw_data() {}
void SET_AIFF_raw_data() {}
constexpr int ILI9341_WHITE = 1, ILI9341_RED = 2, EN_PB_Value = 0, EN_PB_Select = 1;
constexpr uint32_t FLASH_FREE_SPACE = 131072;
int VFS_packets = 0, VFS_packets_max = 0, result = 0, rotations = 0, confirmations = 0;
uint32_t Get_flash_size() { return 302u * 65536; }
uint32_t Get_flash_occupation() { return 0; }
void Clear_UI_events() {}
void delay(int) {}
int Read_encoder_simple(int) { return rotations++ < 2 ? 1 : -1; }
bool Read_pushbutton(int) { return ++confirmations == 3; }
struct { void Update() {} } Shifters_manager;
struct
{
    void VFS_Make_presentation() {}
    void VFS_Make_assignments() {}
    void VFS_show_packets() {}
    void VFS_Make_not_enough_memory_for_sampler() {}
} Display_Storage;
template<class... T> void Show_popup_text(T...) {}
'''
fixture += method(source, 'int VFS_Select_packets(void)')
fixture += method(source, 'bool Startup_initial_step(InitialSetup::State &state)')
checks = r'''
void reset()
{
    LillaFram.reset();
    factory_calls = imports = formats = creates = conversions = rotations = confirmations = 0;
    selected_packets = -1;
    upload_audio = sd_audio = 0;
    import_ok = create_ok = conversion_ok = card_present = true;
    SD.files.clear();
}
InitialSetup::State read()
{
    InitialSetup::State state;
    assert(InitialSetup::Read(state));
    return state;
}
void step(InitialSetup::Phase expected)
{
    auto state = read();
    assert(state.phase == expected);
    assert(Startup_initial_step(state));
}
int main()
{
    // Absent input folders still offer the existing allocation page and initialize empty Flash.
    reset();
    step(InitialSetup::InitializeFram);
    step(InitialSetup::PrepareFlash);
    step(InitialSetup::ChooseVfs);
    assert(confirmations == 3 && rotations == 3);
    assert(read().packets == 102);
    create_ok = false;
    auto state = read();
    assert(!Startup_initial_step(state));
    assert(read().phase == InitialSetup::CreateVfs && read().packets == 102);
    create_ok = true;
    step(InitialSetup::CreateVfs);
    step(InitialSetup::PrepareSd);
    assert(read().phase == InitialSetup::Complete && factory_calls == 1 && imports == 0 && conversions == 0 && formats == 1);
    assert(selected_packets == 102 && confirmations == 3);

    // Import and conversion failures retain their phases and do not clear FRAM again.
    reset();
    upload_audio = sd_audio = 1;
    SD.open("/AUDIO_FILES", FILE_WRITE);
    step(InitialSetup::InitializeFram);
    step(InitialSetup::PrepareFlash);
    import_ok = false;
    state = read();
    assert(!Startup_initial_step(state) && read().phase == InitialSetup::ImportFlash);
    import_ok = true;
    step(InitialSetup::ImportFlash);
    step(InitialSetup::ChooseVfs);
    step(InitialSetup::CreateVfs);
    step(InitialSetup::PrepareSd);
    card_present = false;
    state = read();
    assert(!Startup_initial_step(state) && read().phase == InitialSetup::ConvertSd);
    card_present = true;
    conversion_ok = false;
    state = read();
    assert(!Startup_initial_step(state) && read().phase == InitialSetup::ConvertSd);
    conversion_ok = true;
    step(InitialSetup::ConvertSd);
    assert(read().phase == InitialSetup::Complete && factory_calls == 1 && formats == 0 && imports == 2 && conversions == 2);

    // A recognized archive without checkpoints must never enter destructive automatic setup.
    reset();
    assert(Actual_factory_setup_FRAM(true, false));
    assert(read().phase == InitialSetup::Complete);
    LillaFram.memory[12] ^= 1;
    assert(read().phase == InitialSetup::Complete); // Normal archive recovery owns a bad header CRC.
    LillaFram.clear_io();
    LillaFram.fail_at = 1;
    assert(!InitialSetup::Read(state));

    // A torn checkpoint update must retain the previous phase and confirmed allocation.
    for (int budget = 0; budget < 24; ++budget)
    {
        reset();
        assert(read().phase == InitialSetup::InitializeFram);
        assert(InitialSetup::Save({InitialSetup::CreateVfs, 102}));
        LillaFram.stop_after = budget;
        assert(!InitialSetup::Save({InitialSetup::PrepareSd, 102}));
        LillaFram.clear_io();
        assert(read().phase == InitialSetup::CreateVfs && read().packets == 102);
    }

    // The setup checkpoint survives an interrupted FRAM clear and can initialize it again.
    reset();
    state = read();
    assert(InitialSetup::Save(state));
    LillaFram.clear_io();
    LillaFram.fail_at = 50;
    assert(!Actual_factory_setup_FRAM(true, true));
    LillaFram.clear_io();
    assert(read().phase == InitialSetup::InitializeFram);
    step(InitialSetup::InitializeFram);
    assert(read().phase == InitialSetup::PrepareFlash && Archive.Check_FRAM_archive() == 0);
    puts("PASS: automatic setup phases, existing-archive protection, confirmed VFS choice, SD/Flash retries, interrupted FRAM clear and torn checkpoints");
}
'''
with tempfile.TemporaryDirectory(prefix='lilla-initial-setup-') as directory:
    cpp = Path(directory) / 'setup.cpp'
    exe = Path(directory) / 'setup.exe'
    cpp.write_text(factory['prefix'] + factory['runtime']['mock'] + factory['base']['runtime'] + factory['fixture'] + production + fixture + checks, encoding='utf-8')
    compiler = factory['compiler']
    subprocess.run([compiler, AUDIO_BLOCK_FLAG, '-include', str(ROOT / 'scripts/tests/sd_sound_source_stub.h'), '-std=c++20', '-Wall', '-Wextra', '-Werror', str(cpp), str(ROOT / 'scripts/tests/sd_sound_source_stub.cpp'), '-o', str(exe)], check=True)
    env = os.environ.copy()
    env['PATH'] = str(Path(compiler).parent) + os.pathsep + env.get('PATH', '')
    subprocess.run([str(exe)], check=True, env=env)
