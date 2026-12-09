"""Replay quick taps and bouncing contacts through the firmware debounce logic."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
buttons = root / "lib/Pushbuttons"
with tempfile.TemporaryDirectory() as folder:
    work = Path(folder)
    (work / "Arduino.h").write_text("#include <cstdint>\nuint32_t millis();\n")
    (work / "config.h").write_text("")
    (work / "UserInterface.h").write_text("constexpr int PUSHBUTTONS = 2;\n")
    (work / "test.cpp").write_text(r'''
#include <cassert>
#include "Pushbuttons.h"
uint32_t now;
uint32_t millis() { return now; }
int main()
{
    Pushbuttons buttons;
    now = UINT32_MAX - 25;
    assert(!buttons.Transmit_position(0, 0));
    now += 10;
    assert(buttons.Transmit_position(0, 1));
    now += 3;
    assert(!buttons.Transmit_position(0, 0)); // Contact bounce.
    now += 2;
    assert(buttons.Transmit_position(0, 1));
    now += 49;
    assert(buttons.Transmit_position(0, 1));
    assert(buttons.Get_value(0));
    now += 1;
    assert(!buttons.Transmit_position(0, 1));
    assert(!buttons.Get_value(0));
    assert(buttons.Get_change(0)); // Release did not erase the unread press.
    assert(!buttons.Get_change(0));
    assert(!buttons.Transmit_position(0, 0));
    assert(buttons.Get_change(0));
    ++now;
    assert(buttons.Transmit_position(0, 1));
    now += 80; // Next scan finds another press after a sufficient release.
    assert(!buttons.Transmit_position(0, 0));
    assert(buttons.Get_change(0));
    now += 200;
    assert(!buttons.Transmit_position(0, 0));
    assert(!buttons.Get_change(0)); // Holding a button produces one press.
}
''')
    exe = work / "test.exe"
    subprocess.run(["g++", "-std=c++20", "-I", str(work), "-I", str(buttons), str(work / "test.cpp"), str(buttons / "Pushbuttons.cpp"), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
