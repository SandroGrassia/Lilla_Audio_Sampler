"""Exercise saved SYSTEM INFO counts without changing the runtime editing model."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
from production_source import method

root = Path(__file__).resolve().parents[2]
source = (root / 'lib/ArchivingManager/ArchivingManager.cpp').read_text()
code = r'''
#include <cassert>
#include <iostream>
#define FLASHMEM
constexpr int PATCHES_MAX = 3, SOUNDS_MAX = 4, RECORDINGS = 3;
struct LillaFRAM_2x512 { static constexpr int ERROR_0 = 0; };
struct FRAM_Patch_struct { int used = 0; };
struct FRAM_Sound_struct { int used = 0; };
struct FRAM_Recording_struct { bool consistent = true; int packets = 0; };
class ArchivingManager {
public:
    int failure = -1, reads = 0;
    FRAM_Patch_struct patches[PATCHES_MAX] = {{1}, {0}, {1}};
    FRAM_Sound_struct sounds[SOUNDS_MAX] = {{0}, {1}, {1}, {0}};
    FRAM_Recording_struct recordings[RECORDINGS] = {{true, 4}, {false, 3}, {true, 0}};
    int FRAM_Read_patch(int id, FRAM_Patch_struct &out) { out = patches[id]; return reads++ == failure; }
    int FRAM_Read_sound(int id, FRAM_Sound_struct &out) { out = sounds[id]; return reads++ == failure; }
    int FRAM_Read_recording(int id, FRAM_Recording_struct &out) { out = recordings[id]; return reads++ == failure; }
    bool Count_saved_content(int &, int &, int &);
};
'''
code += method(source, 'FLASHMEM bool ArchivingManager::Count_saved_content(int &patches, int &sounds, int &recordings)')
code += r'''
int main() {
    int patches, sounds, recordings;
    ArchivingManager archive;
    assert(archive.Count_saved_content(patches, sounds, recordings));
    assert(patches == 2 && sounds == 2 && recordings == 1);
    for (int fail = 0; fail < PATCHES_MAX + SOUNDS_MAX + RECORDINGS; ++fail) {
        archive.reads = 0;
        archive.failure = fail;
        assert(!archive.Count_saved_content(patches, sounds, recordings));
        assert(archive.reads == fail + 1);
    }
    std::cout << "PASS: persisted inventory counts and read failure propagation\n";
}
'''
compiler = shutil.which('g++') or 'C:/msys64/ucrt64/bin/g++.exe'
main_source = (root / 'src/main.cpp').read_text(encoding='utf-8')
info = method(main_source, 'bool SET_Show_system_info(void)')
navigation = r'''
#include <cassert>
enum { PB_Tools, EN_PB_Select };
int button, scans, clears, pages, frames;
constexpr int SET_menu = 6;
void Clear_UI_events() { ++clears; }
bool Read_pushbutton(int id) { return scans == 2 && id == button; }
struct { void Update() { assert(++scans <= 2); } } Shifters_manager;
struct {
    void SETUP_show_SETUP_page() { ++pages; }
    void SETUP_show_frame(int item) { assert(item == SET_menu); ++frames; }
} Display_Setup;
bool navigate() {
''' + info[info.index('    Clear_UI_events();'):] + r'''
int main() {
    button = PB_Tools;
    assert(navigate() && clears == 2 && pages == 0 && frames == 0);
    scans = clears = 0;
    button = EN_PB_Select;
    assert(!navigate() && clears == 2 && pages == 1 && frames == 1);
}
'''
env = os.environ.copy()
env['PATH'] = str(Path(compiler).parent) + os.pathsep + env.get('PATH', '')
with tempfile.TemporaryDirectory(prefix='system-info-') as folder:
    cpp = Path(folder) / 'test.cpp'
    exe = Path(folder) / 'test.exe'
    cpp.write_text(code)
    subprocess.run([compiler, '-std=c++20', '-Wall', '-Wextra', '-Werror', str(cpp), '-o', str(exe)], check=True, env=env)
    subprocess.run([str(exe)], check=True, env=env)
    cpp.write_text(navigation)
    subprocess.run([compiler, '-std=c++20', '-Wall', '-Wextra', '-Werror', str(cpp), '-o', str(exe)], check=True, env=env)
    subprocess.run([str(exe)], check=True, env=env)
    print('PASS: TOOLS exits directly and CONFIRM restores the Setup selection')
