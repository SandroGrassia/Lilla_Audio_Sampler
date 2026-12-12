"""Exercise track deletion, confirmation transfer and pointer navigation using production code."""
from pathlib import Path
from production_source import text_frame
import os
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
def read(path):
    return (ROOT / path).read_text(encoding='utf-8')
def method(source, signature):
    return re.search(r'^(?:FLASHMEM )?' + re.escape(signature) + r'\n\{.*?^\}', source, re.M | re.S).group(0)
def strip(source):
    return re.sub(r'^\s*#(?:include|pragma)[^\n]*', '', source, flags=re.M)

code = r'''
#include <cassert>
#include <cstring>
#include <string>
#include <cstdint>
#define FLASHMEM
#define F(x) x
constexpr int TRACKS = 4;
using elapsedMillis = uint32_t;
'''
code += strip(read('lib/SharedLoop/SharedLoop.h'))
code += r'''
uint32_t LOOP_events[TRACKS] = {}, LOOP_layer_events[TRACKS][LOOP_LAYERS] = {};
uint32_t LOOP_play_event[TRACKS][LOOP_LAYERS] = {}, LOOP_play_time[TRACKS][LOOP_LAYERS] = {};
bool LOOP_track_run[TRACKS] = {}, LOOP_track_run_memo[TRACKS] = {};
int LOOP_slide[TRACKS] = {}, LOOP_pitch_int[TRACKS] = {}, LOOP_volume_int[TRACKS] = {};
float LOOP_volume[TRACKS] = {};
int LOOP_id = 5, LOOP_menu_max = 1;
uint8_t element_Menu_LOOP[4] = {0, 3}, position_Menu_LOOP[4] = {0, 0, 0, 1};
bool LOOP_original = true, LOOP_run_button_state = true, LOOP_initial_selection_pending = false;
bool LOOP_metronomo_run = true, LOOP_metronomo_flag_IN[2] = {};
bool irq = true, delete_ok = true;
int page_entries = 0, sd_deletes = 0;
void AudioNoInterrupts() { assert(irq); irq = false; }
void AudioInterrupts() { assert(!irq); irq = true; }
struct Manager {
    int stopped[TRACKS] = {};
    void Stop_loop_track(int t) { assert(!irq && !LOOP_track_run[t]); ++stopped[t]; }
} Players_Manager;
struct { void println(const char *) {} } Serial;
struct { void Request_track_LED_switch_off(int) {} void Request_all_LED_switch_off() {} } Loop_led_set;
struct { void Leds_off() { assert(irq && !LOOP_metronomo_run); } } LOOP_metronomo;
void Clear_UI_events() {}
bool LOOP_Delete_midi_loop_from_SD(int id);
void LOOP_stop_and_reset_runnig_loop_data() {}
void Golive_with_MIDI_LOOP(bool restart) { assert(restart && LOOP_initial_selection_pending); ++page_entries; }
void LOOP_select_menu_elements() {}
constexpr int ILI9341_YELLOW = 1;
int cursor_track = 0;
std::string labels[TRACKS];
int display_coordinate_x(float n) { return n; }
int display_coordinate_y(float n) { return n; }
void Cancel_text_reset_cursor(int x, int, int) { cursor_track = x; labels[x].clear(); }
struct {
    int getCursorX() const { return cursor_track + 6 * labels[cursor_track].size(); }
    int getCursorY() const { return 6; }
    void setTextColor(int) {}
    void print(const char *text) { labels[cursor_track] = text; }
} tft;
int outline[TRACKS] = {};
void Frame_by_pixels(int x, int, int chars, bool show)
{
    if (!show) { assert(outline[x] == chars); }
    outline[x] = show ? chars : 0;
}
void Frame_by_pixels(int x, int y, int chars, float, bool show) { Frame_by_pixels(x,y,chars,show); }
''' + text_frame() + r'''
struct DisplayMidiLoop {
    TextFrame track_frame[TRACKS][value_LOOP_delete + 1];
    int delete_confirmation_track = -1;
    static constexpr int Loop_column_row_track[TRACKS][2] = {{0,5},{1,5},{2,5},{3,5}};
    static constexpr int Loop_column_row_DELETE[2] = {0,6};
    void Show_track_delete(int track);
    bool Confirm_track_delete(int track);
    void Cancel_track_delete();
    void Show_track_all_data(int t) { Show_track_delete(t); }
    void Show_menu() {}
    void Loop_show_pointerTrack(int, LOOP_track_value_name, bool);
    void Loop_show_pointerMenu(LOOP_menu_element_name, bool) {}
} Display_MidiLoop;
'''
display = read('lib/DisplayMidiLoop/DisplayMidiLoop.cpp')
for sig in ['void DisplayMidiLoop::Loop_show_pointerTrack(const int track, const LOOP_track_value_name pointerTrack, const bool show)', 'void DisplayMidiLoop::Show_track_delete(int track)', 'bool DisplayMidiLoop::Confirm_track_delete(int track)', 'void DisplayMidiLoop::Cancel_track_delete(void)']:
    code += method(display, sig) + '\n'
code += strip(read('lib/PointerMidiLoop/PointerMidiLoop.h'))
code += strip(read('lib/PointerMidiLoop/PointerMidiLoop.cpp'))
code += '\nPointerMidiLoop Pointer_MidiLoop;\n'
code += method(read('src/main.cpp'), 'void LOOP_Delete_track(int track)')
code += r'''
bool LOOP_Delete_midi_loop_from_SD(int id)
{
    assert(id == LOOP_id && irq && !LOOP_run_button_state);
    assert(!LOOP_metronomo_run && !LOOP_metronomo_flag_IN[1]);
    assert(labels[0] == "COPY"); // Never redraw DEL between confirmation and SD completion.
    for (int t = 0; t < TRACKS; ++t)
    {
        assert(!LOOP_track_run[t] && Players_Manager.stopped[t] > 0);
        assert(LOOP_events[t] == 8); // Data remains recoverable if SD deletion fails.
    }
    ++sd_deletes;
    return delete_ok;
}
void seed()
{
    LOOP_run_button_state = true;
    LOOP_metronomo_run = LOOP_metronomo_flag_IN[1] = true;
    for (int t = 0; t < TRACKS; ++t)
    {
        LOOP_events[t] = 8;
        LOOP_track_run[t] = LOOP_track_run_memo[t] = true;
        for (int l = 0; l < LOOP_LAYERS; ++l)
        {
            LOOP_layer_events[t][l] = 2;
            LOOP_play_event[t][l] = 1;
            LOOP_play_time[t][l] = 2000;
        }
        Display_MidiLoop.Show_track_delete(t);
    }
}
int main()
{
    seed();
    for (int t = 0; t < TRACKS; ++t)
    {
        Display_MidiLoop.Loop_show_pointerTrack(t, value_LOOP_delete, true);
        assert(outline[t] == 3);
    }
    assert(labels[1] == "DEL");
    assert(!Display_MidiLoop.Confirm_track_delete(1) && labels[1] == "COPY");
    assert(!Display_MidiLoop.Confirm_track_delete(2));
    assert(labels[1] == "DEL" && labels[2] == "COPY");
    assert(outline[0] == 3 && outline[1] == 3 && outline[2] == 4 && outline[3] == 3);
    Pointer_MidiLoop.Set_pointer_to_first_menu_element();
    for (int width : outline) { assert(width == 0); }
    assert(labels[2] == "DEL");
    Pointer_MidiLoop.Move_pointer(1);
    Pointer_MidiLoop.Move_pointer(1);
    assert(Pointer_MidiLoop.Get_pointer().track_value_element == value_LOOP_delete);
    Display_MidiLoop.Confirm_track_delete(1);
    Pointer_MidiLoop.Move_pointer(1);
    assert(labels[1] == "DEL" && Pointer_MidiLoop.Get_pointer().track_value_element == value_LOOP_level);
    Pointer_MidiLoop.Move_pointer(-1);
    assert(Pointer_MidiLoop.Get_pointer().track_value_element == value_LOOP_delete);
    Pointer_MidiLoop.Move_pointer(-1);
    assert(Pointer_MidiLoop.Get_pointer().field_name == field_LOOP_Menu);
    for (bool running : {false, true})
    {
        seed();
        LOOP_track_run[2] = running;
        assert(!Display_MidiLoop.Confirm_track_delete(2));
        assert(Display_MidiLoop.Confirm_track_delete(2));
        assert(labels[2] == "COPY" && Display_MidiLoop.delete_confirmation_track == -1);
        LOOP_Delete_track(2);
        assert(LOOP_events[2] == 0 && !LOOP_track_run[2] && !LOOP_track_run_memo[2] && labels[2].empty());
        for (int l = 0; l < LOOP_LAYERS; ++l)
        {
            assert(LOOP_layer_events[2][l] == 0 && LOOP_play_event[2][l] == 0 && LOOP_play_time[2][l] == 0);
        }
        assert(LOOP_events[1] == 8 && LOOP_track_run[1] && !LOOP_original && sd_deletes == 0);
    }
    seed();
    delete_ok = false;
    LOOP_track_run[1] = false;
    assert(!Display_MidiLoop.Confirm_track_delete(0));
    assert(Display_MidiLoop.Confirm_track_delete(0));
    LOOP_Delete_track(0);
    assert(LOOP_events[0] == 8 && page_entries == 0 && labels[0] == "DEL");
    assert(!LOOP_run_button_state && !LOOP_track_run_memo[1] && LOOP_track_run_memo[0]);
    assert(!Display_MidiLoop.Confirm_track_delete(0));
    assert(Display_MidiLoop.Confirm_track_delete(0));
    LOOP_Delete_track(0); // Retrying while stopped must retain the saved track selection.
    assert(LOOP_events[0] == 8 && !LOOP_track_run_memo[1] && LOOP_track_run_memo[0]);
    delete_ok = true;
    assert(!Display_MidiLoop.Confirm_track_delete(0));
    assert(Display_MidiLoop.Confirm_track_delete(0));
    LOOP_Delete_track(0);
    for (int t = 0; t < TRACKS; ++t)
    {
        assert(LOOP_events[t] == 0 && !LOOP_track_run[t] && !LOOP_track_run_memo[t]);
        assert(Players_Manager.stopped[t] > 0);
    }
    assert(LOOP_id == NEW_LOOP && page_entries == 1 && irq);
    seed();
    LOOP_Delete_track(0);
    assert(sd_deletes == 3 && page_entries == 2); // Unsaved master never deletes an SD file.
}
'''
compiler = shutil.which('g++') or 'C:/msys64/ucrt64/bin/g++.exe'
env = os.environ.copy()
env['PATH'] = str(Path(compiler).parent) + os.pathsep + env.get('PATH', '')
with tempfile.TemporaryDirectory(prefix='lilla-track-delete-') as directory:
    cpp, exe = Path(directory) / 'delete.cpp', Path(directory) / 'delete.exe'
    cpp.write_text(code, encoding='utf-8')
    subprocess.run([compiler, '-std=c++20', '-Wall', '-Wextra', '-Werror', str(cpp), '-o', str(exe)], check=True, env=env)
    subprocess.run([str(exe)], check=True, env=env)
print('PASS: DEL/COPY transfer, navigation cancellation, stopped/playing track deletion, master deletion and failure preservation')
