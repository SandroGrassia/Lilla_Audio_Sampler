# Host regression tests

From the repository root, run:

```powershell
python -B scripts/tests/run_regressions.py
```

The runner discovers `*_regression.py`, executes each script in a separate process, continues after failures, and exits with status 1 if any test fails. Helper modules are not executed as tests. Python bytecode caches are disabled for the runner's child processes.

Requirements:

- Python 3.10 or newer; no additional Python packages are required.
- GCC `g++` with C++20 support on `PATH`. On Windows the runner also detects `C:/msys64/ucrt64/bin/g++.exe` and adds its directory to the child processes' `PATH` for runtime DLLs.
- Build both variants with `platformio run -e lilla_128 -e lilla_64` to prepare their dependencies. MIDI tests read the Teensy framework under `%USERPROFILE%/.platformio/packages/framework-arduinoteensy`. Import tests use `dr_libs` from the selected environment under `.pio/libdeps`. The tests default to `lilla_128`. Set `LILLA_TEST_ENV=lilla_64` to run them for 64-sample blocks.
- Tests create and compile temporary C++ fixtures in the system temporary directory. They do not upload firmware or require a connected board.

Useful selections:

```powershell
python -B scripts/tests/run_regressions.py --list
python -B scripts/tests/run_regressions.py --match loop
python -B scripts/tests/run_regressions.py --mp3
```

`--mp3` adds the longer MP3 import/resampling cases. These require FFmpeg with `libmp3lame`, either on `PATH` or installed below `.pio/test-tools`. The normal suite still compiles the MP3 import code, but skips those generated audio fixtures.

Individual scripts can also be run with `python -B scripts/tests/<name>_regression.py`. Host tests validate logic using hardware stubs; firmware compilation and listening/timing tests on Teensy remain separate checks.

The SLIDE regressions cover FWD and REV playback with signed window motion, end-of-source clamping, NoClick between consecutive windows, fractional pitch, interpolation history, shared-buffer reuse and note-start reset (`player_slide_regression.py`), plus conditional SOUND cursor navigation and signed display layout for both modes (`sound_slide_controls_regression.py`). Positive SLIDE moves the window toward the end of the source in either playback direction; negative SLIDE moves it toward the beginning. FRAM runtime and cache regressions also cover persistence and complete-source selection for sliding RAW loops.

`player_slide_edit_regression.py` checks continuous step edits through the production voice edit path: a started or prefetched junction retains its destination, zero freezes the reached window, reversal starts from the reached file edge, repeated edits coalesce, and only the next Note On resets the original window. A bounded history of step changes retains interpolation context without allocating audio buffers; a sudden pitch increase limits filter history to the retained trajectory.

SLIDE values refer to pitch 1. The renderer divides the step by the effective playback pitch, retaining fractional window positions across cycles and edits. The SLIDE tests compare window displacement over equal output durations at different pitches, exercise pitch changes across prefetched crossfades, and check fractional accumulation at large source offsets and clamping during long playback.

The edit regression also runs the production queued-edit block for From, To, Slice and NoClick changes in FWD/REV. These edits retain accumulated window motion and the current read position where the resized window permits it, including when SLIDE has been set to zero. It checks outgoing crossmix lengths of 0, 32 and 128 samples, source-edge resizing, fractional motion and reset on the next note.
