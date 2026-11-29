# Firmware 7.4.2 - Sound Edit shortcuts and menu navigation

Release date: **29 November 2026**. Changes from **7.4.1**.

## Changes for users

- **STEP button:** switches TO/SLICE, taking over the former TO button action. It no longer resets TRIM STEP to TOT/16; rotation still selects the trim increment.
- **TO button:** extends B to the cache capacity from the current A, or the source end if earlier, without moving A. In the Sampler recording editor it reaches the recording end.
- **VALUE shortcuts in Sound Edit:** GAIN resets to 1.0, MIDI to channel 1, PLAY MODE to Loop FWD, SLIDE to 0 and NOCLK to 0. A press takes priority over simultaneous rotation. Existing field availability and SD preview restrictions remain in effect.
- **Menu scrolling:** moving from RESET_SOLO to BROWSE_SD keeps as many preceding commands visible as fit, instead of moving BROWSE_SD to the far left.
- **Documentation:** updated README and Markdown/PDF User Guide describe the revised controls.

## Compatibility

Patch, Sound, MIDI Loop and FRAM storage formats are unchanged. Save the patch to retain Sound parameter edits.

## Validation

- PlatformIO `teensy41` release build completed successfully on 29 November 2026.

- Four targeted host regressions passed: Sound entry, trim source changes, SLIDE controls and menu navigation.
- The 42-page PDF guide was regenerated and the updated sections visually reviewed.

Hardware operation and listening checks remain separate from compilation and host regression checks.

## Download

Use [Lilla_v7_4_2.hex](https://github.com/SandroGrassia/Lilla_Audio_Sampler/releases/download/v7.4.2/Lilla_v7_4_2.hex). See the [User Guide](../User%20Guide.md) or its [PDF edition](../User%20Guide.pdf) for upload instructions.
