# Firmware 7.4.3 - Restored Teensy build configuration

Release date: **29 November 2026**. Changes from **7.4.2**.

## Changes for users

- Firmware is rebuilt with the intended Teensy framework/tools **1.62** and GCC **15.2.1**. Correcting the `platform_packages` key restores the explicitly selected package versions; the published 7.4.2 binary used framework 1.60 and GCC 11.3.1 because the malformed key was ignored.
- Sound Edit controls introduced in 7.4.2 remain unchanged: STEP switches TO/SLICE, TO extends the endpoint within cache capacity without moving A, VALUE resets selected parameters, and menu scrolling retains preceding commands where space permits.
- Patch, Sound, MIDI Loop and FRAM storage formats are unchanged.
- README and the Markdown/PDF User Guide now identify firmware 7.4.3. Only the current release firmware is retained in the repository file tree; earlier builds remain available through release history.

## Validation

- PlatformIO `teensy41` release build succeeded with framework/tools 1.62 and GCC 15.2.1 on 29 November 2026.
- RAM1 free for local variables: 26,496 bytes; RAM2 free for malloc/new: 155,456 bytes.
- The linker still reports a LOAD segment with RWX permissions; compilation completed without errors.
- The 42-page PDF guide was regenerated and its updated cover and firmware instructions visually checked.

Hardware operation, listening and timing checks remain separate from compilation results.

## Download

Use [Lilla_v7_4_3.hex](https://github.com/SandroGrassia/Lilla_Audio_Sampler/releases/download/v7.4.3/Lilla_v7_4_3.hex). See the [User Guide](../User%20Guide.md) or its [PDF edition](../User%20Guide.pdf) for upload instructions.
