"""Exercise production NEW navigation and recording resume control blocks."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[2] / 'src/main.cpp').read_text(encoding='utf-8')
start = source.index('            const int navigation_id =')
navigation = source[start:source.index('            PRINT_CONTROL_POINT(new_loop_id);', start)]
start = source.index('            if (Read_pushbutton(PB_Rec[track])', source.index('        // Recording'))
condition = source[start:source.index('\n', start)].strip()[4:-1]
start = source.index('                    case value_LOOP_Delete:')
delete = source[start:source.index('            // Change tempo', start)]
delete = delete[:delete.index('                    break;\n                    }')] + '                    break;\n'
start = source.index('    if (LOOP_initial_selection_pending)', source.index('FLASHMEM void Golive_with_MIDI_LOOP(bool restart)\n{'))
selection = source[start:source.index('    LOOP_select_menu_elements();', start)]
code = r"""
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
constexpr int NEW_LOOP = -1, TRACKS = 4, MASTER_TRACK = 0;
bool saved[10] = {};
int LOOP_Get_next_loop_id_in_SD(int id)
{
    for (int i = id + 1; i < 10; ++i)
    {
        if (saved[i])
        {
            return i;
        }
    }
    return id;
}
int LOOP_Get_previous_loop_id_in_SD(int id)
{
    for (int i = id - 1; i >= 0; --i)
    {
        if (saved[i])
        {
            return i;
        }
    }
    return id;
}
int Navigate(int LOOP_id, int LOOP_suggested_id, int result)
{
    NAVIGATION
    return new_loop_id;
}
bool LOOP_run_button_state;
int LOOP_events[TRACKS] = {};
int PB_Rec[TRACKS] = {};
bool pressed = true;
bool Read_pushbutton(int) { return pressed; }
bool Can_record(int track)
{
    return CONDITION;
}
int LOOP_id = NEW_LOOP, LOOP_suggested_id = NEW_LOOP, LOOP_time = 0;
bool LOOP_original = true, LOOP_initial_selection_pending = false;
bool LOOP_track_run[TRACKS] = {}, LOOP_track_run_memo[TRACKS] = {};
int LOOP_play_event[TRACKS][4] = {};
bool delete_ok = true;
struct { void println(const char *) {} } Serial;
#define F(text) text
constexpr int value_LOOP_Delete = 3;
void Clear_UI_events() {}
struct { void Setup(int) {} } LOOP_metronomo;
void LOOP_set_time_order(int) {}
void LOOP_stop_and_reset_runnig_loop_data()
{
    LOOP_time = 0;
    for (auto &count : LOOP_events) { count = 0; }
    for (auto &running : LOOP_track_run) { running = false; }
}
bool LOOP_Delete_midi_loop_from_SD(int id)
{
    if (!delete_ok) { return false; }
    saved[id] = false;
    return true;
}
bool LOOP_Copy_midi_loop_from_SD_to_RAM(int id)
{
    assert(saved[id]);
    LOOP_events[0] = 2;
    LOOP_time = 1000;
    return true;
}
int LOOP_Get_first_loop_id_free()
{
    for (int id = 0; id < 10; ++id) { if (!saved[id]) { return id; } }
    return NEW_LOOP;
}
void Golive_with_MIDI_LOOP(bool restart)
{
    SELECTION
    (void)restart;
}
void Delete()
{
    switch (value_LOOP_Delete)
    {
        DELETE_BLOCK
    }
}
int main()
{
    for (int i = 0; i < 5; ++i)
    {
        saved[i] = true;
    }
    assert(Navigate(NEW_LOOP, 5, -1) == 4);
    assert(Navigate(NEW_LOOP, 5, 1) == NEW_LOOP);
    saved[7] = true;
    assert(Navigate(NEW_LOOP, 5, 1) == 7);
    assert(Navigate(4, 5, -1) == 3);
    assert(Navigate(0, 5, -1) == 0);
    assert(Navigate(NEW_LOOP, 0, -1) == NEW_LOOP);
    for (bool running : {false, true})
    {
        LOOP_run_button_state = running;
        for (int master_events : {0, 10})
        {
            LOOP_events[MASTER_TRACK] = master_events;
            for (int track : {0, 1, 2, 3})
            {
                pressed = true;
                assert(Can_record(track) == ((track == MASTER_TRACK && master_events == 0) || (running && master_events > 0)));
                pressed = false;
                assert(!Can_record(track));
            }
        }
    }
    for (auto &exists : saved) { exists = false; }
    saved[2] = saved[5] = saved[8] = true;
    LOOP_id = 5;
    Delete();
    assert(!saved[5] && LOOP_id == 2 && LOOP_events[0] == 2 && !LOOP_run_button_state);
    assert(LOOP_track_run_memo[0] && !LOOP_track_run[0]);
    Delete();
    assert(!saved[2] && LOOP_id == 8);
    delete_ok = false;
    Delete();
    assert(saved[8] && LOOP_id == 8 && LOOP_events[0] == 2);
    delete_ok = true;
    Delete();
    assert(!saved[8] && LOOP_id == NEW_LOOP && LOOP_suggested_id == 0 && LOOP_events[0] == 0 && LOOP_time == 0);
    assert(Navigate(LOOP_id, LOOP_suggested_id, 1) == NEW_LOOP);
    assert(Navigate(LOOP_id, LOOP_suggested_id, -1) == NEW_LOOP);
    std::puts("PASS: NEW neighbours, navigation boundaries, REC from STOP restricted to master, running REC eligibility");
}
""".replace('NAVIGATION', navigation).replace('CONDITION', condition).replace('SELECTION', selection).replace('DELETE_BLOCK', delete)
compiler = shutil.which('g++') or 'C:/msys64/ucrt64/bin/g++.exe'
with tempfile.TemporaryDirectory(prefix='lilla-controls-') as directory:
    cpp, exe = Path(directory) / 'controls.cpp', Path(directory) / 'controls.exe'
    cpp.write_text(code, encoding='utf-8')
    subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror', str(cpp), '-o', str(exe)], check=True)
    environment = os.environ.copy()
    environment['PATH'] = str(Path(compiler).parent) + os.pathsep + environment.get('PATH', '')
    subprocess.run([str(exe)], check=True, env=environment)
