# Firmware 7.5.0 - Confirmed MIDI Loop track deletion

Release date: **1 December 2026**. Changes from **7.4.4**.

## Changes for users

- **Delete a complete track:** select the new DELETE row. Recorded tracks show DEL; empty tracks show no action. Press the corresponding Track encoder once to display COPY (confirmation), then press it again to delete the track and all four layer slots. COPY is a confirmation label, not a copying command.
- **Works while stopped or playing:** deletion stops the affected voices and cancels pending starts. Other tracks keep their data and playback state. Use SAVE to preserve a secondary-track deletion on SD.
- **One confirmation at a time:** pressing another recorded track transfers COPY to that track and restores DEL on the previous one. Moving the selection cancels confirmation. Outside the DELETE row, Track encoder presses retain their start/stop behavior.
- **Master deletion removes the whole loop:** Track 1 on screen (master track index 0) deletes the entire loop, including its SD file when saved. The first remaining SD loop is loaded, stopped and ready to play. If no loops remain, empty loop 0 is displayed. The menu DELETE command follows the same selection behavior. A failed SD deletion leaves the current loop intact.
- **Clearer MIDI Loop display:** the row order is TRACK, DELETE, LEVEL, SHIFT, TRANSP. Values, LEDs and Sound identifiers have more horizontal spacing; SOUND aligns with its first identifier and row titles use the standard title color.
- **Original tempo on load:** playback tempo is temporary and is no longer stored in MIDI Loop files. Loading a loop restores its original recorded duration; changing Tempo does not alter recorded events.

## Compatibility and scope

MIDI Loop files now use format version 4, without stored playback tempo. Earlier MIDI Loop formats are not supported. Patch, Sound and FRAM formats are unchanged. Existing 7.4.2-7.4.4 improvements, including Sound Edit shortcuts, Mixer navigation and effective mute, are retained.

Individual completed layers still cannot be deleted independently. Closing a recording with held notes retains the existing NoteOff behavior; this release does not add automatic NoteOff events at the recording boundary.

## Validation

- PlatformIO teensy41 release build succeeded with Teensy framework 1.62 and GCC 15.2.1.
- All 70 host regression scripts passed: 68 in the full run, then the Delay and menu-navigation fixtures passed after being updated for current source comments and Setup entries.
- Track deletion, DEL/COPY confirmation, active and queued voices, MIDI mute and loop SD format checks are covered.
- The 43-page Markdown/PDF guide was regenerated and visually reviewed.
- Free RAM1 for local variables: 26,496 bytes; RAM2 for malloc/new: 155,456 bytes.
- Hardware listening and control checks remain separate. The existing linker warning about a LOAD segment with RWX permissions remains.

## Download

Use [Lilla_v7_5_0.hex](https://github.com/SandroGrassia/Lilla_Audio_Sampler/releases/download/v7.5.0/Lilla_v7_5_0.hex). See the [User Guide](../User%20Guide.md) or its [PDF edition](../User%20Guide.pdf) for operation and upload instructions. Older firmware remains available in previous GitHub releases.
