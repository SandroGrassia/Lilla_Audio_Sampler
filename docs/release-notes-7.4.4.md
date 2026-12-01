# Firmware 7.4.4 - Simpler Mixer navigation and effective mute

Release date: **29 November 2026**. Changes from **7.4.3**.

## Changes for users

- Mixer uses one selection level. The pointer starts on the first instrument's MUTE and moves horizontally across instrument sources and L_IN, then continues on GAIN, PAN, LINEOUT and PRE_LIST. Navigation wraps in both directions; the selected column remains brighter.
- Activating instrument MUTE stops sounding notes with a short fade and cancels pending starts. Queued replacements belonging to other instruments are retained.
- Muted instruments and Sounds with Gain set to zero do not receive new playback NoteOn events from the MIDI controller or MIDI Loop. Other instruments still respond normally. Raising Gain or unmuting accepts subsequent notes without replaying discarded events.
- Mute and Gain remain separate. Gain zero alone silences existing voices without terminating them. L_IN mute and input gain, MIDI recording and MIDI output behavior are unchanged.
- Patch, Sound, MIDI Loop and FRAM storage formats are unchanged.
- Source comments were clarified; this documentation work does not change audio behavior.

## Validation

- PlatformIO teensy41 build completed with Teensy framework/tools 1.62 and GCC 15.2.1.
- Player state, MIDI mute and Mixer prelisten regression tests passed.
- The 42-page PDF guide was regenerated; cover, Mixer instructions and firmware installation pages were visually reviewed.
- Hardware listening and timing checks remain to be performed. The build retains the existing linker warning about a LOAD segment with RWX permissions.

## Download

Use [Lilla_v7_4_4.hex](https://github.com/SandroGrassia/Lilla_Audio_Sampler/releases/download/v7.4.4/Lilla_v7_4_4.hex). See the [User Guide](../User%20Guide.md) or its [PDF edition](../User%20Guide.pdf) for upload instructions. Older firmware remains available in previous GitHub releases.
