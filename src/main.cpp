/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

// **********************************************************
// **************       VERSIONE LILLA         **************
// **********************************************************
/*
    PCB: LILLA_2026_R2 - august 2026

    Hardware
    - Teensy 4.1 (ARM Cortex-M7; 1MB RAM; 8MB Flash memory; external FRAM: 128KB)
    - Audio Adaptor Rev.D
    - display: SPI ILI9341 240x320
    - n.1 Mic amplifier (AD828A) module
    - n.1 SPI Flash memory chip 64MB (W25Q512JVFIM)
    - n.2 QSPI PSRAM chips 16MB (IS66WVS16M8FBLL-104NLI) tot: 32MB
    - n.2 FRAM chips 64Kbyte tot: 128KByte
    - n.5 Shift registers chips (MCP23S17)

    Microcontrolleer
    RAM1 (fast): 512KB (16 blocks x 32KB)
    RAM2 (4 times slower): 512KB

    Compiler options
    - clock: 600MHz
    - Option "Fastest"

    I/O
    - USB
    - MIDI in
    - MIDI out
    - LINE in
    - LINE out
    - PHONES MONITOR out
    - PHONES MAIN out
    - GATE in
    - GATE out
*/

// *************************************************************
// ****************         LIBRARIES          *****************
// *************************************************************

#include <Arduino.h>
#include <util/atomic.h>
#include <type_traits>
#include <strings.h>
#include <spi_interrupt.h>
#include "CaptureSources.h"
#include "Mp3Import.h"
#include "UserAudioImport.h"
#include "WavImport.h"
#include "SdStorage.h"
#include "SdSoundSource.h"

#if defined(LILLA_READ_BENCHMARK)
#include "ReadBenchmark.h"
#endif

#include <control_sgtl5000.h>
#include <filter_biquad.h>
#include <input_i2s.h>
#include <mixer.h>
#include <output_i2s.h>
#include <analyze_fft1024.h>
#include <SD.h>
#include <SerialFlash.h>
#include <utility/dspinst.h>
#include <MIDI.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <ILI9341_t3n.h>
#include <array>
#include <new>
#include "output_noiseshaped_pwm.h"
#include "Gate.h"
#include "MidiReader.h"
#include "MidiOut.h"
#include "config.h"
#include "Functions.h"
#include "UserInterface.h"
#include "ShiftRegisters.h"
#include "Encoders.h"
#include "Pushbuttons.h"
#include "Switches.h"
#include "SharedElements.h"
#include "SharedPerformance.h"
#include "SharedSound.h"
#include "SharedVCF.h"
#include "SharedSampler.h"
#include "SharedLiveSampler.h"
#include "SharedLoop.h"
#include "SharedDelay.h"
#include "SharedVFS.h"
#include "SharedMixer.h"
#include "SharedMM.h"
#include "InfoMaster.h"
#include "PlayersManager.h"
#include "PlayersStatistics.h"
#include "AudioPlayer.h"
#include "AudioADSR.h"
#include "AudioVCF.h"
#include "NoclickCrossmix.h"
#include "WaveSine.h"
#include "WaveVibrato.h"
#include "WavetableManager.h"
#include "AudioTables.h"
#include "FilterBiquadManager.h"
#include "LillaClock.h"
#include "PerformanceLedSet.h"
#include "DelayManager.h"
#include "StereoDelay.h"
#include "StereoGain.h"
#include "AudioGain.h"
#include "Router_16x3.h"
#include "Mixer_2x1.h"
#include "AmpliOutMuteIn.h"
#include "AudioPeakDetector.h"
#include "StereoSampler.h"
#include "StereoLiveSampler.h"
#include "LillaCompressor.h"
#include "LoopLedSet.h"
#include "LoopMetronomo.h"
#include "CacheCycleFinalizer.h"
#include "AutoTuneInput.h"
#include "ArchivingManager.h"
#include "LillaFRAM_2x512.h"
#include "GraphicElements.h"
#include "DisplayPrimitives.h"
#include "DisplayCommon.h"
#include "DisplaySetup.h"
#include "DisplayControlChange.h"
#include "DisplayStorage.h"
#include "DisplayDiagnostics.h"
#include "DisplayStartup.h"
#include "DisplayPerformance.h"
#include "DisplaySound.h"
#include "DisplayVCF.h"
#include "DisplayMixer.h"
#include "DisplayDelay.h"
#include "DisplayLiveSampler.h"
#include "DisplaySampler.h"
#include "GlobalDisplaySampler.h"
#include "DisplayMidiLoop.h"
#include "GlobalDisplayMidiLoop.h"
#include "PointerPerformance.h"
#include "PointerSound.h"
#include "PointerControlChange.h"
#include "PointerVCF.h"
#include "PointerMixer.h"
#include "PointerDelay.h"
#include "PointerLiveSampler.h"
#include "PointerSampler.h"
#include "PointerMidiLoop.h"
#include "PatchCacheManager.h"

// *************************************************************
// ****************   AUDIOSTREAM OBJECTS      *****************
// *************************************************************

// Attenzione: la funzione update() e' chiamata nell'ordine in cui vengono dichiarati gli oggetti Audiostream
LillaClock Trigger;                                                   // Schedule MIDI and player work at audio-block boundaries.
AudioPlayer Player[PLAYERS];                                          // Audio voices that process and output the active Sounds.
Router_16x3 Router_L;                                                 // Route left voice outputs to delay, main and pre-listen buses.
Router_16x3 Router_R;                                                 // Route right voice outputs to delay, main and pre-listen buses.
CacheCycleFinalizer CacheCycle_finalizer;                             // Finalize cache-cycle work after the players have run.
AudioInputI2S InputDevice;                                            // Receive stereo audio from the I2S input.
StereoGain LINE_IN_amplifier;                                         // Apply stereo input gain before recording and monitoring.
AudioPeakDetector PeakTracking_L;                                     // Measure the left input peak for the recording display.
AudioPeakDetector PeakTracking_R;                                     // Measure the right input peak for the recording display.
LillaCompressor LS_Compressor(LillaCompressor::Profile::LiveSampler); // Compress the stereo sources feeding the Live Sampler.
StereoLiveSampler LiveSampler;                                        // Record incoming stereo audio into the live PSRAM buffer.
AutoTuneInput AutoTune_input;                                         // Create an audio source with no input queues.
AudioAnalyzeFFT1024 AutoTune_fft;                                     // Analyze 1024-sample windows for automatic pitch detection.

ArchivingManager Archive;             // Read and write persistent configuration and recording metadata.
StereoSampler DirectSampler(Archive); // Record input audio into Flash packets using the archive manager.

// Build the stereo delay feedback paths and their shared compressor.
AudioFilterBiquad D_lpf_L;                                     // Both feedback branches run before the linked stereo compressor.
AudioGain D_gain_L_feedback;                                   // Set the left delay feedback gain.
AudioFilterBiquad D_lpf_R;                                     // Low-pass filter the right delay feedback branch.
AudioGain D_gain_R_n;                                          // Set the right delay feedback gain.
LillaCompressor D_Compressor(LillaCompressor::Profile::Delay); // Apply linked stereo compression to delay inputs and feedback.
StereoDelay Delay_L;                                           // Process the left delay channel.
StereoDelay Delay_R;                                           // Process the right delay channel.

// Mix playback and monitoring into the main and pre-listen outputs.
WaveSine Tone_generator;            // Generate the reference tuning tone.
AudioMixer4 mixer_L;                // Mix left delay, direct voice and tuning-tone signals.
AudioMixer4 mixer_R;                // Mix right delay, direct voice and tuning-tone signals.
AudioFilterBiquad biquad_L;         // Filter the left mixed output.
AudioFilterBiquad biquad_R;         // Filter the right mixed output.
AmpliOutMuteIn MAIN_mixer_out_L;    // Combine left playback and input monitoring for the main output.
AmpliOutMuteIn MAIN_mixer_out_R;    // Combine right playback and input monitoring for the main output.
AmpliOutMuteIn PWM_mixer_out_L;     // Combine left pre-listen playback and input monitoring.
AmpliOutMuteIn PWM_mixer_out_R;     // Combine right pre-listen playback and input monitoring.
AudioOutputNoiseShapedPWM PWM_L(3); // Drive the left pre-listen PWM output on pin 3.
AudioOutputNoiseShapedPWM PWM_R(4); // Drive the right pre-listen PWM output on pin 4.
AudioOutputI2S audio_out;           // Send the main stereo signal to the I2S output.

// Connect the left output of every voice to the left routing bus.
AudioConnection patchCord1(Player[0], 0, Router_L, 0);
AudioConnection patchCord2(Player[1], 0, Router_L, 1);
AudioConnection patchCord3(Player[2], 0, Router_L, 2);
AudioConnection patchCord4(Player[3], 0, Router_L, 3);
AudioConnection patchCord5(Player[4], 0, Router_L, 4);
AudioConnection patchCord6(Player[5], 0, Router_L, 5);
AudioConnection patchCord7(Player[6], 0, Router_L, 6);
AudioConnection patchCord8(Player[7], 0, Router_L, 7);
AudioConnection patchCord9(Player[8], 0, Router_L, 8);
AudioConnection patchCord10(Player[9], 0, Router_L, 9);
AudioConnection patchCord11(Player[10], 0, Router_L, 10);
AudioConnection patchCord12(Player[11], 0, Router_L, 11);
AudioConnection patchCord13(Player[12], 0, Router_L, 12);
AudioConnection patchCord14(Player[13], 0, Router_L, 13);
AudioConnection patchCord15(Player[14], 0, Router_L, 14);
AudioConnection patchCord16(Player[15], 0, Router_L, 15);

// Connect the right output of every voice to the right routing bus.
AudioConnection patchCord17(Player[0], 1, Router_R, 0);
AudioConnection patchCord18(Player[1], 1, Router_R, 1);
AudioConnection patchCord19(Player[2], 1, Router_R, 2);
AudioConnection patchCord20(Player[3], 1, Router_R, 3);
AudioConnection patchCord21(Player[4], 1, Router_R, 4);
AudioConnection patchCord22(Player[5], 1, Router_R, 5);
AudioConnection patchCord23(Player[6], 1, Router_R, 6);
AudioConnection patchCord24(Player[7], 1, Router_R, 7);
AudioConnection patchCord25(Player[8], 1, Router_R, 8);
AudioConnection patchCord26(Player[9], 1, Router_R, 9);
AudioConnection patchCord27(Player[10], 1, Router_R, 10);
AudioConnection patchCord28(Player[11], 1, Router_R, 11);
AudioConnection patchCord29(Player[12], 1, Router_R, 12);
AudioConnection patchCord30(Player[13], 1, Router_R, 13);
AudioConnection patchCord31(Player[14], 1, Router_R, 14);
AudioConnection patchCord32(Player[15], 1, Router_R, 15);

// Connect the left delay, dry signal and feedback loop.
AudioConnection patchCord33(Router_L, 0, D_Compressor, 0);
AudioConnection patchCord34(D_Compressor, 0, Delay_L, 0);
AudioConnection patchCord35(D_Compressor, 0, mixer_L, 0);
AudioConnection patchCord36(Delay_L, 0, D_lpf_L, 0);
AudioConnection delayLpfCordL(D_lpf_L, 0, D_gain_L_feedback, 0);
AudioConnection patchCord37(D_gain_L_feedback, 0, D_Compressor, 2);
AudioConnection patchCord38(Router_L, 0, Delay_L, 1);

// Connect the right delay, dry signal and feedback loop.
AudioConnection patchCord39(Router_R, 0, D_Compressor, 1);
AudioConnection patchCord40(D_Compressor, 1, Delay_R, 0);
AudioConnection patchCord41(D_Compressor, 1, mixer_R, 0);
AudioConnection patchCord42(Delay_R, 0, D_lpf_R, 0);
AudioConnection delayLpfCordR(D_lpf_R, 0, D_gain_R_n, 0);
AudioConnection patchCord43(D_gain_R_n, 0, D_Compressor, 3);
AudioConnection patchCord44(Router_R, 0, Delay_R, 1);

AudioConnection patchCord45(Router_L, 1, mixer_L, 1);
AudioConnection patchCord46(Tone_generator, 0, mixer_L, 2);

AudioConnection patchCord47(Router_R, 1, mixer_R, 1);
AudioConnection patchCord48(Tone_generator, 0, mixer_R, 2);

AudioConnection patchCord49(mixer_L, 0, biquad_L, 0);
AudioConnection patchCord50(mixer_R, 0, biquad_R, 0);

AudioConnection patchCord51(biquad_L, 0, MAIN_mixer_out_L, 0);
AudioConnection patchCord52(biquad_R, 0, MAIN_mixer_out_R, 0);

AudioConnection patchCord53(biquad_L, 0, LS_Compressor, 2);
AudioConnection patchCord54(biquad_R, 0, LS_Compressor, 3);

AudioConnection patchCord55(InputDevice, 0, LINE_IN_amplifier, 0);
AudioConnection patchCord56(InputDevice, 1, LINE_IN_amplifier, 1);

// Feed input metering and main-output monitoring from the amplified line input.
AudioConnection patchCord57(LINE_IN_amplifier, 0, PeakTracking_L, 0);
AudioConnection patchCord58(LINE_IN_amplifier, 1, PeakTracking_R, 0);
AudioConnection patchCord59(LINE_IN_amplifier, 0, MAIN_mixer_out_L, 1);
AudioConnection patchCord60(LINE_IN_amplifier, 1, MAIN_mixer_out_R, 1);

AudioConnection patchCord61(MAIN_mixer_out_L, 0, audio_out, 0);
AudioConnection patchCord62(MAIN_mixer_out_R, 0, audio_out, 1);

AudioConnection patchCord63(Router_L, 2, PWM_mixer_out_L, 0);
AudioConnection patchCord64(Router_R, 2, PWM_mixer_out_R, 0);

AudioConnection patchCord65(LINE_IN_amplifier, 0, PWM_mixer_out_L, 1);
AudioConnection patchCord66(LINE_IN_amplifier, 1, PWM_mixer_out_R, 1);

AudioConnection patchCord67(LINE_IN_amplifier, 0, LS_Compressor, 0);
AudioConnection patchCord68(LINE_IN_amplifier, 1, LS_Compressor, 1);

AudioConnection patchCord69(LS_Compressor, 0, LiveSampler, 0);
AudioConnection patchCord70(LS_Compressor, 1, LiveSampler, 1);

AudioConnection patchCord71(LINE_IN_amplifier, 0, DirectSampler, 0);
AudioConnection patchCord72(LINE_IN_amplifier, 1, DirectSampler, 1);

// Connect pre-listen outputs and the automatic tuning analysis input.
AudioConnection patchCord73(PWM_mixer_out_L, 0, PWM_L, 0);
AudioConnection patchCord74(PWM_mixer_out_R, 0, PWM_R, 0);
AudioConnection autoTuneCord(AutoTune_input, 0, AutoTune_fft, 0);

AudioControlSGTL5000 Audio_shield; // Configure the SGTL5000 audio codec.

// *************************************************************
// ***************   NON AUDIOSTREAM OBJECTS   *****************
// *************************************************************

// 16-bit ('565') color settings http://www.barth-dev.de/online/rgb565-color-picker/ and https://ee-programming-notepad.blogspot.com/2016/10/16-bit-color-generator-picker.html
ILI9341_t3n tft(SPI1_DISPLAY_CS, SPI1_DC, SPI1_RST, SPI1_MOSI, SPI1_SCLK, 255); // Write-only display on SPI1; MISO 39 is reserved for the MCP23S17 devices.
GFXcanvas16 canvas = GFXcanvas16(WAVEBOARD_WIDTH, WAVEBOARD_HEIGHT);            // RGB565 off-screen waveform canvas; uses two bytes per pixel.

// Create the source-information and MIDI services shared by the operating modes.
InfoMaster Info;                                     // Provide sample counts and waveform data for audio sources.
WaveVibrato Vibrato;                                 // Generate the shared MIDI vibrato waveform.
float *Vibrato_array_pointer;                        // Pointer to the shared vibrato waveform samples.
uint8_t *Vibrato_array_last_element;                 // Pointer to the shared vibrato waveform position indicator.
DMAMEM AudioTables Audio_tables;                     // Store and manage wavetable and click-suppression tables in RAM2.
MIDI_CREATE_INSTANCE(HardwareSerial, Serial1, MIDI); // Create the hardware MIDI interface on Serial1.

// Create filter, voice-statistics and Flash-inventory services.
FilterBiquadManager Filter_Biquad_Manager; // Manage biquad filter configuration.
PlayersStatistics Players_statistics;      // Track active voices and their instrument and loop-track assignments.
FlashFileRegisterParser File_scanner;      // Scan Flash files and cache their metadata.

// Create the renderers for the operating pages and settings dialogs.
DisplayCommon Display_Common;               // Render shared UI elements.
DisplaySetup Display_Setup;                 // Render system settings.
DisplayControlChange Display_ControlChange; // Render MIDI Control Change assignments.
DisplayStorage Display_Storage;             // Render storage operations, progress and recovery dialogs.
DisplayDiagnostics Display_Diagnostics;     // Render hardware and controller diagnostic pages.
DisplayStartup Display_Startup;             // Render the startup logo and cover animation.
bool Startup_initial_cover_shown = false;   // Avoid repeating the cover when first-start setup finishes.
DisplayPerformance Display_Performance;     // Render the Performance page.
DisplaySound Display_Sound;                 // Render the Sound editing page.
DisplayVCF Display_VCF;                     // Render the instrument filter page.
DisplayMixer Display_Mixer;                 // Render the Mixer page.
DisplayDelay Display_Delay;                 // Render the Delay settings page.
DisplayLiveSampler Display_LiveSampler;     // Render the Live Sampler page and its notifications.
DisplaySampler Display_Sampler;             // Render the Direct Sampler page.
DisplayMidiLoop Display_MidiLoop;           // Render the MIDI Loop page and its notifications.

// Bind status LEDs and audio-control objects to their owners.
LoopLedSet Loop_led_set;                                                                              // Manage MIDI Loop track LEDs.
PerformanceLedSet Performance_led_set;                                                                // Manage instrument LEDs on Performance-related pages.
LoopMetronomo LOOP_metronomo(Display_MidiLoop);                                                       // Drive the MIDI Loop metronome and its display feedback.
PatchCacheManager PatchCache_Manager;                                                                 // Allocate and load PSRAM caches for patch audio sources.
PlayersManager Players_Manager(&Player[0], &Router_L, &Router_R, &Audio_tables, &PatchCache_Manager); // Allocate voices and publish their presets, routing and cache sources.
MidiReader Midi_reader(LOOP_metronomo);                                                               // Process incoming MIDI and coordinate it with loop playback.
DelayManager Delay_manager;                                                                           // Own and publish delay parameter changes.
AudioADSR ADSR[PLAYERS];                                                                              // Per-voice amplitude envelope generators.

// Midi out
MidiOut Midi_out; // Transmit outgoing MIDI messages.

// Gate
GateIn Gate_in;   // Read the external gate input.
GateOut Gate_out; // Drive the external gate output.

// Encoders
Encoders Encoders_manager; // Track encoder rotation events.

// Pushbuttons
Pushbuttons Pushbuttons_manager; // Track pushbutton states and press events.

// Switches
Switches Switches_manager; // Track hardware selector states and changes.

// Shift register chips
ShiftRegisters Shifters_manager(Encoders_manager, Pushbuttons_manager, Switches_manager); // Read the shared control hardware and update encoders, buttons and switches.

// FRAM
LillaFRAM_2x512 LillaFram; // Access the two FRAM devices used for persistent data.

// Pointers
PointerControlChange Pointer_ControlChange(Display_ControlChange); // Manage selection on the Control Change page.
PointerPerformance Pointer_Performance;                            // Manage selection and navigation on the Performance page.
PointerSound Pointer_Sound;                                        // Manage selection and navigation on the Sound page.
PointerVCF Pointer_VCF;                                            // Manage selection and navigation on the filter page.
PointerMixer Pointer_Mixer;                                        // Manage selection and navigation on the Mixer page.
PointerDelay Pointer_Delay;                                        // Manage selection and navigation on the Delay page.
PointerLiveSampler Pointer_LiveSampler;                            // Manage selection and navigation on the Live Sampler page.
PointerSampler Pointer_Sampler;                                    // Manage selection and navigation on the Direct Sampler page.
PointerMidiLoop Pointer_MidiLoop;                                  // Manage selection and navigation on the MIDI Loop page.

// *************************************************************
// ****************    VARIABLES AND ARRAYS     ****************
// *************************************************************

#define AudioNoInterrupts() (NVIC_DISABLE_IRQ(IRQ_SOFTWARE))
#define AudioInterrupts() (NVIC_ENABLE_IRQ(IRQ_SOFTWARE))

// >>>>>>>>>>>>>>>>>>>>>>> Polyphony/Max Pitch
int first_octave_cache; // Previous first-octave setting, used to detect changes that need saving.

// >>>>>>>>>>>>>>>>>>>>>>> Audio files
uint32_t samples_in_file; // Sample count of the audio source currently being edited.

// >>>>>>>>>>>>>>>>>>>>>>> Downsampling and resolution
int resolution_cache;    // Resolution setting saved before temporarily resetting the effect.
int downsampling_cache;  // Downsampling setting saved before temporarily resetting the effect.
bool resolution_reset;   // Whether the resolution effect is temporarily reset.
bool downsampling_reset; // Whether the downsampling effect is temporarily reset.

// >>>>>>>>>>>>>>>>>>>>>>> Tools or Modes
bool TOOLS_pushbutton; // Track activation of the Tools control.

// >>>>>>>>>>>>>>>>>>>>>>>  PERFORMANCE
// Menu
int P_menu_max;                    // Upper navigation bound for the available Performance menu entries.
void P_Select_menu_elements(void); // Enable Performance menu entries according to the current patch state.

// Pointer
P_field_description_struct P_pointer; // Current Performance menu or instrument-field selection.

// Patch
Patch_struct Patch_cache_P;                          // Reference patch metadata used to detect edits and restore discarded changes.
uint8_t Patch_id_old;                                // Performance patch to restore when leaving a temporary operating mode.
bool patch_original;                                 // Whether the current patch still matches its reference metadata.
bool patch_original_0;                               // Previous patch comparison result, used to detect menu changes.
uint8_t patches_number;                              // Number of patch slots currently in use.
int S_Get_Patch_id_free(void);                       // Return an unused patch slot, or -1 if all slots are occupied.
FLASHMEM void P_Delete_all_Patches_and_Sounds(void); // Delete all patch and Sound metadata.
void P_Read_all_Patches(void);                       // Load patch metadata from FRAM.
void P_Update_Patches_number(void);                  // Recount the patch slots currently in use.
uint8_t P_Get_first_Patch_id_existing(void);         // Find the first patch slot in use.
uint8_t P_Get_next_Patch_id_existing(void);          // Find the next existing patch relative to the current selection.
uint8_t P_Get_previous_Patch_id_existing(void);      // Find the previous existing patch relative to the current selection.
FLASHMEM int P_Ask_if_change_Patch(void);            // Show the patch-change dialog and return the selected action.
FLASHMEM bool P_Ask_if_delete_this_Patch(void);      // Ask whether to delete the current patch; return true if confirmed.
bool P_Verify_is_Patch_original(const int patch_id); // Compare a patch and its used instruments with the reference metadata.
struct PatchEditSnapshot
{
    const int patch_id = Patch_id; // Patch whose editable state is captured by this snapshot.
    Patch_struct patch;            // Saved patch metadata for rollback.
    struct SavedSound
    {
        int sound_id;       // Identifier of the Sound stored in this snapshot entry.
        Sound_struct value; // Saved Sound metadata for rollback.
    };

    // Teensy 4.1 allocates the heap in RAM2; only this small owner lives on the stack.
    SavedSound *sounds = nullptr;                                     // Owned array of captured Sound entries in RAM2.
    size_t count = 0;                                                 // Number of Sound entries already captured.
    size_t capacity = 0;                                              // Number of entries allocated in the snapshot array.
    bool valid = true;                                                // Whether all snapshot allocations and captures succeeded.
    PatchEditSnapshot(const PatchEditSnapshot &) = delete;            // Prevent copying ownership of the captured Sound array.
    PatchEditSnapshot &operator=(const PatchEditSnapshot &) = delete; // Prevent assigning ownership of the captured Sound array.
    PatchEditSnapshot(void);                                          // Capture the editable model while preserving the caller's audio IRQ state.
    ~PatchEditSnapshot(void);                                         // Release the owned snapshot storage.
    bool Capture_sound(int sound_id);                                 // Save one Sound once; return false if snapshot storage cannot be allocated.
    const Sound_struct *Find_sound(int sound_id) const;               // Find captured Sound metadata, or return null if it was not captured.
    void Restore(void) const;                                         // Restore the model and note maps after a failed preparation; published presets remain unchanged.
};

// >>>>>>>>>>>>>>>>>>>>>>>  INSTRUMENT EDIT
uint8_t Instrument_id; // Instrument currently selected for editing.

// Variables
uint8_t midi_channel_change; // Working MIDI-channel value during instrument editing.
uint8_t from_key_change;     // Working lower key limit during instrument editing.
uint8_t to_key_change;       // Working upper key limit during instrument editing.
uint8_t patch_change;        // Working patch selection during navigation.

// Functions
void Update_instruments_leds(void);                                                              // Refresh instrument LEDs for the current operating mode.
void P_Update_line_of_all_instruments(void);                                                     // Recalculate the display row assigned to each instrument.
bool P_Verify_if_Instrument_original(const int patch_id, const int instrument_id);               // Compare one instrument and its Sound with the reference metadata.
void P_Macro_Instrument_editing(const int patch_id, const int instrument_id, const int element); // Apply an instrument edit and publish the related playback changes.
void P_Update_all_maps_Instrument_for_notes(void);                                               // Rebuild the mapping from MIDI channel and note to patch instruments.
void P_Reset_all_maps_Instrument_for_notes(void);                                                // Clear all instrument mappings for MIDI channels and notes.
void P_Reset_map_Instrument_for_notes(const int instrument_id);                                  // Clear one instrument's note mappings before rebuilding its range.
void P_Delete_one_map_Instrument_for_notes(const int instrument_id);                             // Remove one instrument from the MIDI channel and note mappings.

// >>>>>>>>>>>>>>>>>>>>>>>  INSTRUMENT VCF
void Macro_VCF_filter_on_none(void);  // Toggle the selected instrument's filter, updating both Live Sampler channels when needed.
void Macro_VCF_modulation_none(void); // Disable filter modulation, updating both Live Sampler channels when needed.

// >>>>>>>>>>>>>>>>>>>>>>>  SOUND_EDIT
// Menu
int S_menu_max;                             // Upper navigation bound for the available Sound menu entries.
FLASHMEM void S_Select_menu_elements(void); // Enable Sound menu entries according to the selected Sound and editing state.

// Variables
DMAMEM Sound_struct S_Sound_cache_P[SOUNDS_MAX]; // Reference metadata in RAM2.

// Keep the selected Sound and its trimming limits available to the editor.
uint16_t Sound_id;               // Sound currently selected for editing.
bool S_sound_original = true;    // Whether the selected Sound matches its reference metadata.
uint32_t S_trim_step;            // Number of samples moved by one trimming step.
int S_slicing_window;            // Selected waveform slicing window.
constexpr int MIN_SNIPPET = 100; // Minimum playback snippet length in samples.

// Pointer
S_field_description_struct S_pointer; // Current Sound menu or parameter selection.

// Functions
void S_Map_one_Instrument_for_all_notes(const int instrument_id);                                                                                                       // Map the selected instrument across the note range for Sound editing.
void S_Drop_Instrument(const int instrument_id);                                                                                                                        // Drop an instrument and release its cache pin while preserving playing tails.                                                                                                                                               // Forward declaration of the state snapshot used for reversible patch edits.
bool S_Clone_Instrument(const int instrument_id, int &new_instrument, PatchEditSnapshot &snapshot);                                                                     // Insert a clone below the selected instrument; use the snapshot to preserve edit state.
bool S_Verify_is_Sound_original(int sound_id);                                                                                                                          // Compare a Sound with its reference metadata.
FLASHMEM const char *S_Auto_tune_pitch(int sound_id);                                                                                                                   // Tune the selected loop; return null on success or the reason it could not be tuned.
void S_Refresh_source_limits(bool force);                                                                                                                               // Refresh Sound pitch/polyphony limits every 20 ms; force the first redraw when entering the page.
void S_Copy_all_Sound_to_Sound_cache_P(void);                                                                                                                           // Save current Sound metadata as the reference for editing and discard.
bool S_Pull_all_Sound_from_Sound_cache_P(PatchEditSnapshot *snapshot = nullptr);                                                                                        // Restore Sound metadata from the reference, optionally using an edit snapshot.
uint16_t S_Get_sounds_free(void);                                                                                                                                       // Count unused Sound slots.
bool S_Read_all_Sounds(PatchEditSnapshot *snapshot = nullptr);                                                                                                          // Load Sound metadata from FRAM, optionally preserving an edit snapshot.
FLASHMEM bool S_Save_all_Sounds_changed(void);                                                                                                                          // Save modified Sound metadata to FRAM; report whether the operation succeeded.
int S_Get_sound_free(void);                                                                                                                                             // Return an unused Sound slot, or -1 when none is available.
uint32_t S_Calc_trim_step(int value);                                                                                                                                   // Calculate the sample increment for the selected trimming speed.
uint8_t S_Get_midi_channel_from_Sound(int sound_id);                                                                                                                    // Decode the MIDI channel stored in a Sound's packed metadata.
void S_Set_midi_channel_for_Sound(int sound_id, int midi_channel);                                                                                                      // Update the MIDI channel bits in a Sound's packed metadata.
void S_Set_Sound_SOLO_OFF(void);                                                                                                                                        // Disable Sound solo mode and restore normal instrument note routing.
FLASHMEM bool P_Prepare_audio_tables(int patch_id, float patch_volume, Preset_struct (&presets)[INSTRUMENTS], uint16_t &tables_mask, bool allow_retiring_fade = false); // Main only. Preserve the audio IRQ state; activate or cancel a successfully prepared bank. Retiring-bank fading requires global interrupts to be enabled by the caller.

// >>>>>>>>>>>>>>>>>>>>>>> AudioTables (Wavetable e NoClickCrossmix)
// AudioTables publication is coordinated here, outside the audio objects.
uint16_t S_Calc_Noclick_max(bool use_Wavetable);                      // Return the maximum click-suppression setting for the current source type.
bool S_Fill_tables(uint8_t instrument_id);                            // Prepare a Sound edit from the model and publish matching presets with audio interrupts disabled.
bool S_Fill_all_tables(void);                                         // Prepare all used instruments from the model with audio interrupts disabled.
bool S_Rebuild_audio_tables(uint8_t edited_instrument = INSTRUMENTS); // Publish a complete table bank while preserving previous presets if preparation fails.
bool P_Quiesce_audio_players(void);                                   // Stop control callbacks and drain players before replacing file or patch metadata.
void P_Service_patch_cache(void);                                     // Copy one bounded chunk between audio updates and publish only completed files.
void P_Invalidate_file_cache(int file_id);                            // Invalidate replaced audio while retaining buffers still referenced by players.
void P_Invalidate_recording_cache(int recording_id);                  // Retire both cached channels before recording data is deleted or replaced.
bool audio_tables_error_pending = false;                              // Defer an audio-table preparation failure notification to the UI.

bool S_Fill_tables(uint8_t instrument_id); // Prepare a Sound edit from the model and publish matching presets with audio interrupts disabled.
bool S_Fill_all_tables(void);              // Prepare all used instruments from the model with audio interrupts disabled.
bool S_Rebuild_audio_tables(uint8_t);      // Publish a complete table bank while preserving previous presets if preparation fails.

// >>>>>>>>>>>>>>>>>>>>>>> FILE COPY TO PSRAM
EXTMEM int16_t patch_cache_array[PATCH_CACHE_ARRAY_COUNT][PATCH_CACHE_ARRAY_SAMPLES]; // PSRAM backing arrays for the patch audio caches.

// >>>>>>>>>>>>>>>>>>>>>>> SETTINGS
int8_t SET_menu;                                // Current Setup menu selection.
void Calc_pitch_from_note(const int &key_step); // Recalculate the note pitch multipliers for the selected keyboard scale.
uint8_t Line_in_gain = 8;                       // Shared hardware input gain; displayed as 1..16.
uint8_t Line_out_level;                         // Hardware line-output level setting.

// functions
FLASHMEM void SET_Prepare_user_audio(void);                                                           // Suspend playback, import user audio and restore the previous audio/MIDI state.
FLASHMEM bool SET_Copy_audio_files_from_SD_to_Flash(bool &flash_changed, bool confirm_import = true); // Import audio files from SD and report whether Flash contents changed.
FLASHMEM float SET_eraseBytesPerSecond(const unsigned char *id);                                      // Estimate the Flash erase rate from the chip identification bytes.
FLASHMEM void SET_Ask_if_IMPORT_EXPORT_setup(bool exporting = false);                                 // Present the setup import/export choices and handle the selected operation.
FLASHMEM void SET_Ask_if_FACTORY_RESET(void);                                                         // Request confirmation before restoring factory settings.

// CC Control Change
uint8_t CC_Sound_gain_cache[INSTRUMENTS]; // Cached per-instrument Sound gains used by the Control Change page.
uint8_t CC_lowpass_filter_cache;          // Cached low-pass filter control value.
int CC_number;                            // Selected MIDI Control Change number.

// functions
FLASHMEM byte CC_Save_settings(void);       // Persist Control Change settings and return the FRAM status code.
FLASHMEM byte CC_Read_all_Sound_gain(void); // Load instrument Sound gains for the Control Change page and return the FRAM status.

// >>>>>>>>>>>>>>>>>>>>>>> DELAY
EXTMEM int16_t DELAY_fifo_L[DELAY_CACHE_CHANNEL_SAMPLES]; // PSRAM circular storage for the left delay channel.
EXTMEM int16_t DELAY_fifo_R[DELAY_CACHE_CHANNEL_SAMPLES]; // PSRAM circular storage for the right delay channel.

// pointer
DELAY_element_name DELAY_local_pointer; // Current Delay menu or parameter selection.

bool D_save_error_pending = false; // Show a failed delay save after the destination page has been drawn.
FLASHMEM void D_Save_current_delay(void); // Attempt persistence without blocking navigation.
void D_Show_save_error(void); // Consume a pending error on the next UI pass.
void D_Set_value(int item, int value); // Publish one UI request through the same parameter owner used by patch changes.
bool D_Read_value(int item);           // Read a delay parameter edit into a local value and publish it through the parameter owner.

// >>>>>>>>>>>>>>>>>>>>>>> DIRECT_SAMPLING
// menu
DS_pointer_struct DS_local_pointer; // Current Direct Sampler menu or parameter selection.

// variables
const int myInput = AUDIO_INPUT_LINEIN; // Audio shield input selection: line input rather than microphone input.
int DS_export;                          // Direct Sampler export mode, selecting mono or stereo output.

// Track the Direct Sampler workflow and recording-capacity limits.
enum DS_state_name
{
    DS_waiting_state,
    DS_pause_state,
    DS_recording_state,
    DS_convert_state,
    DS_export_SD_state
};
DS_state_name DS_state;                      // Current Direct Sampler state: waiting, paused, recording, converting or exporting.
elapsedMillis DS_recording_time;             // Elapsed recording duration in milliseconds.
elapsedMillis DS_recording_time_update;      // Timer used to throttle recording-time display updates.
int DS_recording_change;                     // Working recording selection during Direct Sampler navigation.
static bool DS_recording_slots_full = false; // Updated whenever the Sampler menu is recalculated.

// >>>>>>>>>>>>>>>>>>>>>>> PACKETS
int DS_VFS_packets = 0;  // Number of Flash packets reserved for Direct Sampling.
int DS_First_packet = 0; // First packet in the Direct Sampling Flash area.
int DS_Last_packet = 0;  // Last packet in the Direct Sampling Flash area.

// functions
bool DS_setup_DIRECT_SAMPLING_Patch_and_Preset(void);              // Prepare the Direct Sampler model and tables with audio interrupts disabled.
FLASHMEM bool DS_export_wav_to_SD(void);                           // Export the selected Direct Sampler recording to one mono or stereo PCM WAV on SD.
void DS_ask_if_EXIT_from_DS(void);                                 // Ask whether to stop recording and leave Direct Sampler; store the choice in action.
bool DS_back_to_first_DS_Recording(void);                          // Prepare the first remaining recording before restoring the Direct Sampler page.
FLASHMEM bool DS_convert_file_L(int file_L_RAW);                   // Export the trimmed left recording channel to RAW.
FLASHMEM bool DS_convert_file_R(int file_R_RAW);                   // Export the trimmed right recording channel to RAW.
FLASHMEM void DS_seed_all_Recordings(void);                        // Initialize empty recording metadata and save it to FRAM.
FLASHMEM void DS_update_recordings(void);                          // Recount valid Direct Sampler recordings.
FLASHMEM byte DS_read_all_Recordings(void);                        // Load all recording metadata and stop at the first FRAM error.
FLASHMEM byte DS_read_Recording(int value);                        // Load one recording and derive its byte count and duration; return the FRAM status.
float DS_get_Recording_seconds(int value);                         // Calculate a recording's duration in seconds from its sample count.
int DS_find_Recording_free(void);                                  // Return a recording slot with no allocated packets, or -1 if none exists.
int DS_get_next_Recording(int value);                              // Find the next valid recording, retaining the supplied selection if none follows.
int DS_get_last_Recording(void);                                   // Return the last valid recording, or -1 when none exists.
int DS_get_previous_Recording(int value);                          // Find the previous valid recording relative to the supplied selection.
void DS_define_menu(void);                                         // Enable Direct Sampler menu entries for the current recording state.
FLASHMEM void DS_set_DS_Sampling_Patch(void);                      // Configure the temporary patch and Sounds used to play Direct Sampler recordings.
int DS_get_samples_in_Recording(int value);                        // Return the sample count for a Direct Sampler recording.
FLASHMEM bool DS_convert_channel_to_raw(int file_id, int channel); // Export one trimmed recording channel to the requested RAW file ID.
static Sound_struct DS_sound_before_edit[2];                       // Original channel metadata used to propagate stereo parameter edits.
FLASHMEM bool DS_load_recording_sounds(void);                      // Prepare the temporary sampler patch and Sounds from the selected recording.
FLASHMEM void DS_open_sound_edit(int channel);                     // Open Sound editing for one Direct Sampler channel.
FLASHMEM void DS_close_sound_edit(void);                           // Save the recording trim and return to the Direct Sampler page.
void DS_sync_stereo_parameters(void);                              // Apply edited parameters to the other stereo channel and update playback.
FLASHMEM void P_Recording(int value);                              // Print one recording's metadata to Serial.

// >>>>>>>>>>>>>>>>>>>>>>> VFS VIRTUAL FILE SYSTEM
FLASHMEM void VFS_Make_VFS(void);                                           // Ask for the recording-area size and create the erasable Flash packet files.
FLASHMEM int VFS_Select_packets(void);                                      // Reuse the VFS allocation page and return the user's confirmed packet count.
FLASHMEM bool VFS_Create_packets(int packets);                              // Create or verify the selected recording area after an interrupted setup.
int VFS_Get_packets(void);                                                  // Count the VFS packet files present in Flash.
FLASHMEM void VFS_Print_allocation(void);                                   // Print the VFS and Direct Sampler packet allocation to Serial.
FLASHMEM bool VFS_Compile_FAT_table(void);                                  // Build the packet ownership table from recording metadata and validate it.
void VFS_Reset_FAT_table(void);                                             // Clear the packet ownership entries in the configured Direct Sampling range.
int VFS_Get_first_packet_free(void);                                        // Find the first available recording packet.
FLASHMEM void VFS_Erase_all_packets(void);                                  // Erase all VFS packet files.
FLASHMEM void VFS_Erase_all_packets_for_DS(void);                           // Erase packets reserved for Direct Sampling.
FLASHMEM bool VFS_Erase_packet(int value);                                  // Erase one packet and report whether the operation succeeded.
FLASHMEM bool VFS_Clean_up_VFS(void);                                       // Clean invalid recording data and reclaim unused VFS storage.
FLASHMEM bool VFS_Clean_up_orphan_packets(void);                            // Erase packets that are no longer referenced by valid recordings.
FLASHMEM bool VFS_Defragment(void);                                         // Compact recording packets to consolidate free VFS storage.
FLASHMEM bool VFS_Shift_file(int to_packet, int recording_id);              // Move a recording to the requested packet position and update its metadata.
FLASHMEM void Require_VFS(bool result);                                     // Stop further processing and report a failed VFS operation.
FLASHMEM void VFS_Print_FAT(void);                                          // Print the packet ownership table to Serial.
FLASHMEM bool BACKUP_Export(void);                                          // Export configuration and recording audio to an SD backup.
FLASHMEM bool BACKUP_Restore(bool *config_error = nullptr);                 // Restore an SD backup and optionally distinguish configuration errors from other failures.
FLASHMEM bool VFS_Valid_span(const VFS_Recording &entry);                   // Check that a recording packet range fits in the configured VFS.
FLASHMEM bool VFS_Wait_flash(void);                                         // Wait for Flash readiness with a bounded timeout.
FLASHMEM bool VFS_Open_packet(int id, SerialFlashFile &file);               // Open a packet and validate its size and erase-block alignment.
FLASHMEM bool VFS_Packet_is_blank(SerialFlashFile &file, bool &blank);      // Scan a packet for erased bytes and report whether it is blank.
FLASHMEM bool VFS_Save_recording_verified(int id);                          // Save recording metadata and verify it by reading it back.
FLASHMEM bool VFS_Packet_used_bytes(SerialFlashFile &file, uint32_t &used); // Find the used packet length by scanning backward past erased audio samples.

// Preserve the audio IRQ state across guarded Flash operations.
struct VFS_Audio_guard // VFS operations run without audio callbacks, which could otherwise access the same SPI Flash.
{
    const bool enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0; // Audio IRQ state to restore after a successful VFS operation.
    bool successful = false;                                 // Whether the guarded operation completed safely.
    VFS_Audio_guard();                                       // Disable audio callbacks while VFS operations use Flash.
    bool Complete();                                         // Mark the guarded VFS operation successful.
    ~VFS_Audio_guard();                                      // Restore the audio IRQ only after successful completion.
};

// >>>>>>>>>>>>>>>>>>>>>>> STANDARD FILE SYSTEM
FLASHMEM int Get_next_raw_file_in_flash(int file);     // Find the next available RAW audio source after the supplied file ID.
FLASHMEM int Get_previous_raw_file_in_flash(int file); // Find the previous available RAW audio source before the supplied file ID.
int Get_samples_in_raw_file(int value);                // Return the sample count for a RAW file or Direct Sampler channel.
FLASHMEM void Print_flash_file_list(void);             // Print Flash filenames, file sizes and storage totals to Serial.
FLASHMEM int Get_raw_files(void);                      // Count stored RAW files in the ordinary audio-file ID range.
FLASHMEM int Get_raw_files_volume(void);               // Sum the sizes of stored ordinary RAW files, in bytes.

// >>>>>>>>>>>>>>>>>>>>>>> LIVE_SAMPLING
// pointer
LS_pointer_struct LS_local_pointer; // Current Live Sampler menu or parameter selection.

// variables
bool LS_stop_reverse_pending = false;                                                      // Complete STOP+REVERSE after the recorder finishes its stop ramp.
int LS_sound_id;                                                                           // Live Sound whose waveform is displayed; selects left or right in stereo mode.
int LS_instrument;                                                                         // Selected Live Sampler instrument: 0 for mono/left, 1 for right.
int LS_COMB = 64;                                                                          // Divisor used to derive the play-point step from the waveform window width.
int LS_window_step;                                                                        // Step used when changing the waveform window width.
const int LS_XY_DELTA_MIN = static_cast<int>(ceilf(AUDIO_SAMPLE_RATE * 120.0f / 1000.0f)); // Minimum Live Sampler playback interval: 120 ms, rounded up to whole samples.

// Share the Live Sampler buffer between recording, playback and waveform display.
EXTMEM int16_t LS_buffer_storage[LS_CACHE_TOTAL_SAMPLES];                      // Shared PSRAM storage for the mono or stereo Live Sampler circular buffer.
int16_t *const LS_buffer_mono_ptr = LS_buffer_storage;                         // Mono view spanning the shared Live Sampler storage.
int16_t *const LS_buffer_L_ptr = LS_buffer_storage;                            // Left-channel view at the start of the shared Live Sampler storage.
int16_t *const LS_buffer_R_ptr = LS_buffer_storage + LS_CACHE_CHANNEL_SAMPLES; // Right-channel view after the left channel's reserved sample area.
const int LS_REFRESH = 200;                                                    // Minimum interval between recording waveform refreshes, in milliseconds.
elapsedMillis LS_wave_refresh_timer;                                           // Elapsed time since the last recording waveform refresh.

// Track the capture destination and stereo instrument pairs.
static int Capture_target = -1;                                             // Destination patch for live captures, or -1 when no destination is selected.
static uint8_t Capture_return_patch = 0;                                    // Original patch to restore when a newly created capture patch is discarded.
static int8_t Capture_pair[INSTRUMENTS] = {-1, -1, -1, -1, -1, -1, -1, -1}; // Stereo partner instrument for each capture slot, or -1 for an unpaired slot.

// functions
void LS_refresh_LS_page(void);                                                      // Redraw Live Sampler, restore its controls and discard notices from the previous page.
bool LS_ask_if_exit_from_LS(void);                                                  // Ask whether to stop Live Sampler recording and leave the page.
void LS_complete_stop_reverse(void);                                                // Apply the final recorded position and reverse mode without blocking the UI.
void LS_update_menu_elements(void);                                                 // Enable Live Sampler menu entries for the empty, recording or playback state.
int LS_constrain_position(int value);                                               // Wrap a sample position into the Live Sampler circular buffer.
void LS_lock_X_sample(void);                                                        // Capture the current play point from the write position and lock it.
void LS_update_both_X_Y_samples(void);                                              // Update the write position and both playback boundaries with audio interrupts disabled.
void LS_update_Q_sample(void);                                                      // Snapshot the current recording write position with audio interrupts disabled.
FLASHMEM void LS_Reset_buffer(void);                                                // Clear the Live Sampler storage, reconnect its views and reset recording positions.
FLASHMEM void LS_setup_LS_Patch(bool stereo);                                       // Configure the temporary Live Sampler patch and its mono or stereo Sounds.
FLASHMEM void LS_Capture_notice(const char *message, const char *second_line = ""); // Show a centered notice for two seconds and discard pending UI events.
FLASHMEM bool LS_Capture_confirm(void);                                             // Ask whether to replace an existing capture; return true if confirmed.
FLASHMEM bool LS_Capture_root(uint8_t &root);                                       // Learn the capture root note from a key press; return false if cancelled.
FLASHMEM bool LS_Capture_drain(void);                                               // Stop MIDI input and wait up to 100 ms for players to stop; leave MIDI stopped on success.
FLASHMEM bool LS_Capture_referenced(int file, int except_sound = -1);               // Check current Sounds and saved snapshots for file references, excluding only the specified current Sound.
FLASHMEM void LS_Capture_collect(void);                                             // Release unreferenced capture sources and caches while preserving references held by players.
FLASHMEM void LS_Capture_sound(int selected);                                       // Capture the selected live loop into PSRAM and assign it to the target instrument or stereo pair.
FLASHMEM bool LS_Capture_write(CaptureSource &source);                              // Write and verify one capture as a RAW file in Flash; return false on failure.
FLASHMEM bool LS_Capture_materialize(void);                                         // Write pending captures referenced by used Sounds to RAW files before saving the patch.
FLASHMEM void LS_Capture_finish_save(void);                                         // Clear successfully saved capture sources and release caches no longer needed after saving.

// >>>>>>>>>>>>>>>>>>>>>>>  MIDI_LOOP
// variables
elapsedMillis LOOP_clock = 0;               // Physical elapsed-time counter underlying the MIDI Loop clock.
int LOOP_volume_int[TRACKS] = {0};          // Per-track integer volume settings.
bool LOOP_run_button_state;                 // Whether the global loop run control is enabled.
bool LOOP_track_run_memo[TRACKS] = {false}; // Saved per-track run states used when toggling global loop playback.
int LOOP_stretch_int = 100;                 // Common track time-stretch setting, expressed as a percentage.
bool LOOP_initial_selection_pending = true; // Select the initial SD loop on the first MIDI Loop entry.
bool LOOP_original;                         // Whether the current MIDI Loop data matches the saved version.

// Pointer
LOOP_field_description_struct LOOP_local_pointer; // Current MIDI Loop menu, track or parameter selection.

// functions
FLASHMEM void LOOP_Delete_track(int track);                                                             // Delete a confirmed track or the complete master loop.
void LOOP_reset_all_data(void);                                                                         // Clear MIDI Loop event data and reset loop state.
void LOOP_select_menu_elements(void);                                                                   // Enable MIDI Loop menu entries according to the current loop state.
void LOOP_restart_clock(void);                                                                          // Reset the physical clock used for MIDI Loop scheduling.
void LOOP_stop_all_midi_tracks(void);                                                                   // Stop every MIDI Loop track; call with audio interrupts disabled.
unsigned long LOOP_Clock(void);                                                                         // Return the virtual loop time after applying the time-stretch factor.
unsigned long LOOP_zero_time(void);                                                                     // Return the virtual start time of the current loop iteration.
int LOOP_normalized_time(void);                                                                         // Return the current virtual time within one loop iteration.
unsigned long LOOP_Clock_time_from_virtual_time(int T_evento);                                          // Convert an event's loop-relative time to its next absolute virtual time.
FLASHMEM bool LOOP_Print_midi_loop_complete_data(int loop_id);                                          // Read and print all data from a stored MIDI Loop file.
FLASHMEM bool LOOP_Compile_midi_loop_file(FsFile &file);                                                // Serialize the current MIDI Loop data into the supplied file.
FLASHMEM bool LOOP_Read_midi_loop_file(FsFile &file, bool load);                                        // Validate a MIDI Loop file and optionally load its data into RAM.
static constexpr size_t LOOP_FILENAME_SIZE = sizeof("-2147483648.loop");                                // Enough for every 32-bit int, extension and terminator.
static constexpr size_t LOOP_PATH_SIZE = sizeof("/LILLA_PRIVATE/MIDI_LOOPS/") - 1 + LOOP_FILENAME_SIZE; // Buffer capacity for an absolute MIDI Loop path, including its terminator.
static constexpr size_t LOOP_SIDECAR_PATH_SIZE = LOOP_PATH_SIZE + sizeof(".bak") - 1;                   // Path capacity including a .bak or .tmp suffix and terminator.
void LOOP_Filename_midi_loop(int loop_id, char (&filename)[LOOP_FILENAME_SIZE]);                        // Write into caller-owned storage.
void LOOP_Path_midi_loop(int loop_id, char (&path)[LOOP_PATH_SIZE]);                                    // Build the absolute SD path without dynamic allocation.
bool LOOP_Look_for_midi_loop_in_SD(int loop_id);                                                        // Initialize SD and check for the loop file or its backup copy.
FLASHMEM bool LOOP_Copy_midi_loop_from_RAM_to_SD(int loop_id);                                          // Save the current MIDI Loop to SD using the requested ID.
FLASHMEM bool LOOP_Copy_midi_loop_from_SD_to_RAM(int loop_id);                                          // Load the selected MIDI Loop from SD.
FLASHMEM bool LOOP_Delete_midi_loop_from_SD(int loop_id);                                               // Delete the selected MIDI Loop file from SD.
FLASHMEM int LOOP_Get_first_loop_id_free(void);                                                         // Find the first unused MIDI Loop file ID on SD.
FLASHMEM int LOOP_Get_next_loop_id_in_SD(int loop_id);                                                  // Find the next stored MIDI Loop ID after the supplied selection.
FLASHMEM int LOOP_Get_previous_loop_id_in_SD(int loop_id);                                              // Find the previous stored MIDI Loop ID before the supplied selection.
void LOOP_stop_and_reset_runnig_loop_data(void);                                                        // Stop running tracks and reset their playback state.
FLASHMEM bool LOOP_Read_bytes(FsFile &file, void *destination, size_t size);                            // Decode decimal byte lines into a binary value or buffer.
FLASHMEM bool LOOP_Write_bytes(FsFile &file, const void *source, size_t size);                          // Encode a binary value or buffer as decimal byte lines.
FLASHMEM bool LOOP_Recover_SD_file(const char *path);                                                   // Restore the backup filename when the primary loop file is missing.

// >>>>>>>>>>>>>>>>>>>>>>>  MIXER
MX_pointer_struct MX_local_pointer; // Current Mixer source and parameter selection.
void Golive_MIXER(void);            // Display the Mixer page and initialize its controls.

// >>>>>>>>>>>>>>>>>>>>>>>  FRAM
FLASHMEM bool Factory_setup_FRAM(bool first_startup = false, bool preserve_setup = false); // Initialize factory defaults; new chips use only local 0.raw and never access SD.

// >>>>>>>>>>>>>>>>>>>>>>> SGTL5000 Audio_shield

// Pre-listen Volume
int headphones_pwm_volume_int = 40;           // PWM pre-listen headphone volume setting, ranging from 0 to 40.
constexpr int headphones_pwm_volume_max = 40; // Maximum PWM pre-listen headphone volume setting.

// >>>>>>>>>>>>>>>>>>>>>>> SWITCH
void Switch_to_PERFORMANCE_patch_old(void);                       // Restore the saved Performance patch and return to its page.
bool P_Jump_to_Patch(uint8_t next_patch);                         // Publish the destination patch only after its presets and tables are ready.
FLASHMEM bool P_Delete_saved_patch(int patch_id); // Commit deletion before freeing Sound records; report incomplete cleanup.
FLASHMEM bool P_Save_current_patch(void); // Save Sounds, delay and patch, stopping on the first storage error.
FLASHMEM bool P_Save_current_patch_as_new(void);                  // Prepare the cloned patch before saving its sounds and metadata.
bool P_Rebuild_patch_old(void);                                   // Restore the previous performance patch only after its tables are ready; call with audio interrupts disabled.
void Golive_with_PERFORMANCE(int patch_id);                       // Enter the Performance page for the requested patch.
void Switch_from_MIDI_LOOP_to_PERFORMANCE(void);                  // Stop loop tracks and return to Performance.
void Switch_from_LIVE_SAMPLING_to_PERFORMANCE(void);              // Handle recording exit and restore the previous Performance patch.
FLASHMEM void Switch_from_DIRECT_SAMPLING_to_PERFORMANCE(void);   // Handle Direct Sampler exit and restore the previous Performance patch.
void Switch_to_MIXER(void);                                       // Open the Mixer for the current patch and select the first available instrument.
void Switch_from_LIVE_SAMPLING_to_DELAY(void);                    // Open Delay settings while retaining Live Sampler as the return page.
void Golive_with_LIVE_SAMPLING(void);                             // Enter and redraw the Live Sampler page with its controls and waveform.
void Switch_from_PERFORMANCE_to_LIVE_SAMPLING(void);              // Prepare the temporary Live Sampler patch and enter its page.
void Switch_from_MIDI_LOOP_to_LIVE_SAMPLING(void);                // Stop loop tracks, prepare the Live Sampler patch and enter its page.
FLASHMEM void Switch_from_DIRECT_SAMPLING_to_LIVE_SAMPLING(void); // Handle Direct Sampler exit before preparing Live Sampler.
void Golive_DIRECT_SAMPLING(void);                                // Enter and redraw the Direct Sampler page and its controls.
bool DS_Jump_to_DIRECT_SAMPLING_recording(int &recording);        // Prepare the selected recording before updating its playback presets and display.
void Switch_to_DIRECT_SAMPLING(void);                             // Prepare the temporary recording patch and enter Direct Sampler.
void Switch_from_MIDI_LOOP_to_DIRECT_SAMPLING(void);              // Stop loop tracks and enter Direct Sampler.
void Switch_from_LIVE_SAMPLING_to_DIRECT_SAMPLING(void);          // Handle Live Sampler recording exit before entering Direct Sampler.
void Golive_MIDI_MONITOR(void);                                   // Enter the MIDI Monitor page and initialize its display.
void Switch_from_MIDI_LOOP_to_MIDI_MONITOR(void);                 // Stop loop tracks before entering MIDI Monitor.
FLASHMEM void Golive_with_MIDI_LOOP(bool restart = false);        // Enter MIDI Loop; preserve running tracks unless restart is requested.
void Switch_from_PERFORMANCE_to_MIDI_LOOP(void);                  // Enter MIDI Loop while retaining the current Performance patch.
FLASHMEM void Switch_from_DIRECT_SAMPLING_to_MIDI_LOOP(void);     // Leave Direct Sampler and restore the previous patch for MIDI Loop.
void Switch_from_LIVE_SAMPLING_to_MIDI_LOOP(void);                // Handle recording exit and restore the previous patch for MIDI Loop.
FLASHMEM void SET_Show_system_info(void);                         // Display saved inventory and cover information until Select is pressed.
void Golive_SETUP(void);                                          // Enter and initialize the Setup page.
void Switch_from_MIDI_LOOP_to_SETUP(void);                        // Keep the loop running while editing setup.
void Golive_DELAY_SETTINGS(void);                                 // Enter and initialize the Delay settings page.

// >>>>>>>>>>>>>>>>>>>>>>>  PRINT
FLASHMEM void Print_Patch(int patch_id);                         // Print the selected patch's metadata to Serial.
FLASHMEM void Print_Instrument(int patch_id, int instrument_id); // Print one patch instrument's metadata to Serial.
FLASHMEM void Print_Sound(int sound_id);                         // Print the selected Sound's metadata to Serial.
FLASHMEM void Print_Lilla_state(void);                           // Print the current operating mode to Serial.
FLASHMEM void DS_Print_Directory(File dir, int numSpaces);       // Recursively print an SD directory with the requested indentation.

// >>>>>>>>>>>>>>>>>>>>>>>  TEST
FLASHMEM bool TEST_Current_Patch_SD_round_trip(void); // Check that the current patch survives configuration export and import through SD.

// >>>>>>>>>>>>>>>>>>>>>>>  PROTECTION
bool exibition = false; // Enable exhibition protection against restricted operations.

// >>>>>>>>>>>>>>>>>>>>>>>  GENERAL PURPOSE
bool changed;        // Shared flag indicating that an operation changed data or a setting.
bool confirmation;   // Shared completion flag for confirmation dialogs.
int action;          // Shared selection value for menu actions and confirmation dialogs.
int row;             // Working display row used by UI operations.
int col;             // Working display column used by UI operations.
int result;          // Shared integer result from UI input or an operation.
uint32_t big_result; // Shared unsigned 32-bit result for operations requiring a wider value.

inline void P_UpdatePatchOriginalAndMenu(void); // Recheck patch changes and redraw the menu if its original status changed.

// >>>>>>>>>>>>>>>>>>>>>>>  STARTUP
FLASHMEM bool Startup_mode(void);                               // Prepare tables for the selected startup mode before enabling MIDI callbacks.
FLASHMEM void Startup_hardware_and_objects(void);               // Initialize hardware, audio objects, buffers and UI controllers.
FLASHMEM void Startup_initial_setup(void);                      // Resume the first-start checkpoint, offering a retry when a setup phase fails.
FLASHMEM bool Startup_initial_step(InitialSetup::State &state); // Execute one setup phase and persist its successor.
FLASHMEM int Startup_audio_folder(const char *path);            // Return supported audio presence, absence, or an SD read error.
FLASHMEM bool Startup_erase_flash(void);                        // Prepare an empty Flash filesystem when no upload library is supplied.
FLASHMEM void Compile_tables(void);                             // Build lookup tables required by playback and the interface.
FLASHMEM void Reload_system_state(void);                        // Reload persistent settings and model data into the running system.

// >>>>>>>>>>>>>>>>>>>>>>>   ENCODER - PUSHBUTTONS
bool Read_pushbutton(int element);      // Consume a pending press/change event for the specified pushbutton.
bool Read_pushbutton_fast(int element); // Read the current pushbutton state without consuming a change event.
int Read_encoder_simple(int element);   // Consume encoder rotation and return -1, 0 or 1 for its direction.
void Clear_UI_events(void);             // Discard all pending encoder rotation and pushbutton press events without resetting the controllers' internal states.

template <class T>
bool Read_encoder(const int encoder, T &value, const int highest, const int lowest, const int increment); // Apply an encoder increment within bounds; report whether the value changed.

template <class T>
bool Read_encoder_inverse(const int encoder, T &value, const int highest, const int lowest, const int increment); // Apply an encoder increment with reversed direction within bounds.

enum class SET_Audio_format : uint8_t; // Supported user-audio input formats; defined with the import helpers.

// >>>>>>>>>>>>>>>>>>>>>>> Additional file-local helper declarations.
FLASHMEM uint32_t BACKUP_Update_crc(uint32_t crc, const uint8_t *data, size_t size);                                                                                                                                    // Extend a running CRC-32 with the supplied bytes.
FLASHMEM void BACKUP_Audio_path(char *path, size_t size, const char *directory, int id, int channel);                                                                                                                   // Build the SD backup filename for one recording channel.
FLASHMEM bool BACKUP_Verify_audio(const char *path, uint32_t bytes, uint32_t expected_crc);                                                                                                                             // Check a backup audio file against its expected length and CRC-32.
FLASHMEM bool BACKUP_Copy_audio(FsFile &file, const VFS_Recording &entry, int channel, bool restore, uint32_t &crc);                                                                                                    // Copy one channel between Flash packets and SD, calculating its CRC-32.
FLASHMEM bool BACKUP_Verify_directory(const char *directory, ArchivingManager::Recording_backup_audio *audio, VFS_Recording *entries, int &capacity, bool discard_invalid_audio = false, bool *config_error = nullptr); // Validate backup metadata, audio files and capacity; optionally discard invalid audio.
FLASHMEM bool BACKUP_Export_files(void);                                                                                                                                                                                // Write and verify a staged SD backup before publishing it.
FLASHMEM bool BACKUP_Restore_files(bool &changed, bool &config_error);                                                                                                                                                  // Restore verified backup files and report changes or configuration errors.
FLASHMEM static bool SET_WAV_raw_data(File &file, uint32_t &data_offset, uint32_t &data_length, uint16_t &channels);                                                                                                    // Validate WAV input and report its source offset and converted mono output size.
FLASHMEM static bool SET_AIFF_raw_data(File &file, uint32_t &data_offset, uint32_t &data_length, uint16_t &channels);                                                                                                   // Locate supported AIFF audio and return its offset, byte length and channel count.
FLASHMEM static bool SET_Audio_raw_data(File &file, SET_Audio_format format, uint32_t &data_offset, uint32_t &data_length, uint16_t &channels);                                                                         // Resolve the input format and audio bounds for RAW conversion.

// *************************************************************
// *************************************************************
// ********************      SETUP     *************************
// *************************************************************
// *************************************************************

static constexpr uint16_t AUDIO_POOL_BLOCKS = 96; // Original 16-voice audio block pool.

FLASHMEM void setup()
{
    // Keep audio processing suspended while the control hardware and startup indicators initialize.
    AudioNoInterrupts();
    Shifters_manager.Begin();
    if (STARTUP_LED_PULSES)
    {
        Shifters_manager.Pulse_startup_leds();
    }

    /*
      AudioMemory allocates memory for all audio connections. The numberBlocks input specifies how much memory to reserve for audio data.
      Each block holds 128 audio samples, or approx 2.9 ms of sound. Usually an initial guess is made for numberBlocks and the actual
      usage is checked with AudioMemoryUsageMax().
    */
    AudioMemory(AUDIO_POOL_BLOCKS);

    // Setup HW and objects
    Startup_hardware_and_objects();

    // Complete or resume first-start setup before loading the normal runtime state.
    Startup_initial_setup();

    // UI devices test mode; results are showed on display and sent via Serial.print
    if (Read_pushbutton(EN_PB_TuningTone))
    {
        Display_Diagnostics.Encoder_pushbutton_test_board();
        while (true)
        {
            Shifters_manager.Update();

            for (auto i = 0; i < ENCODERS; ++i)
            {
                auto R = Encoders_manager.Get_rotation(i);
                if (R != 0)
                {
                    Display_Diagnostics.Encoder_pushbutton_test_result(1, i, R);
                    Serial.print("encoder: ");
                    Serial.print(i);
                    Serial.print(" value: ");
                    Serial.println(R);
                }
            }

            for (auto i = 0; i < PUSHBUTTONS; ++i)
            {
                auto R = Pushbuttons_manager.Get_change(i);
                if (R == true)
                {
                    Display_Diagnostics.Encoder_pushbutton_test_result(2, i, 0);
                    Serial.print("pushbutton ");
                    Serial.print(i);
                    Serial.println(" pressed");
                }
            }

            for (auto i = 0; i < SWITCHES; ++i)
            {
                auto R = Switches_manager.Get_change(i);
                if (R == true)
                {
                    auto value = Switches_manager.Get_value(i);
                    Display_Diagnostics.Encoder_pushbutton_test_result(3, i, value);
                    Serial.print("switch: ");
                    Serial.print(i);
                    Serial.print(" value: ");
                    Serial.println(value);
                }
            }
        }
    }

    // Protected mode: prevent from writing Patches and Sounds
    if (Read_pushbutton(EN_PB_Resolution)) // DOWNSAMPLING
    {
        exibition = true;
    }

    // ********************   GATE IN OUT TEST  ******************
    while (false)
    {
        Serial.println("Gate OUT high..");
        Gate_out.Write();
        delay(2000);
        Serial.println("Gate OUT low..");
        Gate_out.Reset();
        delay(2000);
    }

    while (false)
    {
        if (Gate_in.Read())
        {
            Serial.println("Gate IN received!");
            Gate_out.Write();
            delay(200);
            Gate_out.Reset();
        }
    }

    // Start
    Reload_system_state();
    AudioInterrupts();
}

// ||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||
// ||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||
//                             LOOP
// ||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||
// ||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||||

FLASHMEM void loop()
{
    // Service pending work and dispatch user input to the active page without blocking audio processing.
    static bool recording_limit_notified = false;
    if (Lilla_state != DIRECT_SAMPLING || !DS_recording_slots_full)
    {
        recording_limit_notified = false;
    }
    char audio_filename[NAME_FILE_SIZE];
#pragma region Area_Comune [rgba(118,110,2,0.1)]

    // Complete deferred Live Sampler changes and service bounded background cache copies.
    LS_complete_stop_reverse();
    P_Service_patch_cache();

#if defined(LILLA_READ_BENCHMARK)
    if (Serial.available() > 0)
    {
        const int command = Serial.read();
        if (command == 'b')
        {
            ReadBenchmark::Run(PatchCache_Manager, Audio_tables, Trigger.Is_running() && (Lilla_state != DIRECT_SAMPLING || DS_state == DS_waiting_state));
        }
    }
#endif

    // Report deferred table-preparation errors outside the audio callback.
    if (audio_tables_error_pending)
    {
        audio_tables_error_pending = false;
        Serial.println(F("AudioTables preparation failed; previous playback presets retained"));
    }

    // Display navigation-save errors after the previous pass has drawn its destination page.
    D_Show_save_error();

    // Update del/i led presenti (varia in base a LILLA_STATE)
    Update_instruments_leds();

    // Update shift registers
    Shifters_manager.Update();

    // Panic
    if (Read_pushbutton(EN_PB_LineOutVol)) // LINE OUT VOLUME
    {
        // Suspend control updates and request a stop for every voice and feedback path.
        AudioNoInterrupts();
        const bool resume_midi = Midi_reader.Is_running();
        const bool resume_controls = Trigger.Is_running();
        Midi_reader.Stop();
        Trigger.Stop(); // Freeze MIDI loops and parameter updates while audio objects finish their ramps.
        Players_Manager.Reset_booked_and_restart_player();
        Players_Manager.Reset_players_to_restart();
        for (int player = 0; player < PLAYERS; ++player)
        {
            Player[player].Panic_stop();
        }

        Delay_manager.Silence_feedback();
        for (int local_track = 0; local_track < TRACKS; ++local_track)
        {
            LOOP_track_run[local_track] = false;
        }
        AudioInterrupts();

        // Wait for player and feedback ramps to reach silence while audio processing continues.
        bool silent;
        do
        {
            delay(1); // Keep audio interrupts running until the actual player and gain ramps finish.

            AudioNoInterrupts();
            silent = D_gain_L_feedback.Is_silent() && D_gain_R_n.Is_silent();
            for (int player = 0; player < PLAYERS; ++player)
            {
                silent = silent && !Player[player].isPlaying();
            }
            AudioInterrupts();
        } while (!silent);

        // Flush residual audio before clearing both delay buffers in bounded blocks.
        delay(10); // Flush the last nonzero blocks through the feedback graph before clearing storage.
        for (int offset = 0; offset < DELAY_CACHE_CHANNEL_SAMPLES; offset += AUDIO_BLOCK_SAMPLES)
        {
            AudioNoInterrupts();
            memset(DELAY_fifo_L + offset, 0, AUDIO_BLOCK_SAMPLES * sizeof(int16_t));
            memset(DELAY_fifo_R + offset, 0, AUDIO_BLOCK_SAMPLES * sizeof(int16_t));
            AudioInterrupts();
        }

        // Restore feedback and the control services that were running before the panic request.
        AudioNoInterrupts();
        Delay_manager.Restore_feedback(); // Restore the current setting, including unsaved edits, before accepting new notes.
        if (resume_midi)
        {
            Midi_reader.Start();
        }

        if (resume_controls)
        {
            Trigger.Start();
        }
        AudioInterrupts();

        Loop_led_set.Request_all_LED_switch_off();

        if (Lilla_state == DELAY_SETTINGS && Lilla_state_0 != DIRECT_SAMPLING)
        {
            Display_Delay.D_feedback();
        }
    }

    // Pre-listen volume
    if (Read_encoder(EN_PB_PreListenVol, headphones_pwm_volume_int, headphones_pwm_volume_max, 0, 1))
    {
        float value = headphones_pwm_volume_int / (static_cast<float>(headphones_pwm_volume_max));

        AudioNoInterrupts();
        PWM_mixer_out_L.gain(value);
        PWM_mixer_out_R.gain(value);
        AudioInterrupts();
    }

    // Resolution
    if (Read_encoder_inverse(EN_PB_Resolution, resolution, RES_MAX, 0, 1))
    {
        resolution_reset = false;

        // Publish the current resolution and downsampling settings to active players.
        AudioNoInterrupts();
        Players_Manager.Multicast_effects(resolution_value[resolution], downsampling);
        AudioInterrupts();

        if (Lilla_state == PERFORMANCE || Lilla_state == SOUND_EDIT || Lilla_state == INSTRUMENT_VCF || Lilla_state == DELAY_SETTINGS || Lilla_state == MIDI_LOOP)
        {
            Display_Common.Resolution();
        }
    }

    // Downsampling
    if (Read_encoder_inverse(EN_PB_Downsampling, downsampling, 60, 1, 1))
    {
        downsampling_reset = false;

        // Publish the current resolution and downsampling settings to active players.
        AudioNoInterrupts();
        Players_Manager.Multicast_effects(resolution_value[resolution], downsampling);
        AudioInterrupts();

        if (Lilla_state == PERFORMANCE || Lilla_state == SOUND_EDIT || Lilla_state == INSTRUMENT_VCF || Lilla_state == DELAY_SETTINGS || Lilla_state == MIDI_LOOP)
        {
            Display_Common.Downsampling();
        }
    }

    // Resolution (on/off) pushbutton
    if (Read_pushbutton(EN_PB_Resolution))
    {
        if (!resolution_reset)
        {
            resolution_cache = resolution;
            resolution = 0;

            AudioNoInterrupts();
            Players_Manager.Broadcast_reset_effect(resolution_value[resolution], downsampling, 0);
            AudioInterrupts();
        }
        else
        {
            resolution = resolution_cache;

            // Publish the current resolution and downsampling settings to active players.
            AudioNoInterrupts();
            Players_Manager.Multicast_effects(resolution_value[resolution], downsampling);
            AudioInterrupts();
        }

        if (Lilla_state == PERFORMANCE || Lilla_state == SOUND_EDIT || Lilla_state == INSTRUMENT_VCF || Lilla_state == DELAY_SETTINGS || Lilla_state == MIDI_LOOP)
        {
            Display_Common.Resolution();
        }
        resolution_reset = !resolution_reset;
    }

    // Downsampling (on/off) pushbutton
    if (Read_pushbutton(EN_PB_Downsampling))
    {
        if (!downsampling_reset)
        {
            downsampling_cache = downsampling;
            downsampling = 1;

            AudioNoInterrupts();
            Players_Manager.Broadcast_reset_effect(resolution_value[resolution], downsampling, 1);
            AudioInterrupts();
        }
        else
        {
            downsampling = downsampling_cache;

            // Publish the current resolution and downsampling settings to active players.
            AudioNoInterrupts();
            Players_Manager.Multicast_effects(resolution_value[resolution], downsampling);
            AudioInterrupts();
        }
        if (Lilla_state == PERFORMANCE || Lilla_state == SOUND_EDIT || Lilla_state == INSTRUMENT_VCF || Lilla_state == DELAY_SETTINGS || Lilla_state == MIDI_LOOP)
        {
            Display_Common.Downsampling();
        }

        downsampling_reset = !downsampling_reset;
    }

    // Pushbutton tuning tone
    if (Read_pushbutton(EN_PB_TuningTone)) // switch ON/OFF the Tuning Tone
    {
        // ****************************************************   Test FRAM  *********************************************
        // LillaFram.Destructive_Fram_Test(0x91);

        // **************************************************   Test Midi Out  *******************************************
        /*
        result = random(128);
        Midi_out.NoteOn(result, 100,  1);
        Midi_out.NoteOff(result, 100, 1);
        */

        // *********************************************     Test SD save Patch   ****************************************
        // TEST_Current_Patch_SD_round_trip();

        // Toggle the tuning tone and refresh its Performance indicator.
        tuning_tone_flag = !tuning_tone_flag;
        if (Lilla_state == PERFORMANCE)
        {
            Display_Performance.P_show_TuningTone_instrument(Patch_id);
        }

        if (!tuning_tone_flag)
        {
            Tone_generator.Stop();
        }
    }

    // Tuning tone volume
    if (tuning_tone_flag && Read_encoder(EN_PB_TuningTone, tuning_tone_volume, 40, 0, 1))
    {
        if (Lilla_state == PERFORMANCE)
        {
            Display_Performance.P_show_gain_TuningTone(Patch_id);
        }
    }

    // Low-pass cutoff frequency
    if (Read_encoder(EN_PB_Cutoff, lowpass_target, LPF_MAX, 0, 1))
    {
        lowpass_flag = true;
        lowpass_direction = lowpass_target > lowpass;

        if (Lilla_state == PERFORMANCE || Lilla_state == SOUND_EDIT || Lilla_state == INSTRUMENT_VCF || Lilla_state == DELAY_SETTINGS || Lilla_state == MIDI_LOOP)
        {
            Display_Common.Lowpass_filter();
        }
    }

    // Refresh the displayed line-output volume after a MIDI Control Change.
    if (display_line_out_volume_flag)
    {
        display_line_out_volume_flag = false;
        if (Lilla_state == PERFORMANCE || Lilla_state == MIDI_LOOP || (Lilla_state == DELAY_SETTINGS && Lilla_state_0 != DIRECT_SAMPLING) || (Lilla_state == INSTRUMENT_VCF && Lilla_state_0 == LIVE_SAMPLING))
        {
            Display_Common.P_Patch_volume_value(true);
        }
    }

    // Refresh the displayed cutoff after a MIDI Control Change.
    if (display_lowpass_flag)
    {
        Display_Common.Lowpass_filter();
        display_lowpass_flag = false;
    }

    // Pushbutton Low-pass flat
    if (Read_pushbutton(EN_PB_Cutoff))
    {
        if (lowpass_target < LPF_MAX)
        {
            lowpass_flag = true;
            lowpass_target = LPF_MAX;
            lowpass_direction = true;

            if (Lilla_state == PERFORMANCE || Lilla_state == SOUND_EDIT || Lilla_state == INSTRUMENT_VCF || Lilla_state == DELAY_SETTINGS || Lilla_state == MIDI_LOOP)
            {
                Display_Common.Lowpass_filter();
            }
        }
    }

#pragma endregion // common

#pragma region Performance [rgba(2, 68, 118, 0.1)]

    // *************************************************************
    // ********************    PERFORMANCE  ************************
    // *************************************************************

    if (Lilla_state == PERFORMANCE)
    {
        // Change volume_patch
        if (Read_encoder(EN_PB_LineOutVol, volume_patch, PATCH_VOLUME_MAX, 0, 1)) // LINE OUT VOLUME
        {
            // Publish the line-output volume to all presets and active players.
            AudioNoInterrupts();
            Players_Manager.Update_all_Preset_volume(Patch_id, Patch_volume_gain(volume_patch));
            Players_Manager.Broadcast_volume();
            AudioInterrupts();

            Display_Common.P_Patch_volume_value(true);
        }

        // Move pointer
        result = Read_encoder_simple(EN_PB_Select);
        if (result != 0)
        {
            Pointer_Performance.Move_pointer(result, P_menu_max);
            P_pointer = Pointer_Performance.Get_pointer();

            Clear_UI_events();
        }

        // Change values
        switch (P_pointer.field_name)
        {
        case field_P_Menu:
        {
            if (Read_pushbutton(EN_PB_Select))
            {
                switch (P_element_menu[P_pointer.element])
                {
                case value_P_Exit: // drop Sound changes
                {
                    if (Patch_id == Capture_new_patch)
                    {
                        PatchEditSnapshot previous;
                        if (!previous.valid)
                        {
                            break;
                        }
                        Patch[Patch_id] = Patch_cache_P;
                        if (!S_Pull_all_Sound_from_Sound_cache_P(&previous) || !P_Jump_to_Patch(Capture_return_patch))
                        {
                            previous.Restore();
                        }
                        break;
                    }

                    AudioNoInterrupts();
                    PatchEditSnapshot previous;
                    if (!previous.valid)
                    {
                        audio_tables_error_pending = true;
                        AudioInterrupts();

                        break;
                    }
                    Patch[Patch_id] = Patch_cache_P;
                    const bool sounds_restored = S_Pull_all_Sound_from_Sound_cache_P(&previous);
                    P_Update_all_maps_Instrument_for_notes();

                    const bool tables_rebuilt = sounds_restored && S_Fill_all_tables();
                    if (!tables_rebuilt)
                    {
                        previous.Restore();
                        AudioInterrupts();

                        break;
                    }
                    uint8_t active_bank_mask = 0;

                    // Capture the active bank mask before restoring audio interrupts.
                    if (tables_rebuilt)
                    {
                        for (uint8_t instrument_id = 0; instrument_id < INSTRUMENTS; ++instrument_id)
                        {
                            active_bank_mask |= Audio_tables.Get_active_pointers(instrument_id).bank_mask;
                        }
                    }
                    AudioInterrupts();

                    // Report the result after restoring audio interrupts.
                    if (tables_rebuilt)
                    {
                        Serial.print(F("AudioTables restore activated, bank mask: 0x"));
                        Serial.println(active_bank_mask, HEX);
                    }
                    else
                    {
                        Serial.println(F("AudioTables restore tables not activated"));
                    }

                    // Restore the Performance controls after discarding patch edits.
                    LS_Capture_collect();
                    Pointer_Performance.Delete_pointer();
                    patch_original = true;
                    P_Select_menu_elements();
                    P_Update_line_of_all_instruments();

                    Display_Performance.P_show_Performance_menu(); // Draw the menu and update its navigation layout.
                    Display_Performance.P_show_all_instruments(Patch_id);
                    Performance_led_set.Restore_all_LED();
                    Update_instruments_leds();

                    Pointer_Performance.Set_pointer_to_Patch();
                    P_pointer = Pointer_Performance.Get_pointer();

                    Clear_UI_events();

                    Print_Patch(Patch_id);
                }
                break;

                case value_P_Save: // Save this Patch
                    if (!P_Save_current_patch())
                    {
                        Golive_with_PERFORMANCE(Patch_id);
                        Show_popup_text("PATCH SAVE FAILED", ILI9341_WHITE, ILI9341_RED);
                        break;
                    }

                    LS_Capture_finish_save();
                    Archive.Copy_Patch_from_RAM_to_SD(Patch_id);

                    Patch_cache_P = Patch[Patch_id];
                    S_Copy_all_Sound_to_Sound_cache_P();

                    Golive_with_PERFORMANCE(Patch_id);
                    break;

                case value_P_Clone:
                case value_P_SaveAsNew:
                    if (!P_Save_current_patch_as_new())
                    {
                        Serial.println(F("Patch clone/save as new did not complete"));
                        Show_popup_text("PATCH SAVE FAILED", ILI9341_WHITE, ILI9341_RED);
                    }
                    break;

                case value_P_DeletePatch:

                    // Delete patch and go back to PERFORMANCE "P_Get_first_Patch_id_existing()"
                    // YES, delete
                    if (P_Ask_if_delete_this_Patch())
                    {
                        const uint8_t deleted_patch = Patch_id;
                        int next_patch = -1;
                        for (int candidate = 0; candidate < PATCHES_MAX; ++candidate)
                        {
                            if (candidate != deleted_patch && Patch[candidate].used)
                            {
                                next_patch = candidate;
                                break;
                            }
                        }
                        if (next_patch < 0 || !P_Jump_to_Patch(next_patch))
                        {
                            break;
                        }
                        Lilla_state = PERFORMANCE;

                        // Stop when deletion or its Sound cleanup cannot be verified.
                        if (!P_Delete_saved_patch(deleted_patch))
                        {
                            break;
                        }
                        LS_Capture_finish_save();
                        Archive.Copy_Patch_from_RAM_to_SD(deleted_patch);

                        P_Read_all_Patches();
                        P_Update_Patches_number();

                        S_Copy_all_Sound_to_Sound_cache_P();
                        LS_Capture_collect();
                    }

                    // NO, don't delete the patch
                    else
                    {
                        P_Select_menu_elements();
                        Display_Performance.P_show_PERFORMANCE_page(false, true);
                        Performance_led_set.Restore_all_LED();
                        Update_instruments_leds();

                        Pointer_Performance.Set_pointer_to_Patch();
                        P_pointer = Pointer_Performance.Get_pointer();
                    }
                    break;

                default:
                    PRINT_ERROR(F("ERROR: switch MISSING! "));
                    break;
                }
            }
        }
        break;

        case field_P_Patch:
        {
            result = Read_encoder_simple(EN_PB_Value);
            if (result != 0)
            {
                if (result == +1)
                {
                    patch_change = P_Get_next_Patch_id_existing();
                }
                else
                {
                    patch_change = P_Get_previous_Patch_id_existing();
                }

                if (patch_change != Patch_id)
                {
                    if (!P_Verify_is_Patch_original(Patch_id)) // Patch_id NOT original
                    {
                        action = P_Ask_if_change_Patch();
                        if (action == 0) // Exit: remain in this patch_id
                        {
                            Golive_with_PERFORMANCE(Patch_id);
                        }

                        else // change patch_id
                        {
                            PatchEditSnapshot previous;
                            if (!previous.valid)
                            {
                                audio_tables_error_pending = true;
                                return;
                            }
                            if (action == 1) // No: discharge changings and switch patch_id
                            {
                                Patch[Patch_id] = Patch_cache_P;
                                if (!S_Pull_all_Sound_from_Sound_cache_P(&previous))
                                {
                                    previous.Restore();
                                    return;
                                }
                            }
                            else if (action == 2) // Yes: save changings and switch patch_id
                            {
                                if (!P_Save_current_patch())
                                {
                                    Golive_with_PERFORMANCE(Patch_id);
                                    Show_popup_text("PATCH SAVE FAILED", ILI9341_WHITE, ILI9341_RED);
                                    return;
                                }
                                LS_Capture_finish_save();
                                Archive.Copy_Patch_from_RAM_to_SD(Patch_id);
                            }
                            if (!P_Jump_to_Patch(patch_change))
                            {
                                previous.Restore();
                                return;
                            }
                            Patch_id_old = Patch_id;
                        }
                    }

                    else // Patch_id IS original
                    {
                        if (!P_Jump_to_Patch(patch_change))
                        {
                            return;
                        }
                        Patch_id_old = Patch_id;
                    }
                }
            }
        }
        break;

        case field_P_Instrument:
        {
            // Enter Instrument_inside area
            if (Read_pushbutton(EN_PB_Select))
            {
                Pointer_Performance.Move_pointer_from_Instrument_to_inside();
                P_pointer = Pointer_Performance.Get_pointer();
                Clear_UI_events();
            }
        }
        break;

        case field_P_Instrument_inside:
        {
            const int instrument_id = static_cast<int>(P_pointer.instrument_id); // static_cast<int>(Pointer_Performance.Get_pointer().instrument_id);
            const int element = P_pointer.element;
            const int sound_id = Get_sound_id(Patch_id, instrument_id);

            // Exit from Instrument_inside area
            if (Read_pushbutton(EN_PB_Select))
            {
                Pointer_Performance.Move_pointer_from_inside_to_Instrument();
                P_pointer = Pointer_Performance.Get_pointer();
                Clear_UI_events();
            }

            switch (Pointer_Performance.Get_pointer().element)
            {
            case value_P_Tone: // Cutoff in tenths of kHz, with OFF after 8.0 kHz.
            {
                const bool pressed = Read_pushbutton(EN_PB_Value);
                const uint8_t setting = Patch[Patch_id].Instrument[instrument_id].lock;
                const uint8_t cutoff = setting & 0x7f;
                if (pressed && cutoff != 0)
                {
                    AudioNoInterrupts();
                    Patch[Patch_id].Instrument[instrument_id].lock ^= PlayerAntialias::Enable_flag;
                    Players_Manager.Update_Preset_lock(Patch_id, instrument_id);
                    AudioInterrupts();

                    P_Macro_Instrument_editing(Patch_id, instrument_id, element);
                    P_UpdatePatchOriginalAndMenu();
                }
                uint8_t position = cutoff == 0 ? 51 : cutoff - 30;
                if (Read_encoder(EN_PB_Value, position, 51, 0, 1))
                {
                    AudioNoInterrupts();
                    Patch[Patch_id].Instrument[instrument_id].lock = position == 51 ? 0 : (position + 30) | (Patch[Patch_id].Instrument[instrument_id].lock & PlayerAntialias::Enable_flag);
                    Players_Manager.Update_Preset_lock(Patch_id, instrument_id);
                    AudioInterrupts();

                    P_Macro_Instrument_editing(Patch_id, instrument_id, element);
                    P_UpdatePatchOriginalAndMenu();
                }
            }
            break;

            case value_P_Precedence: // Precedence
            {
                result = Read_encoder_simple(EN_PB_Value);
                if (result == 1)
                {
                    AudioNoInterrupts();
                    Patch[Patch_id].Instrument[instrument_id].precedence = true;
                    Players_Manager.Update_Preset_precedence(Patch_id, instrument_id);
                    AudioInterrupts();

                    P_Macro_Instrument_editing(Patch_id, instrument_id, element);
                    P_UpdatePatchOriginalAndMenu();
                }
                else if (result == -1)
                {
                    AudioNoInterrupts();
                    Patch[Patch_id].Instrument[instrument_id].precedence = false;
                    Players_Manager.Update_Preset_precedence(Patch_id, instrument_id);
                    AudioInterrupts();

                    P_Macro_Instrument_editing(Patch_id, instrument_id, element);
                    P_UpdatePatchOriginalAndMenu();
                }
            }
            break;

            case value_P_Midi: // Midi (channel)
            {
                result = Read_encoder_simple(EN_PB_Value);
                if (result != 0)
                {
                    midi_channel_change = S_Get_midi_channel_from_Sound(sound_id);
                    if (result == 1)
                    {
                        if (midi_channel_change < 15)
                        {
                            ++midi_channel_change;
                        }
                    }
                    else // -1
                    {
                        if (midi_channel_change > 0)
                        {
                            --midi_channel_change;
                        }
                    }
                    if (midi_channel_change != S_Get_midi_channel_from_Sound(sound_id))
                    {
                        AudioNoInterrupts();
                        Players_Manager.Multicast_release_players(sound_id);
                        P_Reset_map_Instrument_for_notes(instrument_id);
                        S_Set_midi_channel_for_Sound(sound_id, midi_channel_change);
                        Update_map_Instrument_for_notes(Patch[Patch_id].Instrument[instrument_id].from_note, Patch[Patch_id].Instrument[instrument_id].to_note, instrument_id);
                        Players_Manager.Update_Preset_midi_channel(Patch_id, instrument_id);
                        AudioInterrupts();

                        P_Macro_Instrument_editing(Patch_id, instrument_id, element);
                        P_UpdatePatchOriginalAndMenu();
                    }
                }
            }
            break;

            case value_P_RootKey: // Root key
                changed = Read_encoder(EN_PB_Value, Patch[Patch_id].Instrument[instrument_id].root_key, 127, 0, 1);
                if (Read_pushbutton(EN_PB_Value))
                {
                    changed = (changed || Patch[Patch_id].Instrument[instrument_id].root_key != 60);
                    Patch[Patch_id].Instrument[instrument_id].root_key = 60; // Restore middle C; use the normal edit path to retune active players.
                }
                if (changed)
                {
                    AudioNoInterrupts();
                    Players_Manager.Multicast_change_players_notes(Patch_id, instrument_id);
                    AudioInterrupts();

                    P_Macro_Instrument_editing(Patch_id, instrument_id, element);
                    P_UpdatePatchOriginalAndMenu();
                }
                break;

            case value_P_FromKey: // From Key
            {
                result = Read_encoder_simple(EN_PB_Value);
                const bool reset_key = Read_pushbutton(EN_PB_Value); // Consume the click even when rotation occurs in the same loop.
                if (result != 0 || reset_key)
                {
                    changed = false;
                    if (reset_key)
                    {
                        from_key_change = 0; // Extend the lower note boundary through the existing mapping update.
                        changed = Patch[Patch_id].Instrument[instrument_id].from_note != from_key_change;
                    }
                    else if (result == 1 && Patch[Patch_id].Instrument[instrument_id].from_note < Patch[Patch_id].Instrument[instrument_id].to_note)
                    {
                        from_key_change = Patch[Patch_id].Instrument[instrument_id].from_note + 1;
                        changed = true;
                    }
                    else if (result == -1 && Patch[Patch_id].Instrument[instrument_id].from_note > 0)
                    {
                        from_key_change = Patch[Patch_id].Instrument[instrument_id].from_note - 1;
                        changed = true;
                    }
                    if (changed)
                    {
                        AudioNoInterrupts();
                        Players_Manager.Change_from_key(Patch_id, instrument_id, from_key_change);
                        AudioInterrupts();

                        P_Macro_Instrument_editing(Patch_id, instrument_id, element);
                        P_UpdatePatchOriginalAndMenu();
                    }
                }
            }
            break;

            case value_P_ToKey: // To key
            {
                result = Read_encoder_simple(EN_PB_Value);
                const bool reset_key = Read_pushbutton(EN_PB_Value); // Consume the click even when rotation occurs in the same loop.
                if (result != 0 || reset_key)
                {
                    changed = false;
                    if (reset_key)
                    {
                        to_key_change = 127; // Extend the upper note boundary through the existing mapping update.
                        changed = Patch[Patch_id].Instrument[instrument_id].to_note != to_key_change;
                    }
                    else if (result == 1 && Patch[Patch_id].Instrument[instrument_id].to_note < 127)
                    {
                        to_key_change = Patch[Patch_id].Instrument[instrument_id].to_note + 1;
                        changed = true;
                    }

                    else if (result == -1 && Patch[Patch_id].Instrument[instrument_id].to_note > Patch[Patch_id].Instrument[instrument_id].from_note)
                    {
                        to_key_change = Patch[Patch_id].Instrument[instrument_id].to_note - 1;
                        changed = true;
                    }

                    if (changed)
                    {
                        AudioNoInterrupts();
                        Players_Manager.Change_to_key(Patch_id, instrument_id, to_key_change);
                        AudioInterrupts();

                        P_Macro_Instrument_editing(Patch_id, instrument_id, element);
                        P_UpdatePatchOriginalAndMenu();
                    }
                }
            }
            break;

            case value_P_Pan: // Pan
                if (Read_encoder(EN_PB_Value, Sound[sound_id].pan, 16, -16, 1))
                {
                    // Publish the edited pan to the preset and its active players.
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_pan(Patch_id, instrument_id);
                    Players_Manager.Multicast_pan(instrument_id);
                    AudioInterrupts();

                    P_Macro_Instrument_editing(Patch_id, instrument_id, element);
                    P_UpdatePatchOriginalAndMenu();
                }

                // Set PAN to center
                else if (Read_pushbutton(EN_PB_Value))
                {
                    Sound[sound_id].pan = 0;

                    // Publish the edited pan to the preset and its active players.
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_pan(Patch_id, instrument_id);
                    Players_Manager.Multicast_pan(instrument_id);
                    AudioInterrupts();

                    P_Macro_Instrument_editing(Patch_id, instrument_id, element);
                    P_UpdatePatchOriginalAndMenu();
                }

                break;

            case value_P_Gain: // Gain
                if (Read_encoder(EN_PB_Value, Sound[sound_id].gain, 40, 0, 1))
                {
                    // Publish the edited gain to the instrument preset and its active players.
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_volume(Patch_id, instrument_id, Patch_volume_gain(volume_patch));
                    Players_Manager.Multicast_volume_for_instrument_edit(instrument_id);
                    AudioInterrupts();

                    P_Macro_Instrument_editing(Patch_id, instrument_id, element);
                    P_UpdatePatchOriginalAndMenu();
                }
                break;
            }
        }
        break;
        }

        // Instrument volume changed from MIDI CC
        if (display_instrument_volume_flag)
        {
            Display_Performance.P_show_Instrument_description(Patch_id, instrument_volume_changed, true);

            // restore LED
            if (Performance_led_set.Read_LED_activity(instrument_volume_changed) > 0)
            {
                Display_Performance.Led_PERFORMANCE_instrument(instrument_volume_changed, true);
            }
            else
            {
                Display_Performance.Led_PERFORMANCE_instrument(instrument_volume_changed, false);
            }
            display_instrument_volume_flag = false;
        }

        // Switch to SOUND_EDIT
        for (auto Inst_id = 0; Inst_id < INSTRUMENTS; ++Inst_id)
        {
            if (Read_pushbutton(PB_Sound[Inst_id]))
            {
                if (Patch[Patch_id].Instrument[Inst_id].used)
                {
                    Instrument_id = Inst_id;

                    Lilla_state_0 = PERFORMANCE;
                    Lilla_state = SOUND_EDIT;

                    Sound_id = Get_sound_id(Patch_id, Instrument_id);

                    // Prepare source limits and trimming increments before opening the Sound editor.
                    samples_in_file = Get_samples_in_raw_file(Sound[Sound_id].file);
                    Noclick_max = S_Calc_Noclick_max(Preset[Instrument_id].use_Wavetable);
                    S_trim_step = S_Calc_trim_step(trim_speed);

                    S_flash_first = Get_next_raw_file_in_flash(-1);
                    S_sd_files = SdSoundSource::Catalog_count();

                    Display_Sound.Show_SOUND_page(Patch_id, Instrument_id);

                    // Refresh the Sound menu from the current edit status.
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    S_Select_menu_elements();
                    Display_Sound.Show_SOUND_menu(); // displays the menu and updates "SO_menu_max" used by encoder_menu

                    // Reset pointer
                    Pointer_Sound.Set_pointer_to_first_menu_element();
                    S_pointer = Pointer_Sound.Get_pointer();
                    Pointer_Sound.Display_pointer();

                    Performance_led_set.Restore_all_LED();
                    Display_Sound.Show_wave(Instrument_id);
                    Clear_UI_events();

                    // Report
                    Serial.print("Editing Instrument: ");
                    Serial.print(Instrument_id);
                    Print_Sound(Sound_id);
                }

                else
                {
                    char message[24];
                    snprintf(message, sizeof(message), "SOUND %u IS NOT USED", static_cast<unsigned int>(Inst_id + 1));
                    Show_popup_text(message, ILI9341_WHITE, ILI9341_RED, display_coordinate_y(7));
                    delay(1000);
                    Show_popup_text(message, ILI9341_BLACK, ILI9341_BLACK, display_coordinate_y(7));
                }
            }
        }

        // Switch verso un TOOL
        if (Read_pushbutton(PB_Tools))
        {
            TOOLS_pushbutton = true;
            Shifters_manager.Switch_led(LED_Tools, true);

            switch (Switches_manager.Get_value(SwitchTools))
            {
            case SwToolsMixer:
            {
                Lilla_state_0 = PERFORMANCE;
                Patch_id_old = Patch_id;
                Switch_to_MIXER();
            }
            break;

            case SwToolsDelay:
            {
                Lilla_state_0 = PERFORMANCE;
                Patch_id_old = Patch_id;
                Golive_DELAY_SETTINGS();
            }
            break;

            case SwToolsSetup:
            {
                Lilla_state_0 = PERFORMANCE;
                Patch_id_old = Patch_id;
                Golive_SETUP();
            }
            break;

            case SwToolsTest:
            {
                Lilla_state_0 = PERFORMANCE;
                Patch_id_old = Patch_id;
                Golive_MIDI_MONITOR();
            }
            break;
            }
        }

        // Switch Mode
        if (Switches_manager.Get_change(SwitchModes))
        {
            switch (Switches_manager.Get_value(SwitchModes))
            {
            case SwModesSampler:
            {
                Patch_id_old = Patch_id;
                Switch_to_DIRECT_SAMPLING();
            }
            break;

            case SwModesLiveSampler:
            {
                Patch_id_old = Patch_id;
                Switch_from_PERFORMANCE_to_LIVE_SAMPLING();
            }
            break;

            case SwModesPerformance:
                break;

            case SwModesMidiLoop:
            {
                Switch_from_PERFORMANCE_to_MIDI_LOOP();
            }
            break;
            }
        }
    }

#pragma endregion // PERFORMANCE

#pragma region Sound Edit [rgba(2, 108, 118, 0.1)]

    // *************************************************************
    // ********************    SOUND EDIT   ************************
    // *************************************************************

    // Detect entry into Sound editing and initialize the source-browser state.

    // Track entry into Sound Edit separately from subsequent refreshes of the same page.
    static bool sound_edit_was_active = false;
    const bool entering_sound_edit = !sound_edit_was_active && Lilla_state == SOUND_EDIT;
    sound_edit_was_active = Lilla_state == SOUND_EDIT;

    if (Lilla_state == SOUND_EDIT)
    {
        // Keep the current trim within the newly selected file and the PSRAM cache capacity.
        auto preserve_trim = [&]() FLASHMEM
        {
            const uint32_t samples = Get_samples_in_raw_file(Sound[Sound_id].file);
            if (samples == 0)
            {
                Sound[Sound_id].A = 0;
                Sound[Sound_id].B = 0;
                return;
            }
            const uint32_t length = min(Sound[Sound_id].B - Sound[Sound_id].A + 1, min(samples, PATCH_CACHE_ARRAY_SAMPLES));
            Sound[Sound_id].A = min(static_cast<uint32_t>(Sound[Sound_id].A), samples - length);
            Sound[Sound_id].B = Sound[Sound_id].A + length - 1;
        };

        // Recompute editing limits and redraw the browser after changing the selected sound source.
        auto redraw_browser = [&]() FLASHMEM
        {
            samples_in_file = Get_samples_in_raw_file(Sound[Sound_id].file);
            S_slicing_window = Sound[Sound_id].B - Sound[Sound_id].A + 1;
            Noclick_max = S_Calc_Noclick_max(Preset[Instrument_id].use_Wavetable);
            S_trim_step = S_Calc_trim_step(trim_speed);
            S_sound_original = S_Verify_is_Sound_original(Sound_id);
            S_Select_menu_elements();
            Display_Sound.Show_SOUND_page(Patch_id, Instrument_id);
            Display_Sound.Show_SOUND_menu();
            Pointer_Sound.Set_pointer_to_file(S_menu_max);
            S_pointer = Pointer_Sound.Get_pointer();
            Display_Sound.Show_wave(Instrument_id);
            Clear_UI_events();
        };

        // Select an SD source directly, preserving Sound settings and publishing its reference automatically.
        auto browse_sd = [&](uint32_t index) FLASHMEM
        {
            if (S_sd_files == 0 && SD.mediaPresent())
            {
                Display_Sound.Show_read_sd_notice();
                return;
            }

            // Avoid reusing an identifier still owned by a Sound or by the saved patch baseline.
            const auto identity_used = [](int file) -> bool
            {
                for (int id = 0; id < SOUNDS_MAX; ++id)
                {
                    if ((Sound[id].used && Sound[id].file == file) || (S_Sound_cache_P[id].used && S_Sound_cache_P[id].file == file))
                    {
                        return true;
                    }
                }
                return false;
            };
            const int selected = SdSoundSource::Select_source(index, PATCH_CACHE_ARRAY_SAMPLES, identity_used);
            if (selected < 0)
            {
                if (!SD.mediaPresent())
                {
                    Display_Sound.Show_source_notice(SdSoundSource::PREVIEW);
                }
                else
                {
                    Show_popup_text("CANNOT SELECT SD SOURCE", ILI9341_WHITE, ILI9341_RED, WAVE_POPUP_Y_OFFSET);
                }
                return;
            }

            // Retain playback parameters and adapt only geometry that exceeds the new source bounds.
            const Sound_struct previous = Sound[Sound_id];
            Sound[Sound_id].file = selected;
            preserve_trim();
            Noclick_max = S_Calc_Noclick_max(((Sound[Sound_id].B - Sound[Sound_id].A + 1) <= BLOCK_MIN));
            if (Sound[Sound_id].Noclick > Noclick_max)
            {
                Sound[Sound_id].Noclick = Noclick_max;
            }

            AudioNoInterrupts();
            const bool ready = S_Fill_tables(Instrument_id) && Preset[Instrument_id].active;
            if (!ready)
            {
                Sound[Sound_id] = previous;
                S_Fill_tables(Instrument_id);
            }
            AudioInterrupts();

            // Publish the browser position only after the selected source is ready in PSRAM.
            if (ready)
            {
                S_sd_index = index;
            }
            redraw_browser();
            if (!ready)
            {
                Show_popup_text("SD AUDIO UNAVAILABLE", ILI9341_WHITE, ILI9341_RED, WAVE_POPUP_Y_OFFSET);
            }
        };

        // Switch to the first Flash sound, preserve valid trim and restore the previous Sound if table preparation fails.
        auto browse_flash = [&]() FLASHMEM
        {
            if (S_flash_first < 0)
            {
                return;
            }
            const Sound_struct previous = Sound[Sound_id];
            Sound[Sound_id].file = S_flash_first;
            preserve_trim();
            Sound[Sound_id].pitch = 0;
            Sound[Sound_id].Noclick = 0;
            Sound[Sound_id].slide = 0;

            AudioNoInterrupts();
            if (!S_Fill_tables(Instrument_id))
            {
                Sound[Sound_id] = previous;
                S_Fill_tables(Instrument_id);
            }
            AudioInterrupts();

            redraw_browser();
        };

        if (entering_sound_edit && Lilla_state_0 != DIRECT_SAMPLING)
        {
            S_sd_index = 0;
            if (SdSoundSource::Is_sd(Sound[Sound_id].file))
            {
                SdSoundSource::Find_catalog(SdSoundSource::Name(Sound[Sound_id].file), S_sd_files, S_sd_index);
            }
            S_Select_menu_elements();
            Display_Sound.Show_SOUND_menu();
            Display_Sound.Show_wave(Instrument_id);
            Pointer_Sound.Display_pointer(); // Restore the selection frame erased by the entry-time menu redraw.
        }

        const bool no_browser_audio = Lilla_state_0 != DIRECT_SAMPLING && S_flash_first < 0 && S_sd_files == 0 && !SdSoundSource::Is_sd(Sound[Sound_id].file);
        if (entering_sound_edit && no_browser_audio)
        {
            AudioNoInterrupts();
            Players_Manager.Release_all_players_for_instrument(Instrument_id);
            Preset[Instrument_id].active = false;
            AudioInterrupts();
        }

        Display_Sound.Update_source_notice(Instrument_id);
        S_Refresh_source_limits(entering_sound_edit); // Check only while this page is active and redraw immediately after re-entry.
        const int minimum_snippet = SdSoundSource::Is_sd(Sound[Sound_id].file) ? min(static_cast<int>(samples_in_file), MIN_SNIPPET) : MIN_SNIPPET;
        const Sound_struct sound_before_edit = Sound[Sound_id];

        if (Lilla_state_0 == DIRECT_SAMPLING)
        {
            DS_sound_before_edit[0] = Sound[SOUNDS_MAX];
            DS_sound_before_edit[1] = Sound[SOUNDS_MAX + 1];
        }

        // Change volume_patch
        if (Read_encoder(EN_PB_LineOutVol, volume_patch, PATCH_VOLUME_MAX, 0, 1))
        {
            // Publish the line-output volume to all presets and active players.
            AudioNoInterrupts();
            Players_Manager.Update_all_Preset_volume(Patch_id, Patch_volume_gain(volume_patch));
            Players_Manager.Broadcast_volume();
            DS_sync_stereo_parameters();
            AudioInterrupts();
        }

        // Move pointer
        result = Read_encoder_simple(EN_PB_Select);
        if (result != 0)
        {
            Pointer_Sound.Move_pointer(result, S_menu_max, Preset[Instrument_id].mode == LOOP_FWD || Preset[Instrument_id].mode == LOOP_REV);
            S_pointer = Pointer_Sound.Get_pointer();
            Clear_UI_events();
        }

        // Change values
        switch (S_pointer.field_name)
        {
        case field_S_Menu:
        {
            if (Read_pushbutton(EN_PB_Select))
            {
                switch (S_element_menu[S_pointer.menu_element])
                {
                case value_S_BrowseSd:
                    browse_sd(0);
                    break;

                case value_S_BrowseFlash:
                    browse_flash();
                    break;

                case value_S_Return: // keep changes and exit from SOUND EDIT
                {
                    if (Lilla_state_0 == DIRECT_SAMPLING)
                    {
                        DS_close_sound_edit();
                        return;
                    }
                    S_Set_Sound_SOLO_OFF();

                    if (Lilla_state_0 == MIDI_LOOP)
                    {
                        Golive_with_MIDI_LOOP(false);
                    }
                    else
                    {
                        Golive_with_PERFORMANCE(Patch_id);
                    }
                }
                break;

                case value_S_Clone:
                {
                    AudioNoInterrupts();
                    PatchEditSnapshot previous;
                    int new_instrument = 0;
                    bool cloned = false;
                    if (previous.valid && S_Clone_Instrument(Instrument_id, new_instrument, previous))
                    {
                        if (S_Fill_tables(new_instrument))
                        {
                            MX_Only_prelisten(new_instrument);
                            Players_Manager.Update_Preset_volume(Patch_id, new_instrument, Patch_volume_gain(volume_patch));
                            MX_Apply_routing(Players_Manager, MAIN_mixer_out_L, MAIN_mixer_out_R, PWM_mixer_out_L, PWM_mixer_out_R);
                            P_Update_all_maps_Instrument_for_notes();
                            cloned = true;
                        }
                        else
                        {
                            previous.Restore();
                        }
                    }
                    else
                    {
                        previous.Restore();
                    }
                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    S_Set_Sound_SOLO_OFF();
                    Golive_with_PERFORMANCE(Patch_id);
                    if (cloned)
                    {
                        Pointer_Performance.Set_pointer_to_RootKey(new_instrument);
                        P_pointer = Pointer_Performance.Get_pointer();
                    }
                }
                break;

                case value_S_Solo:
                case value_S_ResetSolo:
                {
                    // Publish the edited gain to the instrument preset and its active players.
                    AudioNoInterrupts();
                    solo_flag = S_element_menu[S_pointer.menu_element] == value_S_Solo;
                    if (solo_flag)
                    {
                        S_solo_instrument = Instrument_id;
                        MX_mute[Instrument_id] = false;
                        Players_Manager.Update_Preset_volume(Patch_id, Instrument_id, Patch_volume_gain(volume_patch));
                        Players_Manager.Multicast_volume_for_instrument_edit(Instrument_id);
                        Players_Manager.Release_all_players_for_instrument_solo(Instrument_id);
                        S_Map_one_Instrument_for_all_notes(Instrument_id);
                        DS_sync_stereo_parameters();
                    }
                    else
                    {
                        P_Update_all_maps_Instrument_for_notes();
                    }
                    AudioInterrupts();

                    Display_Sound.Show_pointer_frame(S_pointer, false);
                    S_Select_menu_elements();
                    Display_Sound.Show_SOUND_menu();
                    Pointer_Sound.Display_pointer();
                    Display_Sound.Show_wave(Instrument_id);
                    Clear_UI_events();
                }
                break;

                case value_S_OnlyPrelisten:
                case value_S_SendToLineOut:
                {
                    // Publish the edited gain to the instrument preset and its active players.
                    AudioNoInterrupts();
                    if (S_element_menu[S_pointer.menu_element] == value_S_OnlyPrelisten)
                    {
                        MX_Only_prelisten(Instrument_id);
                    }
                    else
                    {
                        MX_Send_to_lineout(Instrument_id);
                    }

                    Players_Manager.Update_Preset_volume(Patch_id, Instrument_id, Patch_volume_gain(volume_patch));
                    Players_Manager.Multicast_volume_for_instrument_edit(Instrument_id);
                    MX_Apply_routing(Players_Manager, MAIN_mixer_out_L, MAIN_mixer_out_R, PWM_mixer_out_L, PWM_mixer_out_R);
                    AudioInterrupts();

                    Display_Sound.Show_pointer_frame(S_pointer, false);
                    S_Select_menu_elements();
                    Display_Sound.Show_SOUND_menu();
                    Pointer_Sound.Set_pointer_to_menu_element(S_position_menu[MX_routing_source[Instrument_id] == 1 ? value_S_SendToLineOut : value_S_OnlyPrelisten]);
                    S_pointer = Pointer_Sound.Get_pointer();
                    Pointer_Sound.Display_pointer();
                    Clear_UI_events();
                }
                break;

                case value_S_Drop:
                {
                    AudioNoInterrupts();
                    Players_Manager.Release_all_players_for_instrument(Instrument_id);
                    P_Delete_one_map_Instrument_for_notes(Instrument_id);
                    S_Drop_Instrument(Instrument_id); // instruments is decremented by 1
                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    S_Set_Sound_SOLO_OFF();
                    Golive_with_PERFORMANCE(Patch_id);
                }
                break;

                default:
                    break;
                }
            }
        }
        break;

        case field_S_Value:
        {
            if (no_browser_audio)
            {
                if (S_pointer.value_element == value_S_File && Read_encoder_simple(EN_PB_Value) != 0)
                {
                    browse_sd(0);
                }
                break;
            }
            switch (S_pointer.value_element)
            {
            case value_S_File:
            {
                // Select acts as a held modifier here; consume its click so it cannot activate a later menu item.
                Read_pushbutton(EN_PB_Select);
                int result = Read_encoder_simple(EN_PB_Value);
                if (result != 0 && Lilla_state_0 != DIRECT_SAMPLING)
                {
                    if (Sound[Sound_id].file == 0 && FlashFileRegisterParser::Zero_from_firmware())
                    {
                        if (S_flash_first >= 0)
                        {
                            browse_flash();
                        }
                        else if (S_sd_files > 0)
                        {
                            browse_sd(0);
                        }
                        break;
                    }
                    const int file_step = Read_pushbutton_fast(EN_PB_Select) ? 10 : 1;
                    if (SdSoundSource::Is_sd(Sound[Sound_id].file))
                    {
                        if (S_sd_files == 0)
                        {
                            browse_sd(0);
                            break;
                        }
                        const int next = constrain(static_cast<int>(S_sd_index) + result * file_step, 0, static_cast<int>(S_sd_files) - 1);
                        if (next >= 0 && static_cast<uint32_t>(next) < S_sd_files && (static_cast<uint32_t>(next) != S_sd_index || !Preset[Instrument_id].active))
                        {
                            browse_sd(next);
                        }
                        break;
                    }
                    int S_file_change = Sound[Sound_id].file;

                    // Advance through available Flash sources by the requested browsing step.
                    for (int step = 0; step < file_step; ++step)
                    {
                        const int next = result > 0 ? Get_next_raw_file_in_flash(S_file_change) : Get_previous_raw_file_in_flash(S_file_change);
                        if (next == S_file_change)
                        {
                            break;
                        }
                        S_file_change = next;
                    }

                    if (S_file_change != Sound[Sound_id].file)
                    {
                        Sound[Sound_id].file = S_file_change;
                        samples_in_file = Get_samples_in_raw_file(Sound[Sound_id].file);
                        Sound[Sound_id].pitch = 0;
                        preserve_trim();
                        if (!slicing_mode)
                        {
                            S_slicing_window = Sound[Sound_id].B - Sound[Sound_id].A + 1;
                        }

                        // Clamp the candidate crossfade before preparing the replacement bank.
                        Noclick_max = S_Calc_Noclick_max(((Sound[Sound_id].B - Sound[Sound_id].A + 1) <= BLOCK_MIN));
                        if (Sound[Sound_id].Noclick > Noclick_max)
                        {
                            Sound[Sound_id].Noclick = Noclick_max;
                        }

                        // Prepare the replacement tables and restore the previous Sound if preparation fails.
                        AudioNoInterrupts();
                        if (!S_Fill_tables(Instrument_id))
                        {
                            Sound[Sound_id] = sound_before_edit;
                            Noclick_max = S_Calc_Noclick_max(Preset[Instrument_id].use_Wavetable);
                            samples_in_file = Get_samples_in_raw_file(Sound[Sound_id].file);
                            if (!slicing_mode)
                            {
                                S_slicing_window = Sound[Sound_id].B - Sound[Sound_id].A + 1;
                            }
                            Noclick_max = S_Calc_Noclick_max(((Sound[Sound_id].B - Sound[Sound_id].A + 1) <= BLOCK_MIN));
                        }

                        DS_sync_stereo_parameters();
                        AudioInterrupts();

                        S_trim_step = S_Calc_trim_step(trim_speed);
                        Display_Sound.Show_File_value(Instrument_id);
                        Display_Sound.Show_wave(Instrument_id);

                        // Recheck the Sound edit status and refresh save-menu availability when it changes.
                        auto sound_original_0 = S_sound_original;
                        S_sound_original = S_Verify_is_Sound_original(Sound_id);
                        if (sound_original_0 != S_sound_original)
                        {
                            if (Lilla_state_0 != MIDI_LOOP)
                            {
                                S_Select_menu_elements();
                            }
                            Display_Sound.Show_SOUND_menu();
                        }
                    }
                }
            }
            break;

            case value_S_Midi:
            {
                // Reset to MIDI channel 1 (internal index 0), with priority over rotation.
                int result = Read_encoder_simple(EN_PB_Value);
                const bool reset_midi = Read_pushbutton(EN_PB_Value);

                if (result != 0 || reset_midi)
                {
                    midi_channel_change = S_Get_midi_channel_from_Sound(Sound_id);
                    if (reset_midi)
                    {
                        midi_channel_change = 0;
                    }
                    else if (result == 1)
                    {
                        if (midi_channel_change < 15)
                        {
                            midi_channel_change++;
                        }
                    }
                    else
                    {
                        if (midi_channel_change > 0)
                        {
                            midi_channel_change--;
                        }
                    }
                    if (midi_channel_change != S_Get_midi_channel_from_Sound(Sound_id))
                    {
                        AudioNoInterrupts();
                        Players_Manager.Multicast_release_players(Sound_id);
                        P_Reset_map_Instrument_for_notes(Instrument_id);
                        S_Set_midi_channel_for_Sound(Sound_id, midi_channel_change);
                        Update_map_Instrument_for_notes(Patch[Patch_id].Instrument[Instrument_id].from_note, Patch[Patch_id].Instrument[Instrument_id].to_note, Instrument_id);
                        Players_Manager.Update_Preset_midi_channel(Patch_id, Instrument_id);
                        DS_sync_stereo_parameters();
                        AudioInterrupts();

                        Display_Sound.Show_Midi_channel_value(Instrument_id);

                        // Recheck the Sound edit status and refresh save-menu availability when it changes.
                        auto sound_original_0 = S_sound_original;
                        S_sound_original = S_Verify_is_Sound_original(Sound_id);
                        if (sound_original_0 != S_sound_original)
                        {
                            if (Lilla_state_0 != MIDI_LOOP)
                            {
                                S_Select_menu_elements();
                            }
                            Display_Sound.Show_SOUND_menu();
                        }
                    }
                }
            }
            break;

            case value_S_Pitch:
            {
                result = Read_encoder_simple(EN_PB_Value);
                if (result != 0)
                {
                    changed = false;
                    if (result == 1)
                    {
                        if (Sound[Sound_id].pitch < 96)
                        {
                            ++Sound[Sound_id].pitch;
                            changed = true;
                        }
                    }
                    else
                    {
                        if (Sound[Sound_id].pitch > -96)
                        {
                            Sound[Sound_id].pitch--;
                            changed = true;
                        }
                    }
                    if (changed)
                    {
                        // Publish the edited pitch to the preset and its active players.
                        AudioNoInterrupts();
                        Players_Manager.Update_Preset_pitch(Patch_id, Instrument_id);
                        Players_Manager.Multicast_pitch_for_sound_edit(Instrument_id);
                        DS_sync_stereo_parameters();
                        AudioInterrupts();

                        Display_Sound.Show_Pitch_value(Instrument_id);

                        // Recheck the Sound edit status and refresh save-menu availability when it changes.
                        auto sound_original_0 = S_sound_original;
                        S_sound_original = S_Verify_is_Sound_original(Sound_id);
                        if (sound_original_0 != S_sound_original)
                        {
                            if (Lilla_state_0 != MIDI_LOOP)
                            {
                                S_Select_menu_elements();
                            }
                            Display_Sound.Show_SOUND_menu();
                        }
                    }
                }

                else if (Read_pushbutton(EN_PB_Value))
                {
                    if (Sound[Sound_id].pitch == 0)
                    {
                        break;
                    }

                    Sound[Sound_id].pitch = 0;

                    // Publish the edited pitch to the preset and its active players.
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_pitch(Patch_id, Instrument_id);
                    Players_Manager.Multicast_pitch_for_sound_edit(Instrument_id);
                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    Display_Sound.Show_Pitch_value(Instrument_id);

                    // Recheck the Sound edit status and refresh save-menu availability when it changes.
                    auto sound_original_0 = S_sound_original;
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (sound_original_0 != S_sound_original)
                    {
                        if (Lilla_state_0 != MIDI_LOOP)
                        {
                            S_Select_menu_elements();
                        }
                        Display_Sound.Show_SOUND_menu();
                    }
                }

                // Analyze the selected loop and tune its strongest component.
                else if (Read_pushbutton(EN_PB_Select))
                {
                    const char *auto_tune_error = S_Auto_tune_pitch(Sound_id);
                    if (auto_tune_error == nullptr)
                    {
                        // Publish the edited pitch to the preset and its active players.
                        AudioNoInterrupts();
                        Players_Manager.Update_Preset_pitch(Patch_id, Instrument_id);
                        Players_Manager.Multicast_pitch_for_sound_edit(Instrument_id);
                        DS_sync_stereo_parameters();
                        AudioInterrupts();

                        Display_Sound.Show_Pitch_value(Instrument_id);

                        // Recheck the Sound edit status and refresh save-menu availability when it changes.
                        auto sound_original_0 = S_sound_original;
                        S_sound_original = S_Verify_is_Sound_original(Sound_id);
                        if (sound_original_0 != S_sound_original)
                        {
                            if (Lilla_state_0 != MIDI_LOOP)
                            {
                                S_Select_menu_elements();
                            }
                            Display_Sound.Show_SOUND_menu();
                        }

                        Show_popup_text("AUTO TUNE", ILI9341_BLACK, ILI9341_GREEN);
                        delay(800);
                        Display_Sound.Show_SOUND_page(Patch_id, Instrument_id);
                        Display_Sound.Show_SOUND_menu();
                        Display_Sound.Show_wave(Instrument_id);
                        Pointer_Sound.Display_pointer();
                        Clear_UI_events();
                    }
                    else
                    {
                        Show_popup_text(auto_tune_error, ILI9341_WHITE, ILI9341_RED, 0);
                        delay(800);
                        Display_Sound.Show_SOUND_page(Patch_id, Instrument_id);
                        Display_Sound.Show_SOUND_menu();
                        Display_Sound.Show_wave(Instrument_id);
                        Pointer_Sound.Display_pointer();
                        Clear_UI_events();
                    }
                }
            }
            break;

            case value_S_Gain:
            {
                // Reset to unity gain (index 20), with priority over rotation.
                bool gain_changed = Read_encoder(EN_PB_Value, Sound[Sound_id].gain, 40, 0, 1);
                if (Read_pushbutton(EN_PB_Value))
                {
                    Sound[Sound_id].gain = 20;
                    gain_changed = Sound[Sound_id].gain != sound_before_edit.gain;
                }

                if (gain_changed)
                {
                    // Publish the edited gain to the instrument preset and its active players.
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_volume(Patch_id, Instrument_id, Patch_volume_gain(volume_patch));
                    Players_Manager.Multicast_volume_for_instrument_edit(Instrument_id);
                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    Display_Sound.Show_Gain_value(Patch_id, Instrument_id);
                    Display_Sound.Show_wave(Instrument_id);

                    // Recheck the Sound edit status and refresh save-menu availability when it changes.
                    auto sound_original_0 = S_sound_original;
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (sound_original_0 != S_sound_original)
                    {
                        if (Lilla_state_0 != MIDI_LOOP)
                        {
                            S_Select_menu_elements();
                        }
                        Display_Sound.Show_SOUND_menu();
                    }
                }
            }
            break;

            case value_S_Pan:
            {
                if (Read_encoder(EN_PB_Value, Sound[Sound_id].pan, 16, -16, 1))
                {
                    // Publish the edited pan to the preset and its active players.
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_pan(Patch_id, Instrument_id);
                    Players_Manager.Multicast_pan(Instrument_id);
                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    Display_Sound.Show_Pan_value(Instrument_id);

                    // Recheck the Sound edit status and refresh save-menu availability when it changes.
                    auto sound_original_0 = S_sound_original;
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (sound_original_0 != S_sound_original)
                    {
                        if (Lilla_state_0 != MIDI_LOOP)
                        {
                            S_Select_menu_elements();
                        }
                        Display_Sound.Show_SOUND_menu();
                    }
                }

                // Set PAN to center
                else if (Read_pushbutton(EN_PB_Value))
                {
                    Sound[Sound_id].pan = 0;

                    // Publish the edited pan to the preset and its active players.
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_pan(Patch_id, Instrument_id);
                    Players_Manager.Multicast_pan(Instrument_id);
                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    Display_Sound.Show_Pan_value(Instrument_id);

                    // Recheck the Sound edit status and refresh save-menu availability when it changes.
                    auto sound_original_0 = S_sound_original;
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (sound_original_0 != S_sound_original)
                    {
                        if (Lilla_state_0 != MIDI_LOOP)
                        {
                            S_Select_menu_elements();
                        }
                        Display_Sound.Show_SOUND_menu();
                    }
                }
            }
            break;

            case value_S_Attack:
            {
                if (Read_encoder(EN_PB_Value, Sound[Sound_id].attack, 255, 0, 1))
                {
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_attack(Patch_id, Instrument_id);
                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    Display_Sound.Show_Attack_value(Instrument_id);

                    // Recheck the Sound edit status and refresh save-menu availability when it changes.
                    auto sound_original_0 = S_sound_original;
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (sound_original_0 != S_sound_original)
                    {
                        if (Lilla_state_0 != MIDI_LOOP)
                        {
                            S_Select_menu_elements();
                        }
                        Display_Sound.Show_SOUND_menu();
                    }
                }

                // toggle Attack curve
                else if (Read_pushbutton(EN_PB_Value))
                {
                    AudioNoInterrupts();
                    bitWrite(Sound[Sound_id].data, 0, !bitRead(Sound[Sound_id].data, 0));
                    Players_Manager.Update_Preset_attack_type(Patch_id, Instrument_id);
                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    Display_Sound.Show_Attack_value(Instrument_id);

                    // Recheck the Sound edit status and refresh save-menu availability when it changes.
                    auto sound_original_0 = S_sound_original;
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (sound_original_0 != S_sound_original)
                    {
                        if (Lilla_state_0 != MIDI_LOOP)
                        {
                            S_Select_menu_elements();
                        }
                        Display_Sound.Show_SOUND_menu();
                    }
                }
            }
            break;

            case value_S_Decay:
            {
                if (Read_encoder(EN_PB_Value, Sound[Sound_id].decay, 255, 0, 1))
                {
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_decay(Patch_id, Instrument_id);
                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    Display_Sound.Show_Decay_value(Instrument_id);

                    // Recheck the Sound edit status and refresh save-menu availability when it changes.
                    auto sound_original_0 = S_sound_original;
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (sound_original_0 != S_sound_original)
                    {
                        if (Lilla_state_0 != MIDI_LOOP)
                        {
                            S_Select_menu_elements();
                        }
                        Display_Sound.Show_SOUND_menu();
                    }
                }
            }
            break;

            case value_S_Sustain:
            {
                if (Read_encoder(EN_PB_Value, Sound[Sound_id].sustain, 46, 4, 5))
                {
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_sustain(Patch_id, Instrument_id);
                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    Display_Sound.Show_Sustain_value(Instrument_id);

                    // Recheck the Sound edit status and refresh save-menu availability when it changes.
                    auto sound_original_0 = S_sound_original;
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (sound_original_0 != S_sound_original)
                    {
                        if (Lilla_state_0 != MIDI_LOOP)
                        {
                            S_Select_menu_elements();
                        }
                        Display_Sound.Show_SOUND_menu();
                    }
                }
            }
            break;

            case value_S_Release:
            {
                if (Read_encoder(EN_PB_Value, Sound[Sound_id].release, 50, 0, 1))
                {
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_release(Patch_id, Instrument_id);
                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    Display_Sound.Show_Release_value(Instrument_id);

                    // Recheck the Sound edit status and refresh save-menu availability when it changes.
                    auto sound_original_0 = S_sound_original;
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (sound_original_0 != S_sound_original)
                    {
                        if (Lilla_state_0 != MIDI_LOOP)
                        {
                            S_Select_menu_elements();
                        }
                        Display_Sound.Show_SOUND_menu();
                    }
                }
            }
            break;

            case value_S_PlayMode:
            {
                // Reset playback to forward loop, with priority over rotation.
                bool mode_changed = Read_encoder(EN_PB_Value, Sound[Sound_id].mode, 5, 0, 1);
                if (Read_pushbutton(EN_PB_Value))
                {
                    Sound[Sound_id].mode = LOOP_FWD;
                    mode_changed = Sound[Sound_id].mode != sound_before_edit.mode;
                }

                if (mode_changed)
                {
                    AudioNoInterrupts();
                    // Capture the banks referenced before preparing the edit.
                    uint8_t player_banks_before = 0;
                    for (uint8_t player_id = 0; player_id < PLAYERS; ++player_id)
                    {
                        player_banks_before |= Player[player_id].Get_tables_reference_mask();
                    }

                    // Check the updated preset against the tables prepared before this edit.
                    const Preset_struct candidate = Players_Manager.Build_Preset(Patch_id, Instrument_id, Patch_volume_gain(volume_patch));
                    const bool tables_matched_before = Audio_tables.Get_active_pointers(Instrument_id, candidate).bank_mask != 0;

                    const bool tables_rebuilt = S_Fill_tables(Instrument_id);

                    if (!tables_rebuilt)
                    {
                        Sound[Sound_id] = sound_before_edit;
                        Noclick_max = S_Calc_Noclick_max(Preset[Instrument_id].use_Wavetable);
                    }
                    const uint8_t active_bank_mask = tables_rebuilt ? Audio_tables.Get_active_pointers(Instrument_id, Preset[Instrument_id]).bank_mask : 0;

                    if (tables_rebuilt)
                    {
                        Players_Manager.Multicast_main_settings_editing(Patch_id, Instrument_id);
                    }

                    // Capture current and pending references before audio updates resume.
                    uint8_t player_banks_queued = 0;
                    for (uint8_t player_id = 0; player_id < PLAYERS; ++player_id)
                    {
                        player_banks_queued |= Player[player_id].Get_tables_reference_mask();
                    }

                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    Serial.print(F("AudioTables player refs, before: 0x"));
                    Serial.print(player_banks_before, HEX);
                    Serial.print(F(", queued: 0x"));
                    Serial.println(player_banks_queued, HEX);

                    // Report both checks after restoring audio interrupts.
                    Serial.print(F("AudioTables edit preset match, before: "));
                    Serial.print(tables_matched_before);
                    Serial.print(F(", after: "));
                    Serial.println(active_bank_mask != 0);

                    // Report the result after restoring audio interrupts.
                    if (tables_rebuilt)
                    {
                        Serial.print(F("AudioTables edit activated, bank mask: 0x"));
                        Serial.println(active_bank_mask, HEX);
                    }
                    else
                    {
                        Serial.println(F("AudioTables edit tables not activated"));
                    }

                    Display_Sound.Show_Play_mode_value(Instrument_id);

                    // Recheck the Sound edit status and refresh save-menu availability when it changes.
                    auto sound_original_0 = S_sound_original;
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (sound_original_0 != S_sound_original)
                    {
                        if (Lilla_state_0 != MIDI_LOOP)
                        {
                            S_Select_menu_elements();
                        }
                        Display_Sound.Show_SOUND_menu();
                    }

                    Serial.print("Change MODE: ");
                    Serial.println(Sound[Sound_id].mode);
                }
            }
            break;

            case value_S_Slide:
            {
                // Read both controls and give the reset button priority over rotation.
                result = Read_encoder_simple(EN_PB_Value);
                const bool reset_slide = Read_pushbutton(EN_PB_Value);

                if ((result != 0 || (reset_slide && Sound[Sound_id].slide != 0)) && (Sound[Sound_id].mode == LOOP_FWD || Sound[Sound_id].mode == LOOP_REV))
                {
                    // Reset slide or apply an increment based on its magnitude, clamped to the loop length.
                    const int limit = std::min(2000, static_cast<int>(Sound[Sound_id].B - Sound[Sound_id].A + 1));
                    const int current = Sound[Sound_id].slide;
                    const int magnitude = abs(current);
                    const int step = magnitude < 100 ? 1 : (magnitude < 500 ? 10 : 50);
                    Sound[Sound_id].slide = reset_slide ? 0 : constrain(current + result * step, -limit, limit);

                    // Publish the replacement tables before queuing the live edit; restore the Sound if preparation fails.
                    AudioNoInterrupts();
                    if (!S_Fill_tables(Instrument_id))
                    {
                        Sound[Sound_id] = sound_before_edit;
                    }
                    else
                    {
                        Players_Manager.Multicast_main_settings_editing(Patch_id, Instrument_id);
                    }

                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    // Refresh slide limits, selection and save-menu availability after the edit.
                    Noclick_max = S_Calc_Noclick_max(Preset[Instrument_id].use_Wavetable);
                    Display_Sound.Show_players_Pitch_max_value(Instrument_id);
                    Display_Sound.Show_Slide_value(Instrument_id);
                    Pointer_Sound.Display_pointer();
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (Lilla_state_0 != MIDI_LOOP)
                    {
                        S_Select_menu_elements();
                    }

                    Display_Sound.Show_SOUND_menu();
                }
            }
            break;

            case value_S_Noclick:
            {
                // Reset the crossfade to zero, with priority over rotation.
                result = Read_encoder_simple(EN_PB_Value);
                const bool reset_noclick = Read_pushbutton(EN_PB_Value);
                auto changed = false;

                if (result != 0 || reset_noclick)
                {
                    if (reset_noclick)
                    {
                        changed = Sound[Sound_id].Noclick != 0;
                        Sound[Sound_id].Noclick = 0;
                    }
                    else if (result == 1)
                    {
                        if (Sound[Sound_id].Noclick < Noclick_max)
                        {
                            if (Sound[Sound_id].Noclick >= 90)
                            {
                                Sound[Sound_id].Noclick += 10;
                            }
                            else if (Sound[Sound_id].Noclick >= 30)
                            {
                                Sound[Sound_id].Noclick += 4;
                            }
                            else
                            {
                                Sound[Sound_id].Noclick += 2;
                            }
                            changed = true;
                        }
                    }
                    else
                    {
                        if (Sound[Sound_id].Noclick > 0)
                        {
                            if (Sound[Sound_id].Noclick <= 30)
                            {
                                Sound[Sound_id].Noclick -= 2;
                            }
                            else if (Sound[Sound_id].Noclick <= 90)
                            {
                                Sound[Sound_id].Noclick -= 4;
                            }
                            else
                            {
                                Sound[Sound_id].Noclick -= 10;
                            }
                            changed = true;
                        }
                    }
                    if (changed)
                    {
                        // Publish the replacement tables before queuing the live edit; restore the Sound if preparation fails.
                        AudioNoInterrupts();
                        if (!S_Fill_tables(Instrument_id))
                        {
                            Sound[Sound_id] = sound_before_edit;
                            Noclick_max = S_Calc_Noclick_max(Preset[Instrument_id].use_Wavetable);
                        }
                        else
                        {
                            Players_Manager.Multicast_main_settings_editing(Patch_id, Instrument_id);
                        }
                        DS_sync_stereo_parameters();
                        AudioInterrupts();

                        S_sound_original = S_Verify_is_Sound_original(Sound_id);

                        Display_Sound.Show_Noclick_value(Instrument_id, true);
                        Display_Sound.Show_wave(Instrument_id);

                        // Recheck the Sound edit status and refresh save-menu availability when it changes.
                        int sound_original_0 = S_sound_original;
                        S_sound_original = S_Verify_is_Sound_original(Sound_id);
                        if (sound_original_0 != S_sound_original)
                        {
                            if (Lilla_state_0 != MIDI_LOOP)
                            {
                                S_Select_menu_elements();
                            }
                            Display_Sound.Show_SOUND_menu();
                        }
                    }
                }
            }
            break;
            }
        }
        break;
        }

        // Missing audio must not bypass Sound switching, Tools or the remaining main-loop controls.
        if (Lilla_state == SOUND_EDIT && !no_browser_audio && Preset[Instrument_id].active)
        {
            // Change trim speed
            if (Read_encoder(EN_PB_Step, trim_speed, 5, 0, 1))
            {
                S_trim_step = S_Calc_trim_step(trim_speed);
                Display_Sound.Show_Trim_step_value();
            }

            // Toggle TO/SLICE mode with the STEP encoder button.
            if (Read_pushbutton(EN_PB_Step))
            {
                slicing_mode = !slicing_mode;
                if (!slicing_mode)
                {
                    S_slicing_window = Sound[Sound_id].B - Sound[Sound_id].A + 1;
                }
                Display_Sound.Show_wave(Instrument_id);
            }

            // Change A
            result = Read_encoder_simple(EN_PB_From);
            if (result != 0)
            {
                uint32_t So_A_change = Sound[Sound_id].A;

                if (result == 1)
                {
                    if (slicing_mode)
                    {
                        if ((Sound[Sound_id].B - Sound[Sound_id].A + 1) >= (S_trim_step + minimum_snippet))
                        {
                            So_A_change = Sound[Sound_id].A + S_trim_step;
                        }
                        else
                        {
                            So_A_change = Sound[Sound_id].B - minimum_snippet + 1;
                        }
                    }

                    else
                    {
                        if ((Sound[Sound_id].A + S_slicing_window + S_trim_step) <= samples_in_file)
                        {
                            So_A_change = Sound[Sound_id].A + S_trim_step;
                        }
                        else
                        {
                            So_A_change = (samples_in_file - S_slicing_window);
                        }
                    }
                }

                else
                {
                    if (Sound[Sound_id].A >= S_trim_step)
                    {
                        So_A_change = Sound[Sound_id].A - S_trim_step;
                    }
                    else
                    {
                        So_A_change = 0;
                    }
                }

                // Limit the proposed slice to the available patch cache capacity.
                if (Lilla_state_0 != DIRECT_SAMPLING && slicing_mode && Sound[Sound_id].B - So_A_change + 1 > PATCH_CACHE_ARRAY_SAMPLES)
                {
                    So_A_change = Sound[Sound_id].B + 1 - PATCH_CACHE_ARRAY_SAMPLES;
                }

                if (So_A_change != Sound[Sound_id].A)
                {
                    Sound[Sound_id].A = So_A_change;

                    AudioNoInterrupts();
                    if (!slicing_mode) // slicing A-Samples
                    {
                        Sound[Sound_id].B = Sound[Sound_id].A + S_slicing_window - 1;
                    }
                    else if (Lilla_state_0 != DIRECT_SAMPLING && Sound[Sound_id].B - Sound[Sound_id].A + 1 > PATCH_CACHE_ARRAY_SAMPLES)
                    {
                        Sound[Sound_id].B = Sound[Sound_id].A + PATCH_CACHE_ARRAY_SAMPLES - 1;
                    }

                    if (trim_speed == 5)
                    {
                        S_trim_step = S_Calc_trim_step(5);
                    }

                    // Clamp the candidate crossfade before preparing the replacement bank.
                    Noclick_max = S_Calc_Noclick_max(((Sound[Sound_id].B - Sound[Sound_id].A + 1) <= BLOCK_MIN));
                    if (Sound[Sound_id].Noclick > Noclick_max)
                    {
                        Sound[Sound_id].Noclick = Noclick_max;
                    }

                    // Publish the replacement tables before queuing the live edit.
                    if (!S_Fill_tables(Instrument_id))
                    {
                        Sound[Sound_id] = sound_before_edit;
                        Noclick_max = S_Calc_Noclick_max(Preset[Instrument_id].use_Wavetable);
                    }
                    else
                    {
                        Players_Manager.Multicast_main_settings_editing(Patch_id, Instrument_id);
                    }

                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    Display_Sound.Show_players_Pitch_max_value(Instrument_id);
                    Display_Sound.Show_wave(Instrument_id);

                    // Recheck the Sound edit status and refresh save-menu availability when it changes.
                    int sound_original_0 = S_sound_original;
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (sound_original_0 != S_sound_original)
                    {
                        if (Lilla_state_0 != MIDI_LOOP)
                        {
                            S_Select_menu_elements();
                        }
                        Display_Sound.Show_SOUND_menu();
                    }
                }
            }

            // Set A = 0
            if (Read_pushbutton(EN_PB_From))
            {
                if (Sound[Sound_id].A != 0)
                {
                    Sound[Sound_id].A = 0;

                    AudioNoInterrupts();
                    if (!slicing_mode) // slicing A-Samples
                    {
                        Sound[Sound_id].B = Sound[Sound_id].A + S_slicing_window - 1;
                    }
                    else if (Lilla_state_0 != DIRECT_SAMPLING && Sound[Sound_id].B - Sound[Sound_id].A + 1 > PATCH_CACHE_ARRAY_SAMPLES)
                    {
                        Sound[Sound_id].B = Sound[Sound_id].A + PATCH_CACHE_ARRAY_SAMPLES - 1;
                    }
                    if (trim_speed == 5)
                    {
                        S_trim_step = S_Calc_trim_step(5);
                    }

                    // Clamp the candidate crossfade before preparing the replacement bank.
                    Noclick_max = S_Calc_Noclick_max(((Sound[Sound_id].B - Sound[Sound_id].A + 1) <= BLOCK_MIN));
                    if (Sound[Sound_id].Noclick > Noclick_max)
                    {
                        Sound[Sound_id].Noclick = Noclick_max;
                    }

                    // Publish the replacement tables before queuing the live edit.
                    if (!S_Fill_tables(Instrument_id))
                    {
                        Sound[Sound_id] = sound_before_edit;
                        Noclick_max = S_Calc_Noclick_max(Preset[Instrument_id].use_Wavetable);
                    }
                    else
                    {
                        Players_Manager.Multicast_main_settings_editing(Patch_id, Instrument_id);
                    }

                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    Display_Sound.Show_players_Pitch_max_value(Instrument_id);
                    Display_Sound.Show_wave(Instrument_id);

                    // Recheck the Sound edit status and refresh save-menu availability when it changes.
                    int sound_original_0 = S_sound_original;
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (sound_original_0 != S_sound_original)
                    {
                        if (Lilla_state_0 != MIDI_LOOP)
                        {
                            S_Select_menu_elements();
                        }
                        Display_Sound.Show_SOUND_menu();
                    }
                }
            }

            // Change B by rotating the TO encoder or extend it to the cache limit by pressing it.
            result = Read_encoder_simple(EN_PB_To);
            const bool trim_to_cache_end = Read_pushbutton(EN_PB_To);
            if (result != 0 || trim_to_cache_end)
            {
                uint32_t So_B_change;
                if (trim_to_cache_end)
                {
                    So_B_change = samples_in_file - 1;
                }
                else if (result == 1)
                {
                    if ((Sound[Sound_id].B + 1 + S_trim_step) <= samples_in_file)
                    {
                        So_B_change = Sound[Sound_id].B + S_trim_step;
                    }
                    else
                    {
                        So_B_change = samples_in_file - 1;
                    }
                }
                else
                {
                    if ((Sound[Sound_id].B - Sound[Sound_id].A + 1) >= (minimum_snippet + S_trim_step))
                    {
                        So_B_change = Sound[Sound_id].B - S_trim_step;
                    }
                    else
                    {
                        So_B_change = Sound[Sound_id].A + minimum_snippet - 1;
                    }
                }

                // Keep A unchanged and limit B to the patch cache capacity or the end of the file.
                if (Lilla_state_0 != DIRECT_SAMPLING && So_B_change - Sound[Sound_id].A + 1 > PATCH_CACHE_ARRAY_SAMPLES)
                {
                    So_B_change = Sound[Sound_id].A + PATCH_CACHE_ARRAY_SAMPLES - 1;
                }

                if (So_B_change != Sound[Sound_id].B)
                {
                    Sound[Sound_id].B = So_B_change;

                    AudioNoInterrupts();
                    if (trim_speed == 5)
                    {
                        S_trim_step = S_Calc_trim_step(5);
                    }

                    // Clamp the candidate crossfade before preparing the replacement bank.
                    Noclick_max = S_Calc_Noclick_max(((Sound[Sound_id].B - Sound[Sound_id].A + 1) <= BLOCK_MIN));
                    if (Sound[Sound_id].Noclick > Noclick_max)
                    {
                        Sound[Sound_id].Noclick = Noclick_max;
                    }

                    // Publish the replacement tables before queuing the live edit.
                    const bool tables_rebuilt = S_Fill_tables(Instrument_id);
                    if (!tables_rebuilt)
                    {
                        Sound[Sound_id] = sound_before_edit;
                        Noclick_max = S_Calc_Noclick_max(Preset[Instrument_id].use_Wavetable);
                    }

                    const uint8_t active_bank_mask = tables_rebuilt ? Audio_tables.Get_active_pointers(Instrument_id, Preset[Instrument_id]).bank_mask : 0;
                    const int edited_B = Preset[Instrument_id].B;

                    if (tables_rebuilt)
                    {
                        Players_Manager.Multicast_main_settings_editing(Patch_id, Instrument_id);
                    }

                    // Capture current and pending references before audio updates resume.
                    uint8_t player_banks_queued = 0;
                    for (uint8_t player_id = 0; player_id < PLAYERS; ++player_id)
                    {
                        player_banks_queued |= Player[player_id].Get_tables_reference_mask();
                    }

                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    // Report the trim result after restoring audio interrupts.
                    Serial.print(F("AudioTables trim B: "));
                    Serial.print(edited_B);
                    Serial.print(F(", ready: "));
                    Serial.print(tables_rebuilt && active_bank_mask != 0);
                    Serial.print(F(", bank: 0x"));
                    Serial.print(active_bank_mask, HEX);
                    Serial.print(F(", refs: 0x"));
                    Serial.println(player_banks_queued, HEX);

                    if (!slicing_mode)
                    {
                        S_slicing_window = Sound[Sound_id].B - Sound[Sound_id].A + 1;
                    }

                    Display_Sound.Show_players_Pitch_max_value(Instrument_id);
                    Display_Sound.Show_wave(Instrument_id);

                    // Recheck the Sound edit status and refresh save-menu availability when it changes.
                    int sound_original_0 = S_sound_original;
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    if (sound_original_0 != S_sound_original)
                    {
                        if (Lilla_state_0 != MIDI_LOOP)
                        {
                            S_Select_menu_elements();
                        }
                        Display_Sound.Show_SOUND_menu();
                    }
                }
            }

            if (Lilla_state_0 == DIRECT_SAMPLING)
            {
                if (Recording[recording].stereo)
                {
                    AudioNoInterrupts();
                    DS_sync_stereo_parameters();
                    AudioInterrupts();
                }
                if (Sound[Sound_id].A != sound_before_edit.A || Sound[Sound_id].B != sound_before_edit.B)
                {
                    Archive.Save_DS_edit(recording, Sound[Sound_id].A, Sound[Sound_id].B);
                }
            }
        }

        // Switch Sound or INSTRUMENT_EDIT
        for (auto Inst_id = 0; Inst_id < INSTRUMENTS; ++Inst_id)
        {
            if (Read_pushbutton(PB_Sound[Inst_id]))
            {
                if (Lilla_state_0 == DIRECT_SAMPLING)
                {
                    if (Inst_id < (Recording[recording].stereo ? 2 : 1))
                    {
                        DS_open_sound_edit(Inst_id);
                    }
                    continue;
                }
                if (Inst_id == Instrument_id)
                {
                    Lilla_state = INSTRUMENT_VCF;

                    Display_VCF.VCF_show_VCF_page(Patch_id, Instrument_id);

                    // pointer
                    Pointer_VCF.Set_pointer_to_FilterType();

                    Clear_UI_events();

                    // restore all LED
                    Performance_led_set.Restore_all_LED();
                }
                else if (Patch[Patch_id].Instrument[Inst_id].used)
                {
                    AudioNoInterrupts();
                    if (solo_flag)
                    {
                        solo_flag = false;
                        P_Update_all_maps_Instrument_for_notes();
                    }
                    DS_sync_stereo_parameters();
                    AudioInterrupts();

                    Instrument_id = Inst_id;
                    Sound_id = Get_sound_id(Patch_id, Instrument_id);

                    // Recompute source limits after returning to the selected Sound.
                    samples_in_file = Get_samples_in_raw_file(Sound[Sound_id].file);
                    Noclick_max = S_Calc_Noclick_max(((Sound[Sound_id].B - Sound[Sound_id].A + 1) <= BLOCK_MIN));
                    S_trim_step = S_Calc_trim_step(trim_speed);

                    Display_Sound.Show_SOUND_page(Patch_id, Instrument_id);

                    // Refresh the Sound menu and pointer after restoring the editor state.
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    S_Select_menu_elements(); // updates "SO_menu_max" used by encoder_menu
                    Display_Sound.Show_SOUND_menu();

                    // Restore the pointer within the selected Sound's visible fields and current menu.
                    Pointer_Sound.Restore_pointer(S_menu_max, Preset[Instrument_id].mode == LOOP_FWD || Preset[Instrument_id].mode == LOOP_REV);
                    S_pointer = Pointer_Sound.Get_pointer();

                    Performance_led_set.Restore_all_LED();

                    Display_Sound.Show_wave(Instrument_id);

                    Clear_UI_events();

                    // Report
                    Serial.print("Editing Instrument: ");
                    Serial.print(Instrument_id);
                    Print_Sound(Sound_id);
                }
                else
                {
                    char message[24];
                    snprintf(message, sizeof(message), "SOUND %u IS NOT USED", static_cast<unsigned int>(Inst_id + 1));
                    Show_popup_text_tight(message, "", ILI9341_WHITE, ILI9341_RED, 114);
                    delay(1000);
                    Show_popup_text_tight(message, "", ILI9341_BLACK, ILI9341_BLACK, 114);
                }
            }
        }

        // Switch verso un TOOL
        if (Read_pushbutton(PB_Tools))
        {
            if (Lilla_state_0 == DIRECT_SAMPLING)
            {
                DS_close_sound_edit();
            }
            TOOLS_pushbutton = true;
            Shifters_manager.Switch_led(LED_Tools, true);

            switch (Switches_manager.Get_value(SwitchTools))
            {
            case SwToolsMixer:
            {
                Switch_to_MIXER();
            }
            break;

            case SwToolsDelay:
            {
                S_Set_Sound_SOLO_OFF();
                Golive_DELAY_SETTINGS();
            }
            break;

            case SwToolsSetup:
            {
                S_Set_Sound_SOLO_OFF();
                Golive_SETUP();
            }
            break;

            case SwToolsTest:
            {
                S_Set_Sound_SOLO_OFF();
                Golive_MIDI_MONITOR();
            }
            break;
            }
        }

        // Switch Mode
        if (Switches_manager.Get_change(SwitchModes))
        {
            if (Lilla_state_0 == DIRECT_SAMPLING)
            {
                DS_close_sound_edit();
                switch (Switches_manager.Get_value(SwitchModes))
                {
                case SwModesLiveSampler:
                {
                    Switch_from_DIRECT_SAMPLING_to_LIVE_SAMPLING();
                }
                break;

                case SwModesPerformance:
                {
                    Switch_from_DIRECT_SAMPLING_to_PERFORMANCE();
                }
                break;

                case SwModesMidiLoop:
                {
                    Switch_from_DIRECT_SAMPLING_to_MIDI_LOOP();
                }
                break;

                default:
                    break;
                }
                return;
            }

            switch (Switches_manager.Get_value(SwitchModes))
            {
            case SwModesSampler:
            {
                S_Set_Sound_SOLO_OFF();
                Switch_to_DIRECT_SAMPLING();
            }
            break;

            case SwModesLiveSampler:
            {
                S_Set_Sound_SOLO_OFF();
                Switch_from_PERFORMANCE_to_LIVE_SAMPLING();
            }
            break;

            case SwModesPerformance:
            {
                S_Set_Sound_SOLO_OFF();
                Golive_with_PERFORMANCE(Patch_id);
            }
            break;

            case SwModesMidiLoop:
            {
                S_Set_Sound_SOLO_OFF();

                if (Lilla_state_0 == MIDI_LOOP)
                {
                    Golive_with_MIDI_LOOP(false);
                }
                else
                {
                    Switch_from_PERFORMANCE_to_MIDI_LOOP();
                }
            }
            break;
            }
        }
    }

#pragma endregion // SOUND_EDIT

#pragma region

    // *************************************************************
    // *****************      INSTRUMENT_VCF     *******************
    // *************************************************************
    if (Lilla_state == INSTRUMENT_VCF)
    {
        // Change volume_patch
        if (Read_encoder(EN_PB_LineOutVol, volume_patch, PATCH_VOLUME_MAX, 0, 1))
        {
            // Publish the line-output volume to all presets and active players.
            AudioNoInterrupts();
            Players_Manager.Update_all_Preset_volume(Patch_id, Patch_volume_gain(volume_patch));
            Players_Manager.Broadcast_volume();
            AudioInterrupts();

            if (Lilla_state_0 == LIVE_SAMPLING)
            {
                Display_Common.P_Patch_volume_value(true); // true: YELLOW
            }
        }

        // Move pointer
        result = Read_encoder_simple(EN_PB_Select);
        if (result != 0)
        {
            Pointer_VCF.Move_pointer(result);

            Clear_UI_events();
        }

        // Change values
        switch (Pointer_VCF.Get_VCF_value_name())
        {
        case value_VCF_Menu:
        {
            if (Read_pushbutton(EN_PB_Select))
            {
                if (Lilla_state_0 == PERFORMANCE)
                {
                    S_Set_Sound_SOLO_OFF();
                    Golive_with_PERFORMANCE(Patch_id);
                }
                else if (Lilla_state_0 == MIDI_LOOP)
                {
                    S_Set_Sound_SOLO_OFF();
                    Golive_with_MIDI_LOOP(false);
                }
                else if (Lilla_state_0 == LIVE_SAMPLING)
                {
                    Golive_with_LIVE_SAMPLING();
                }
            }
        }
        break;

        case value_VCF_Gain_Volume:
        {
            // Volume
            if (Lilla_state_0 == LIVE_SAMPLING)
            {
                if (Read_encoder(EN_PB_Value, volume_patch, PATCH_VOLUME_MAX, 0, 1))
                {
                    // Publish the line-output volume to all presets and active players.
                    AudioNoInterrupts();
                    Players_Manager.Update_all_Preset_volume(Patch_id, Patch_volume_gain(volume_patch));
                    Players_Manager.Broadcast_volume();
                    AudioInterrupts();

                    if (Lilla_state_0 == LIVE_SAMPLING)
                    {
                        Display_Common.P_Patch_volume_value(true); // true: YELLOW
                    }
                }
            }

            // Gain
            else
            {
                if (Read_encoder(EN_PB_Value, Sound[Sound_id].gain, 40, 0, 1))
                {
                    // Publish the edited gain to the instrument preset and its active players.
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_volume(Patch_id, Instrument_id, Patch_volume_gain(volume_patch));
                    Players_Manager.Multicast_volume_for_instrument_edit(Instrument_id);
                    AudioInterrupts();

                    Display_VCF.VCF_show_sound_gain_value(Sound_id);
                }

                // Solo
                if (Read_pushbutton(EN_PB_Value))
                {
                    AudioNoInterrupts();
                    Players_Manager.Release_all_players_for_instrument_solo(Instrument_id);
                    S_Map_one_Instrument_for_all_notes(Instrument_id);
                    AudioInterrupts();

                    Display_VCF.VCF_show_solo_value();
                }
            }
        }
        break;

        case value_VCF_FilterType:
        {
            auto &filter = Patch[Patch_id].Instrument[Instrument_id].Filter;
            int selection = filter.use ? filter.type + 1 : 0;
            if (Read_encoder(EN_PB_Value, selection, 4, 0, 1))
            {
                filter.use = selection != 0;
                if (selection != 0)
                {
                    filter.type = selection - 1;
                }
                if (Lilla_state_0 == LIVE_SAMPLING)
                {
                    Patch[Patch_id].Instrument[1].Filter.use = Patch[Patch_id].Instrument[0].Filter.use;
                    Patch[Patch_id].Instrument[1].Filter.type = Patch[Patch_id].Instrument[0].Filter.type;

                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_IF(Patch_id, 0);
                    Players_Manager.Update_Preset_IF(Patch_id, 1);
                    Players_Manager.Multicast_IF_update_filter_type(0);
                    Players_Manager.Multicast_IF_update_filter_type(1);
                    AudioInterrupts();
                }
                else
                {
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_IF(Patch_id, Instrument_id);
                    Players_Manager.Multicast_IF_update_filter_type(Instrument_id);
                    AudioInterrupts();
                }

                Display_VCF.VCF_show_filter_type_value(Instrument_id);
            }

            // Exclude VCF
            else if (Read_pushbutton(EN_PB_Value) || Read_pushbutton(EN_PB_Select))
            {
                Macro_VCF_filter_on_none();
                Display_VCF.VCF_show_filter_type_value(Instrument_id);
            }
        }
        break;

        case value_VCF_Cutoff:
        {
            int cutoff = VCF_cutoff_index(Patch[Patch_id].Instrument[Instrument_id].Filter.pivot);
            if (Read_encoder(EN_PB_Value, cutoff, LPF_MAX, 0, 1))
            {
                Patch[Patch_id].Instrument[Instrument_id].Filter.pivot = VCF_CUTOFF_TABLE_BASE + cutoff;

                AudioNoInterrupts();
                Players_Manager.Update_Preset_IF(Patch_id, Instrument_id);
                if (Preset[Instrument_id].Filter.use == 1)
                {
                    Players_Manager.Multicast_IF_pivot(Instrument_id);
                }

                // Mirror the cutoff edit to the other Live Sampler channel.
                if (Lilla_state_0 == LIVE_SAMPLING)
                {
                    Patch[Patch_id].Instrument[1].Filter.pivot = Patch[Patch_id].Instrument[0].Filter.pivot;
                    Instrument_id = 1;

                    Players_Manager.Update_Preset_IF(Patch_id, Instrument_id);
                    if (Preset[Instrument_id].Filter.use == 1)
                    {
                        Players_Manager.Multicast_IF_pivot(Instrument_id);
                    }

                    Instrument_id = 0;
                }
                AudioInterrupts();

                Display_VCF.VCF_show_cutoff_value(Instrument_id);
            }
        }
        break;

        case value_VCF_Resonance:
        {
            if (Read_encoder(EN_PB_Value, Patch[Patch_id].Instrument[Instrument_id].Filter.resonance, 40, 0, 1))
            {
                AudioNoInterrupts();
                Players_Manager.Update_IF_resonance(Patch_id, Instrument_id);
                if (Lilla_state_0 == LIVE_SAMPLING)
                {
                    Patch[Patch_id].Instrument[1].Filter.resonance = Patch[Patch_id].Instrument[0].Filter.resonance;
                    Instrument_id = 1;
                    Players_Manager.Update_IF_resonance(Patch_id, Instrument_id);
                    Instrument_id = 0;
                }
                AudioInterrupts();

                Display_VCF.VCF_show_resonance_value(Instrument_id);
            }
        }
        break;

        case value_VCF_LfoModulationType:
        {
            if (Read_encoder(EN_PB_Value, Patch[Patch_id].Instrument[Instrument_id].Filter.modulation, 4, 0, 1))
            {
                if (Lilla_state_0 == LIVE_SAMPLING)
                {
                    Patch[Patch_id].Instrument[1].Filter.modulation = Patch[Patch_id].Instrument[0].Filter.modulation;

                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_IF_modulation(Patch_id, 0);
                    Players_Manager.Update_Preset_IF_modulation(Patch_id, 1);
                    AudioInterrupts();
                }
                else
                {
                    AudioNoInterrupts();
                    Players_Manager.Update_Preset_IF_modulation(Patch_id, Instrument_id);
                    AudioInterrupts();
                }

                Display_VCF.VCF_show_LFO_modulation_source(Instrument_id);
            }

            // Exclude VCF
            else if (Read_pushbutton(EN_PB_Value) || Read_pushbutton(EN_PB_Select))
            {
                Macro_VCF_modulation_none();
                Display_VCF.VCF_show_LFO_modulation_source(Instrument_id);
            }
        }
        break;

        case value_VCF_LfoModFreqTime:
        {
            if (Read_encoder(EN_PB_Value, Patch[Patch_id].Instrument[Instrument_id].Filter.frequency_time, 40, 0, 1))
            {
                AudioNoInterrupts();
                Players_Manager.Update_Preset_IF(Patch_id, Instrument_id);
                if ((Preset[Instrument_id].Filter.use == 1) && (Preset[Instrument_id].Filter.modulation > 0) && (Preset[Instrument_id].Filter.periodic == 1))
                {
                    Players_Manager.Multicast_IF_frequency_filter(Instrument_id);
                }

                // Mirror the filter modulation timing to the other Live Sampler channel.
                if (Lilla_state_0 == LIVE_SAMPLING)
                {
                    Patch[Patch_id].Instrument[1].Filter.frequency_time = Patch[Patch_id].Instrument[0].Filter.frequency_time;
                    Instrument_id = 1;
                    Players_Manager.Update_Preset_IF(Patch_id, Instrument_id);
                    if ((Preset[Instrument_id].Filter.use == 1) && (Preset[Instrument_id].Filter.modulation > 0) && (Preset[Instrument_id].Filter.periodic == 1))
                    {
                        Players_Manager.Multicast_IF_frequency_filter(Instrument_id);
                    }

                    Instrument_id = 0;
                }
                AudioInterrupts();

                Display_VCF.VCF_show_LFO_freq_time(Instrument_id);
            }
        }
        break;

        case value_VCF_LfoModDepth:
        {
            if (Read_encoder(EN_PB_Value, Patch[Patch_id].Instrument[Instrument_id].Filter.index, 20, 0, 1))
            {
                AudioNoInterrupts();
                Players_Manager.Update_Preset_IF_index(Patch_id, Instrument_id);

                // Mirror the modulation depth to the other Live Sampler channel.
                if (Lilla_state_0 == LIVE_SAMPLING)
                {
                    Patch[Patch_id].Instrument[1].Filter.index = Patch[Patch_id].Instrument[0].Filter.index;
                    Instrument_id = 1;
                    Players_Manager.Update_Preset_IF_index(Patch_id, Instrument_id);
                    Instrument_id = 0;
                }
                AudioInterrupts();

                Display_VCF.VCF_show_LFO_modulation_depth(Instrument_id);
            }
        }
        break;

        default:
            break;
        }

        // Switch Sound or INSTRUMENT_EDIT
        if (Lilla_state_0 == PERFORMANCE)
        {
            for (auto Inst_id = 0; Inst_id < INSTRUMENTS; ++Inst_id)
            {
                if (Read_pushbutton(PB_Sound[Inst_id]))
                {
                    if (Inst_id == Instrument_id)
                    {
                        S_Set_Sound_SOLO_OFF();
                        Golive_with_PERFORMANCE(Patch_id);
                    }

                    else if (Patch[Patch_id].Instrument[Inst_id].used)
                    {
                        AudioNoInterrupts();
                        if (solo_flag)
                        {
                            solo_flag = false;
                            P_Update_all_maps_Instrument_for_notes();
                        }
                        AudioInterrupts();

                        Instrument_id = Inst_id;

                        Lilla_state = SOUND_EDIT;

                        Sound_id = Get_sound_id(Patch_id, Instrument_id);

                        // Prepare source and trimming limits before entering Sound editing.
                        samples_in_file = Get_samples_in_raw_file(Sound[Sound_id].file);
                        Noclick_max = S_Calc_Noclick_max(Preset[Instrument_id].use_Wavetable);
                        S_trim_step = S_Calc_trim_step(trim_speed);

                        S_flash_first = Get_next_raw_file_in_flash(-1);
                        S_sd_files = SdSoundSource::Catalog_count();

                        Display_Sound.Show_SOUND_page(Patch_id, Instrument_id);

                        S_sound_original = S_Verify_is_Sound_original(Sound_id);
                        S_Select_menu_elements();
                        Display_Sound.Show_SOUND_menu(); // displays the menu and updates "SO_menu_max" used by encoder_menu

                        // Select RETURN when entering SOUND_EDIT.
                        Pointer_Sound.Set_pointer_to_first_menu_element();
                        S_pointer = Pointer_Sound.Get_pointer();
                        Pointer_Sound.Display_pointer();

                        Performance_led_set.Restore_all_LED();

                        Display_Sound.Show_wave(Instrument_id);

                        Clear_UI_events();
                    }

                    else
                    {
                        char message[24];
                        snprintf(message, sizeof(message), "SOUND %u IS NOT USED", static_cast<unsigned int>(Inst_id + 1));
                        Show_popup_text_tight(message, "", ILI9341_WHITE, ILI9341_RED, 114);
                        delay(1000);
                        Show_popup_text_tight(message, "", ILI9341_BLACK, ILI9341_BLACK, 114);
                    }
                }
            }
        }

        else if (Lilla_state_0 == LIVE_SAMPLING)
        {
            if (LS_stereo)
            {
                // VCF left channel
                if (Read_pushbutton(PB_S1))
                {
                    if (Instrument_id == 0)
                    {
                        LS_instrument = 0;        // Left
                        LS_sound_id = SOUNDS_MAX; // Left
                        Golive_with_LIVE_SAMPLING();
                    }

                    else
                    {
                        Instrument_id = 0;
                        Sound_id = SOUNDS_MAX;

                        Display_VCF.VCF_show_VCF_page(Patch_id, Instrument_id);

                        // restore LED
                        Performance_led_set.Restore_all_LED();
                    }
                }

                // VCF right channel
                if (Read_pushbutton(PB_S2))
                {
                    if (Instrument_id == 1)
                    {
                        LS_instrument = 1;            // Right
                        LS_sound_id = SOUNDS_MAX + 1; // Right
                        Golive_with_LIVE_SAMPLING();
                    }

                    else
                    {
                        Instrument_id = 1;
                        Sound_id = SOUNDS_MAX + 1;
                        Display_VCF.VCF_show_VCF_page(Patch_id, Instrument_id);

                        // restore LED
                        Performance_led_set.Restore_all_LED();
                    }
                }
            }

            else
            {
                // VCF left channel
                if (Read_pushbutton(PB_S1))
                {
                    Golive_with_LIVE_SAMPLING();
                }

                // VCF right channel
                else if (Read_pushbutton(PB_S2))
                {
                    Golive_with_LIVE_SAMPLING();
                }
            }
        }

        else if (Lilla_state_0 == MIDI_LOOP)
        {
            for (auto Inst_id = 0; Inst_id < INSTRUMENTS; ++Inst_id)
            {
                if (Read_pushbutton(PB_Sound[Inst_id]))
                {
                    if (Inst_id == Instrument_id)
                    {
                        S_Set_Sound_SOLO_OFF();
                        Golive_with_MIDI_LOOP(false);
                    }

                    else if (Patch[Patch_id].Instrument[Inst_id].used)
                    {
                        AudioNoInterrupts();
                        if (solo_flag)
                        {
                            solo_flag = false;
                            P_Update_all_maps_Instrument_for_notes();
                        }
                        AudioInterrupts();

                        Instrument_id = Inst_id;

                        Lilla_state = SOUND_EDIT;

                        Sound_id = Get_sound_id(Patch_id, Instrument_id);

                        // Prepare source and trimming limits before entering Sound editing.
                        samples_in_file = Get_samples_in_raw_file(Sound[Sound_id].file);
                        Noclick_max = S_Calc_Noclick_max(Preset[Instrument_id].use_Wavetable);
                        S_trim_step = S_Calc_trim_step(trim_speed);

                        S_flash_first = Get_next_raw_file_in_flash(-1);
                        S_sd_files = SdSoundSource::Catalog_count();

                        Display_Sound.Show_SOUND_page(Patch_id, Instrument_id);

                        S_sound_original = S_Verify_is_Sound_original(Sound_id);
                        S_Select_menu_elements();
                        Display_Sound.Show_SOUND_menu(); // displays the menu and updates "SO_menu_max" used by encoder_menu

                        // Select RETURN when entering SOUND_EDIT.
                        Pointer_Sound.Set_pointer_to_first_menu_element();
                        S_pointer = Pointer_Sound.Get_pointer();
                        Pointer_Sound.Display_pointer();

                        Performance_led_set.Restore_all_LED();

                        Display_Sound.Show_wave(Instrument_id);

                        Clear_UI_events();
                    }

                    else
                    {
                        char message[24];
                        snprintf(message, sizeof(message), "SOUND %u IS NOT USED", static_cast<unsigned int>(Inst_id + 1));
                        Show_popup_text_tight(message, "", ILI9341_WHITE, ILI9341_RED, 114);
                        delay(1000);
                        Show_popup_text_tight(message, "", ILI9341_BLACK, ILI9341_BLACK, 114);
                    }
                }
            }
        }

        // Switch verso un TOOL
        if (Read_pushbutton(PB_Tools))
        {
            TOOLS_pushbutton = true;
            Shifters_manager.Switch_led(LED_Tools, true);

            switch (Switches_manager.Get_value(SwitchTools))
            {
            case SwToolsMixer:
            {
                Switch_to_MIXER();
            }
            break;

            case SwToolsDelay:
            {
                if (Lilla_state_0 == PERFORMANCE)
                {
                    S_Set_Sound_SOLO_OFF();
                }
                else // Lilla_state_0 == LIVE_SAMPLING
                {
                    if (Delay_values.instrument_route[0] || Delay_values.instrument_route[1])
                    {
                        Delay_values.instrument_route[0] = true;
                        Delay_values.instrument_route[1] = true;
                    }
                }

                Golive_DELAY_SETTINGS();
            }
            break;

            case SwToolsSetup:
            {
                Golive_SETUP();
            }
            break;

            case SwToolsTest:
            {
                Golive_MIDI_MONITOR();
            }
            break;
            }
        }

        // Switch Mode
        if (Switches_manager.Get_change(SwitchModes))
        {
            switch (Switches_manager.Get_value(SwitchModes))
            {
            case SwModesSampler:
            {
                if (Lilla_state_0 == PERFORMANCE)
                {
                    S_Set_Sound_SOLO_OFF();
                    Switch_to_DIRECT_SAMPLING();
                }
                else // Lilla_state_0 == LIVE_SAMPLING
                {
                    Switch_from_LIVE_SAMPLING_to_DIRECT_SAMPLING();
                }
            }
            break;

            case SwModesLiveSampler:
            {
                if (Lilla_state_0 == PERFORMANCE)
                {
                    S_Set_Sound_SOLO_OFF();
                    Switch_from_PERFORMANCE_to_LIVE_SAMPLING();
                }
                else // Lilla_state_0 == LIVE_SAMPLING
                {
                    Golive_with_LIVE_SAMPLING();
                }
            }
            break;

            case SwModesPerformance:
            {
                if (Lilla_state_0 == PERFORMANCE)
                {
                    // S_Set_Sound_SOLO_OFF();
                    // Golive_with_PERFORMANCE(Patch_id);
                }

                else
                {
                    Switch_from_LIVE_SAMPLING_to_PERFORMANCE();
                }
            }
            break;

            case SwModesMidiLoop:
            {
                S_Set_Sound_SOLO_OFF();
                Switch_from_PERFORMANCE_to_MIDI_LOOP();
            }
            break;
            }
        }
    } // end INSTRUMENT_VCF

#pragma endregion // INSTRUMENT_VCF

#pragma region Mixer [rgba(136, 141, 112, 0.19)]

    // *************************************************************
    // ********************        MIXER      **********************
    // *************************************************************
    if (Lilla_state == MIXER)
    {
        if (Lilla_state_0 == PERFORMANCE || (Lilla_state_0 == DIRECT_SAMPLING && DS_state == DS_waiting_state) || Lilla_state_0 == LIVE_SAMPLING)
        {
            if (Read_encoder(EN_PB_LineOutVol, volume_patch, PATCH_VOLUME_MAX, 0, 1))
            {
                // Publish the line-output volume to all presets and active players.
                AudioNoInterrupts();
                Players_Manager.Update_all_Preset_volume(Patch_id, Patch_volume_gain(volume_patch));
                Players_Manager.Broadcast_volume();
                AudioInterrupts();
            }
        }

        // Move pointer
        result = Read_encoder_simple(EN_PB_Select);
        if (result != 0)
        {
            Pointer_Mixer.Move_pointer(result);
            MX_local_pointer = Pointer_Mixer.Get_pointer();

            Clear_UI_events();

            // Resolve the instrument and Sound represented by the selected mixer source.
            Instrument_id = (MX_local_pointer.source < LINE_IN_source ? MX_local_pointer.source : 0);
            Sound_id = Get_sound_id(Patch_id, Instrument_id);
        }

        // Edit the selected parameter directly, without a source-selection level.
        {
            switch (MX_local_pointer.element)
            {
            case value_MX_Mute:
            {
                // Decode the requested mute state while respecting solo and sampler restrictions.
                const int rotation = Read_encoder_simple(EN_PB_Value);
                const bool pressed = Read_pushbutton(EN_PB_Value);
                const bool requested = pressed ? !MX_mute[MX_local_pointer.source] : rotation > 0;
                const bool mute_allowed = MX_Mute_allowed(MX_local_pointer.source, Patch_id == PATCHES_MAX && Lilla_state_0 == DIRECT_SAMPLING, solo_flag ? S_solo_instrument : -1);
                const bool next_mute = mute_allowed && requested;

                if ((pressed || rotation != 0) && next_mute != MX_mute[MX_local_pointer.source])
                {
                    MX_mute[MX_local_pointer.source] = next_mute;

                    if (MX_local_pointer.source == LINE_IN_source)
                    {
                        AudioNoInterrupts();
                        MX_Apply_routing(Players_Manager, MAIN_mixer_out_L, MAIN_mixer_out_R, PWM_mixer_out_L, PWM_mixer_out_R);
                        AudioInterrupts();
                    }
                    else
                    {
                        // Apply mute to queued and active notes, or restore the saved gain when unmuting.
                        AudioNoInterrupts();
                        Players_Manager.Update_Preset_volume(Patch_id, Instrument_id, Patch_volume_gain(volume_patch));
                        if (next_mute)
                        {
                            Players_Manager.Stop_instrument(Patch_id, Instrument_id);
                        }
                        else
                        {
                            Players_Manager.Multicast_volume_for_instrument_edit(Instrument_id);
                        }
                        AudioInterrupts();
                    }

                    Display_Mixer.MX_source_values_edit(MX_local_pointer.source);
                }
            }
            break;

            case value_MX_Gain:
            {
                if (MX_local_pointer.source == LINE_IN_source)
                {
                    if (Read_encoder(EN_PB_Value, Line_in_gain, 15, 0, 1))
                    {
                        Audio_shield.lineInLevel(Line_in_gain);

                        Display_Mixer.MX_source_values_edit(LINE_IN_source);
                    }
                }
                else
                {
                    if (Read_encoder(EN_PB_Value, Sound[Sound_id].gain, 40, 0, 1))
                    {
                        // Publish the edited gain to the instrument preset and its active players.
                        AudioNoInterrupts();
                        Players_Manager.Update_Preset_volume(Patch_id, Instrument_id, Patch_volume_gain(volume_patch));
                        Players_Manager.Multicast_volume_for_instrument_edit(Instrument_id);
                        AudioInterrupts();

                        Display_Mixer.MX_source_values_edit(Instrument_id);
                    }
                }
            }
            break;

            case value_MX_Pan:
            {
                if (MX_local_pointer.source != LINE_IN_source)
                {
                    if (Read_encoder(EN_PB_Value, Sound[Sound_id].pan, 16, -16, 1))
                    {
                        // Publish the edited pan to the preset and its active players.
                        AudioNoInterrupts();
                        Players_Manager.Update_Preset_pan(Patch_id, Instrument_id);
                        Players_Manager.Multicast_pan(Instrument_id);
                        AudioInterrupts();

                        Display_Mixer.MX_source_values_edit(Instrument_id);
                    }
                    else if (Read_pushbutton(EN_PB_Value))
                    {
                        Sound[Sound_id].pan = 0;

                        // Publish the edited pan to the preset and its active players.
                        AudioNoInterrupts();
                        Players_Manager.Update_Preset_pan(Patch_id, Instrument_id);
                        Players_Manager.Multicast_pan(Instrument_id);
                        AudioInterrupts();

                        Display_Mixer.MX_source_values_edit(Instrument_id);
                    }
                }
            }
            break;

            case value_MX_Lineout:
            {
                // Decode the main-output request independently of the prelisten route.
                const int rotation = Read_encoder_simple(EN_PB_Value);
                const bool pressed = Read_pushbutton(EN_PB_Value);
                const bool enabled = (MX_routing_source[MX_local_pointer.source] & 2u) != 0;
                const bool requested = pressed ? !enabled : (rotation > 0);

                if ((pressed || rotation != 0) && requested != enabled)
                {
                    AudioNoInterrupts();
                    MX_routing_source[MX_local_pointer.source] = (MX_routing_source[MX_local_pointer.source] & 1u) | (requested ? 2u : 0u);
                    MX_Apply_routing(Players_Manager, MAIN_mixer_out_L, MAIN_mixer_out_R, PWM_mixer_out_L, PWM_mixer_out_R);
                    AudioInterrupts();

                    // Refresh routing-dependent menu entries and the edited mixer source.
                    S_Select_menu_elements();
                    Display_Mixer.MX_source_values_edit(MX_local_pointer.source);
                }
            }
            break;

            case value_MX_Monitor:
            {
                // Decode the prelisten request before applying the exclusive source selection.
                const int rotation = Read_encoder_simple(EN_PB_Value);
                const bool pressed = Read_pushbutton(EN_PB_Value);
                const bool enabled = (MX_routing_source[MX_local_pointer.source] & 1u) != 0;
                const bool requested = pressed ? !enabled : (rotation > 0);

                if ((pressed || rotation != 0) && requested != enabled)
                {
                    AudioNoInterrupts();
                    MX_Select_prelisten(MX_local_pointer.source, requested);
                    MX_Apply_routing(Players_Manager, MAIN_mixer_out_L, MAIN_mixer_out_R, PWM_mixer_out_L, PWM_mixer_out_R);
                    AudioInterrupts();

                    // Refresh all mixer sources after changing the routing configuration.
                    S_Select_menu_elements();
                    for (int source = 0; source < MX_sources; ++source)
                    {
                        Display_Mixer.MX_source_values(source, source == MX_local_pointer.source);
                    }
                }
            }
            break;

            default:
                break;
            }
        }

        // Switch verso un TOOL
        if (Switches_manager.Get_change(SwitchTools))
        {
            switch (Switches_manager.Get_value(SwitchTools))
            {
            case SwToolsMixer:
                break;

            case SwToolsDelay:
            {
                Golive_DELAY_SETTINGS();
            }
            break;

            case SwToolsSetup:
            {
                Golive_SETUP();
            }
            break;

            case SwToolsTest:
            {
                Golive_MIDI_MONITOR();
            }
            break;
            }
        }

        // Switch Mode
        if (Read_pushbutton(PB_Tools))
        {
            TOOLS_pushbutton = false;
            Shifters_manager.Switch_led(LED_Tools, false);

            switch (Switches_manager.Get_value(SwitchModes))
            {
            case SwModesSampler:
            {
                switch (Lilla_state_0)
                {
                case PERFORMANCE:
                    Switch_to_DIRECT_SAMPLING();
                    break;

                case DIRECT_SAMPLING:
                    Lilla_state = DIRECT_SAMPLING;

                    Display_Sampler.DS_page_upper();
                    Display_Sampler.DS_page_lower(recording);

                    // Menu
                    DS_define_menu();
                    Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

                    // Pointer
                    Pointer_Sampler.Set_pointer_to_first_menu_element();
                    DS_local_pointer = Pointer_Sampler.Get_pointer();

                    // Display the VU meter
                    Display_Sampler.DS_bar(0, 0);
                    Display_Sampler.DS_bar(1, 0);

                    Clear_UI_events();
                    break;

                case LIVE_SAMPLING:
                    Switch_from_LIVE_SAMPLING_to_DIRECT_SAMPLING();
                    break;

                default:
                    PRINT_ERROR(F("Switch MISSING! "));
                    break;
                }
            }
            break;

            case SwModesLiveSampler:
            {
                switch (Lilla_state_0)
                {
                case PERFORMANCE:
                    Switch_from_PERFORMANCE_to_LIVE_SAMPLING();
                    break;

                case DIRECT_SAMPLING:
                    Switch_from_DIRECT_SAMPLING_to_LIVE_SAMPLING();
                    break;

                case LIVE_SAMPLING:
                    LS_refresh_LS_page();
                    break;

                default:
                    PRINT_ERROR(F("Switch MISSING! "));
                    break;
                }
            }
            break;

            case SwModesPerformance:
            {
                switch (Lilla_state_0)
                {
                case PERFORMANCE:
                    Golive_with_PERFORMANCE(Patch_id);
                    break;

                case DIRECT_SAMPLING:
                    Switch_from_DIRECT_SAMPLING_to_PERFORMANCE();
                    break;

                case LIVE_SAMPLING:
                    Switch_from_LIVE_SAMPLING_to_PERFORMANCE();
                    break;

                default:
                    PRINT_ERROR(F("Switch MISSING! "));
                    break;
                }
            }
            break;

            case SwModesMidiLoop:
            {
                switch (Lilla_state_0)
                {
                case PERFORMANCE:
                    Switch_from_PERFORMANCE_to_MIDI_LOOP();
                    break;

                case DIRECT_SAMPLING:
                    Switch_from_DIRECT_SAMPLING_to_MIDI_LOOP();
                    break;

                case LIVE_SAMPLING:
                    Switch_from_LIVE_SAMPLING_to_MIDI_LOOP();
                    break;

                case MIDI_LOOP:
                    Golive_with_MIDI_LOOP(false);
                    break;

                default:
                    PRINT_ERROR(F("Switch MISSING! "));
                    break;
                }
            }
            break;
            }
        }
    }

#pragma endregion // MIXER

#pragma region Delay [rgba(166, 186, 221, 0.25)]

    // *************************************************************
    // ********************   DELAY_SETTINGS  **********************
    // *************************************************************
    if (Lilla_state == DELAY_SETTINGS && Lilla_state_0 != DIRECT_SAMPLING)
    {
        // Change Patch VOLUME
        if (Read_encoder(EN_PB_LineOutVol, volume_patch, PATCH_VOLUME_MAX, 0, 1))
        {
            // Publish the line-output volume to all presets and active players.
            AudioNoInterrupts();
            Players_Manager.Update_all_Preset_volume(Patch_id, Patch_volume_gain(volume_patch));
            Players_Manager.Broadcast_volume();
            AudioInterrupts();

            Display_Common.P_Patch_volume_value(true);
        }

        // Move pointer
        result = Read_encoder_simple(EN_PB_Select);
        if (result != 0)
        {
            Pointer_Delay.Move_pointer(result);
            DELAY_local_pointer = Pointer_Delay.Get_element_name();

            Clear_UI_events();
        }

        // Change values
        switch (DELAY_local_pointer)
        {
        case value_DELAY_Feedback:
            if (D_Read_value(LOOP_GAIN))
            {
                Display_Delay.D_feedback();
            }
            break;

        case value_DELAY_Compressor:
            if (D_Read_value(DELAY_THRESHOLD))
            {
                Display_Delay.D_feedback_compressor();
            }
            break;

        case value_DELAY_Delay_time:
            if (D_Read_value(SAMPLES))
            {
                Display_Delay.D_delay_time();
                Display_Delay.D_delay_time_LR(); // The shorter base time may also reduce the stereo offset.
            }
            break;

        case value_DELAY_Delay_time_LR:
            if (D_Read_value(SAMPLES_LR))
            {
                Display_Delay.D_delay_time_LR();
            }
            break;

        case value_DELAY_Lpf_cutoff:
            if (D_Read_value(FEEDBACK_CUTOFF))
            {
                Display_Delay.D_feedback_lpf();
            }
            break;

        case value_DELAY_Modulation_source:
            if (D_Read_value(MODULATION_SOURCE))
            {
                Display_Delay.D_modulation_source();
            }
            else if (Read_pushbutton(EN_PB_Value))
            {
                D_Set_value(MODULATION_SOURCE, 0); // Cancel any pending source selection before displaying NONE.
                Display_Delay.D_modulation_source();
            }
            break;

        case value_DELAY_Modulation_frequency:
            if (D_Read_value(MODULATION_FREQUENCY))
            {
                Display_Delay.D_modulation_frequency();
            }
            break;

        case value_DELAY_Modulation_depth:
            if (D_Read_value(MODULATION_DEPTH))
            {
                Display_Delay.D_modulation_depth();
            }
            else if (Read_pushbutton(EN_PB_Value))
            {
                D_Set_value(MODULATION_DEPTH, 0); // Fade toward zero depth through the shared transition manager.
                Display_Delay.D_modulation_depth();
            }
            break;

        case value_DELAY_Modulation_phase_LR:
            if (D_Read_value(MODULATION_PHASE_LR))
            {
                Display_Delay.D_modulation_phase_LR();
            }
            else if (Read_pushbutton(EN_PB_Value))
            {
                D_Set_value(MODULATION_PHASE_LR, 0);
                Display_Delay.D_modulation_phase_LR();
            }
            break;

        default:
            break;
        }

        // Toggle requested routing bits; the audio callback updates every affected voice.
        for (auto Inst_id = 0; Inst_id < INSTRUMENTS; ++Inst_id)
        {
            if (Read_pushbutton(PB_Sound[Inst_id]))
            {
                const int route = Delay_manager.Get_value(INSTRUMENT_ROUTE);
                const int next_route = Lilla_state_0 == LIVE_SAMPLING ? ((route & 3) != 0 ? route & ~3 : route | 3) : route ^ (1 << Inst_id);
                D_Set_value(INSTRUMENT_ROUTE, next_route); // Live sampling enables or disables both channels together, even when the stored bits differ.
                Display_Delay.D_sounds();
            }
        }
    }

    // Navigation remains available while the Direct Sampler locks the Delay controls.
    if (Lilla_state == DELAY_SETTINGS)
    {
        // Switch Mode
        if (Read_pushbutton(PB_Tools))
        {
            // Persist edits before changing modes or clearing the Tools indication.
            if (Patch_id < PATCHES_MAX)
            {
                D_Save_current_delay();
            }

            TOOLS_pushbutton = false;
            Shifters_manager.Switch_led(LED_Tools, false);

            switch (Switches_manager.Get_value(SwitchModes))
            {
            case SwModesSampler:
            {
                switch (Lilla_state_0)
                {
                case PERFORMANCE:
                    Switch_to_DIRECT_SAMPLING();
                    break;

                case DIRECT_SAMPLING:
                    Lilla_state = DIRECT_SAMPLING;

                    Display_Sampler.DS_page_upper();
                    Display_Sampler.DS_page_lower(recording);

                    // Menu
                    DS_define_menu();
                    Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

                    // Pointer
                    Pointer_Sampler.Set_pointer_to_first_menu_element();
                    DS_local_pointer = Pointer_Sampler.Get_pointer();

                    // Display the VU meter
                    Display_Sampler.DS_bar(0, 0);
                    Display_Sampler.DS_bar(1, 0);

                    Clear_UI_events();
                    break;

                case LIVE_SAMPLING:
                    Switch_from_LIVE_SAMPLING_to_DIRECT_SAMPLING();
                    break;

                case MIDI_LOOP:

                    // Esci da MIDI_LOOP

                    AudioNoInterrupts();
                    // Ferma i track running
                    for (auto local_track = 0; local_track < TRACKS; ++local_track) // true --> il track va suonato
                    {
                        LOOP_track_run[local_track] = false;
                    }

                    // Ferma i Player dei loop
                    Players_Manager.Release_all_players_loop();
                    AudioInterrupts();

                    Loop_led_set.Request_all_LED_switch_off();

                    Switch_to_DIRECT_SAMPLING();
                    break;

                default:
                    PRINT_ERROR(F("Switch MISSING! "));
                    break;
                }
            }
            break;

            case SwModesLiveSampler:
            {
                switch (Lilla_state_0)
                {
                case PERFORMANCE:
                    Switch_from_PERFORMANCE_to_LIVE_SAMPLING();
                    break;

                case DIRECT_SAMPLING:
                    Switch_from_DIRECT_SAMPLING_to_LIVE_SAMPLING();
                    break;

                case LIVE_SAMPLING:
                    LS_refresh_LS_page();
                    break;

                case MIDI_LOOP:

                    // Esci da MIDI_LOOP

                    AudioNoInterrupts();
                    // Stop running tracks
                    for (auto local_track = 0; local_track < TRACKS; ++local_track) // true --> il track va suonato
                    {
                        LOOP_track_run[local_track] = false;
                    }

                    // Stop players of the track
                    Players_Manager.Release_all_players_loop();
                    AudioInterrupts();

                    Loop_led_set.Request_all_LED_switch_off();

                    Switch_from_PERFORMANCE_to_LIVE_SAMPLING();
                    break;

                default:
                    PRINT_ERROR(F("Switch MISSING! "));
                    break;
                }
            }
            break;

            case SwModesPerformance:
            {
                switch (Lilla_state_0)
                {
                case PERFORMANCE:

                    if (true)
                    {
                        Serial.println();
                        Serial.println(F("main() - Delay_data in RAM:"));
                        Print_Delay_data(Delay_data);
                        Serial.println(F("Returning from Delay settings."));
                    }

                    Golive_with_PERFORMANCE(Patch_id);
                    break;

                case DIRECT_SAMPLING:
                    Switch_from_DIRECT_SAMPLING_to_PERFORMANCE();
                    break;

                case LIVE_SAMPLING:
                    Switch_from_LIVE_SAMPLING_to_PERFORMANCE();
                    break;

                case MIDI_LOOP:
                    Switch_from_MIDI_LOOP_to_PERFORMANCE();
                    break;

                default:
                    PRINT_ERROR(F("Switch MISSING! "));
                    break;
                }
            }
            break;

            case SwModesMidiLoop:
            {
                Golive_with_MIDI_LOOP(false);
            }
            break;
            }
        }

        // Switch Tool
        if (Switches_manager.Get_change(SwitchTools))
        {
            // Attempt persistence and continue to the requested tool even on failure.
            if (Patch_id < PATCHES_MAX)
            {
                D_Save_current_delay();
            }

            switch (Switches_manager.Get_value(SwitchTools))
            {
            case SwToolsMixer:
            {
                Switch_to_MIXER();
            }
            break;

            case SwToolsDelay:
                break;

            case SwToolsSetup:
            {
                Golive_SETUP();
            }
            break;

            case SwToolsTest:
            {
                Golive_MIDI_MONITOR();
            }
            break;
            }
        }
    }

#pragma endregion // DELAY_SETTINGS

#pragma region Live Sampler [rgba(221, 214, 121, 0.19)]

    // *************************************************************
    // ********************   LIVE SAMPLER   ***********************
    // *************************************************************
    if (Lilla_state == LIVE_SAMPLING)
    {
        // Consume audio notices and update the popup only on the Live Sampler page.
        AudioNoInterrupts();
        const bool live_unrecorded_notice = AudioPlayer::Take_live_unrecorded_notice();
        AudioInterrupts();

        Display_LiveSampler.Update_no_recorded_audio(live_unrecorded_notice);

        for (int Inst_id = 0; Inst_id < INSTRUMENTS; ++Inst_id)
        {
            if (Read_pushbutton(PB_Sound[Inst_id]))
            {
                LS_Capture_sound(Inst_id);
                return;
            }
        }

        /*
        Live Sampling (LIVE SAMPLER) consente la registrazione mono o stereo nella cache circolare in PSRAM.
        Utilizza la Patch riservata PATCHES_MAX.

        REGISTRAZIONE MONO
        La Patch comprende un Instrument e il Sound SOUNDS_MAX:
        Patch[PATCHES_MAX].Instrument[0].sound_id = SOUNDS_MAX
        Sound[SOUNDS_MAX].file = FIRST_LIVE_SAMPLING_FILE (Mono.liv)

        REGISTRAZIONE STEREO
        La Patch comprende due Instrument e due Sound:
        Patch[PATCHES_MAX].Instrument[0].sound_id = SOUNDS_MAX (canale sinistro)
        Patch[PATCHES_MAX].Instrument[1].sound_id = SOUNDS_MAX + 1 (canale destro)
        Sound[SOUNDS_MAX].file = FIRST_LIVE_SAMPLING_FILE + 1 (Left.liv)
        Sound[SOUNDS_MAX + 1].file = FIRST_LIVE_SAMPLING_FILE + 2 (Right.liv)

        In entrambi i casi, ciascun Instrument viene inizializzato con:
        from_note = 0, to_note = 127, root_key = 60, midi_ch = 0 (canale MIDI 1).

        MEMORIA E SCRITTURA
        LS_buffer_storage è l'area condivisa, allocata staticamente in PSRAM.
        LS_buffer_mono_ptr identifica la vista mono; LS_buffer_L_ptr e LS_buffer_R_ptr identificano i due canali stereo.
        Ogni vista attiva contiene LS_buffer_dim campioni, con indici fisici da 0 a LS_buffer_dim - 1.
        Dopo l'ultimo indice si riparte da zero: il buffer si comporta come un nastro circolare.

        LiveSampler.Q_sample è l'indice dell'ultimo campione scritto; LS_Q_sample ne conserva una copia per la UI.
        Dopo il reset Q_sample vale -1. Durante il primo riempimento, la parte successiva a Q non è ancora registrata.
        Dopo un giro completo, quella parte contiene l'audio precedente, fino alla sua sovrascrittura.
        La scrittura non azzera preventivamente il blocco successivo.

        Prima scrittura della cache:
                                                                         Q_sample
        0>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>..................(LS_buffer_dim - 1)

        FINESTRA VISUALIZZATA
        La waveform mostra i campioni da LS_window_A_sample a LS_window_B_sample.
        LS_window_width è l'ampiezza della finestra; LS_X_sample si trova al suo centro.
        LS_window_A_sample = LS_constrain_position(LS_X_sample - (LS_window_width - 1) / 2)
        LS_window_B_sample = LS_window_A_sample + LS_window_width - 1
        Il limite destro resta una coordinata logica e può superare la fine fisica della cache.

        .................................(LS_X_sample)..........(LS_Y_sample)...................(LS_buffer_dim - 1)
                  (LS_window_A_sample)+++++++++|+++++++(LS_window_B_sample)

        PUNTI DI RIFERIMENTO
        LS_X_sample identifica il riferimento iniziale mostrato dalla UI.
        LS_Y_sample = LS_X_sample + LS_XY_delta identifica l'altro estremo del segmento per i modi loop.
        LS_Y_sample può trovarsi fuori dalla finestra visualizzata o oltre l'ultimo indice fisico della cache.
        Il punto effettivo di lettura della voce viene calcolato separatamente da AudioPlayer in base al modo.

        FIXED: LS_XY_lock == true
        LS_X_sample rimane fisso rispetto ai campioni nella cache.
        La registrazione procede verso destra nella waveform e, a ogni giro, sostituisce il contenuto precedente.
        LS_Y_sample = LS_X_sample + LS_XY_delta

        PUNTO MOBILE: LS_XY_lock == false
        Il riferimento della UI segue la posizione di scrittura, mantenendo l'offset LS_X_delta.
        LS_X_sample = LS_constrain_position(LS_Q_sample + LS_X_delta)
        LS_Y_sample = LS_X_sample + LS_XY_delta
        Con LS_X_delta = 0 la UI mostra SYNC; la waveform scorre mostrando l'audio precedente a sinistra.

        Al Note On il Player prepara la propria posizione di lettura: non segue continuamente LS_X_sample della UI.
        In FWD, con cache piena, la lettura è circolare e non termina al limite B, anche dopo STOP della registrazione.
        Durante il primo riempimento resta attiva la protezione che sfuma e arresta la voce quando raggiunge audio non registrato.
        Nei modi loop il contenuto riprodotto cambia se la registrazione sovrascrive il segmento selezionato.

        VINCOLI E REGOLAZIONI
        0 <= LS_window_A_sample < LS_buffer_dim
        0 <= LS_X_sample < LS_buffer_dim
        0 <= LS_X_delta < LS_buffer_dim
        LS_XY_DELTA_MIN <= LS_XY_delta <= LS_buffer_dim - 1
        Gli incrementi per modificare la finestra e il punto iniziale sono proporzionali a LS_window_width.
        */

        // Change volume_patch
        if (Read_encoder(EN_PB_LineOutVol, volume_patch, PATCH_VOLUME_MAX, 0, 1))
        {
            // Publish the line-output volume to all presets and active players.
            AudioNoInterrupts();
            Players_Manager.Update_all_Preset_volume(Patch_id, Patch_volume_gain(volume_patch));
            Players_Manager.Broadcast_volume();
            AudioInterrupts();

            Display_LiveSampler.Volume();
        }

        // Move pointer
        result = Read_encoder_simple(EN_PB_Select);
        if (result != 0)
        {
            Pointer_LiveSampler.Move_pointer(result);
            LS_local_pointer = Pointer_LiveSampler.Get_pointer();

            Clear_UI_events();
        }

        // Change values
        if (LS_local_pointer.field_name == field_LS_Menu)
        {
            if (Read_pushbutton(EN_PB_Select))
            {
                switch (LS_local_pointer.menu_element)
                {
                case value_LS_Recording:
                {
                    LS_stop_reverse_pending = false;

                    AudioNoInterrupts();
                    if (LS_mode == LOOP_FWD || LS_mode == LOOP_FWD_REV)
                    {
                        LS_mode = ONCE_FWD;
                        for (int instrument = 0; instrument < (LS_stereo ? 2 : 1); ++instrument)
                        {
                            Sound[SOUNDS_MAX + instrument].mode = LS_mode;
                            Players_Manager.Update_Preset_mode(Patch_id, instrument);
                        }
                    }
                    Players_Manager.Resume_live_recording((LiveSampler.Q_sample + 1) % LS_buffer_dim);
                    LS_state = REC;
                    LiveSampler.Start(LS_stereo);
                    AudioInterrupts();

                    Display_LiveSampler.Play_mode();
                    Display_LiveSampler.Loop_time();
                    LS_update_menu_elements();
                    Display_LiveSampler.Menu(); // displays the menu and updates "Value_Max_encoder.LS_menu" used by encoder_menu

                    Pointer_LiveSampler.Set_pointer_to_first_menu_element();
                    LS_local_pointer = Pointer_LiveSampler.Get_pointer();

                    Clear_UI_events();

                    LS_wave_refresh_timer = 0;
                    delay(10);
                }
                break;

                case value_LS_Stop:
                case value_LS_StopReverse:
                {
                    LS_stop_reverse_pending = LS_local_pointer.menu_element == value_LS_StopReverse;
                    LS_state = PLAYONLY;
                    LiveSampler.Stop();

                    LS_update_menu_elements();
                    Display_LiveSampler.Menu(); // displays the menu and updates "Value_Max_encoder.LS_menu" used by encoder_menu

                    Pointer_LiveSampler.Set_pointer_to_first_menu_element();
                    LS_local_pointer = Pointer_LiveSampler.Get_pointer();

                    Clear_UI_events();

                    delay(20);
                    LS_complete_stop_reverse();
                    if (!LS_XY_lock)
                    {
                        LS_update_both_X_Y_samples();
                    }
                    else // altrimenti e' gia' stato calcolato
                    {
                        LS_update_Q_sample();
                    }
                    Display_LiveSampler.Show_wave(LS_sound_id);
                }
                break;

                case value_LS_MonoStereo:
                {
                    Midi_reader.Stop(); // NON sostituire con AudioNoInterrupts!

                    AudioNoInterrupts();
                    Players_Manager.Stop_all_players();
                    AudioInterrupts();

                    // Reconfigure the shared buffer and playback model for mono or stereo recording.
                    LS_stereo = !LS_stereo;
                    LS_buffer_dim = (LS_stereo ? LS_CACHE_STEREO_SAMPLES : LS_CACHE_MONO_SAMPLES);
                    LS_window_width = LS_buffer_dim;
                    LS_window_step = LS_window_width / 8;
                    LS_Reset_buffer();
                    LS_state = EMPTY;
                    LS_setup_LS_Patch(LS_stereo);

                    AudioNoInterrupts();
                    Players_Manager.Update_all_Preset(Patch_id, Patch_volume_gain(volume_patch));
                    AudioInterrupts();

                    P_Update_all_maps_Instrument_for_notes();
                    Print_Patch(Patch_id);
                    LS_sound_id = SOUNDS_MAX; // mostra sempre il primo Sound
                    LS_instrument = 0;
                    LS_X_delta = 0;
                    LS_X_sample = 0;
                    LS_XY_delta = AUDIO_SAMPLE_RATE;
                    LS_Y_sample = LS_X_sample + LS_XY_delta;
                    LS_X_step = LS_window_width / LS_COMB;

                    LS_refresh_LS_page();

                    Pointer_LiveSampler.Set_pointer_to_first_menu_element();
                    LS_local_pointer = Pointer_LiveSampler.Get_pointer();

                    Clear_UI_events();

                    Midi_reader.Start();
                }
                break;

                case value_LS_Erase:
                {
                    AudioNoInterrupts();
                    Players_Manager.Stop_all_players();
                    AudioInterrupts();

                    // Clear the live recording and restore the empty-buffer state.
                    LS_Reset_buffer();
                    LS_state = EMPTY;
                    LS_sound_id = SOUNDS_MAX; // mostra sempre il primo Sound
                    LS_instrument = 0;
                    LS_window_width = LS_buffer_dim; // LS_window_width = 441001;
                    LS_window_step = LS_window_width / 8;
                    LS_X_sample = 0;
                    LS_X_delta = 0;
                    LS_XY_delta = AUDIO_SAMPLE_RATE;
                    LS_Y_sample = LS_X_sample + LS_XY_delta;
                    LS_X_step = LS_window_width / LS_COMB;

                    Display_LiveSampler.Page();

                    // restore all LED
                    Performance_led_set.Restore_all_LED();

                    LS_update_menu_elements();
                    Display_LiveSampler.Menu();

                    Pointer_LiveSampler.Set_pointer_to_first_menu_element();
                    LS_local_pointer = Pointer_LiveSampler.Get_pointer();

                    Clear_UI_events();

                    if (!LS_XY_lock)
                    {
                        LS_update_both_X_Y_samples();
                    }
                    else // altrimenti e' gia' stato calcolato
                    {
                        LS_update_Q_sample();
                    }

                    Display_LiveSampler.Show_wave(LS_sound_id);
                }
                break;
                }
            }
        }

        else if (LS_local_pointer.field_name == field_LS_Value)
        {
            switch (LS_local_pointer.value_element)
            {
            case value_LS_Gain:
            {
                if (Read_encoder(EN_PB_Value, Line_in_gain, 15, 0, 1))
                {
                    Audio_shield.lineInLevel(Line_in_gain);
                    Display_LiveSampler.Gain();
                }
            }
            break;

            case value_LS_Play_mode:
            {
                int next_mode = LS_mode;
                if (Read_encoder(EN_PB_Value, next_mode, LOOP_FWD_REV, 0, 1))
                {
                    if ((LS_state == REC || LiveSampler.Is_writing()) && next_mode > ONCE_REV)
                    {
                        next_mode = ONCE_REV;
                        Display_LiveSampler.Update_no_recorded_audio(false, true);
                    }
                    if (next_mode == LS_mode)
                    {
                        break;
                    }
                    LS_mode = static_cast<LillaPlayModes>(next_mode);

                    AudioNoInterrupts();
                    Sound[SOUNDS_MAX].mode = LS_mode;
                    Players_Manager.Update_Preset_mode(Patch_id, 0);
                    Players_Manager.Multicast_main_settings_editing(Patch_id, 0);
                    if (LS_stereo)
                    {
                        Sound[SOUNDS_MAX + 1].mode = LS_mode;
                        Players_Manager.Update_Preset_mode(Patch_id, 1);
                        Players_Manager.Multicast_main_settings_editing(Patch_id, 1);
                    }
                    AudioInterrupts();

                    Pointer_LiveSampler.Show_pointer(false);
                    Display_LiveSampler.Play_mode();
                    Pointer_LiveSampler.Show_pointer(true);

                    Display_LiveSampler.Loop_time();
                    if (LS_state != REC)
                    {
                        if (!LS_XY_lock)
                        {
                            LS_update_both_X_Y_samples();
                        }
                        else // altrimenti e' gia' stato calcolato
                        {
                            LS_update_Q_sample();
                        }
                        Display_LiveSampler.Show_wave(LS_sound_id);
                    }
                }
            }
            break;

            case value_LS_Feedback:
            {
                if (Read_encoder(EN_PB_Value, LS_feedback, 8, 0, 1))
                {
                    AudioNoInterrupts();
                    LS_Compressor.Set_feedback(LS_fbk_table[LS_feedback]);
                    AudioInterrupts();

                    Pointer_LiveSampler.Show_pointer(false);
                    Display_LiveSampler.Feedback();
                    Pointer_LiveSampler.Show_pointer(true);

                    Serial.println(LS_fbk_table[LS_feedback]);
                }
            }
            break;

            case value_LS_Compressor:
            {
                int threshold = LS_Compressor.Get_threshold();
                if (Read_encoder_inverse(EN_PB_Value, threshold, LillaCompressor::THRESHOLD_OFF, -24, 1))
                {
                    AudioNoInterrupts();
                    LS_Compressor.Set_threshold(threshold);
                    AudioInterrupts();

                    Display_LiveSampler.Compressor(threshold);
                }
            }
            break;

            case value_LS_Window:
            {
                result = Read_encoder_simple(EN_PB_Value);
                if (result != 0)
                {
                    Info.LS_restart_antiflicker();
                    if (result == 1)
                    {
                        LS_window_width -= LS_window_width / 8;
                    }
                    else
                    {
                        LS_window_width += LS_window_width / 8;
                    }

                    // Clamp the waveform window to the available live recording buffer.
                    LS_window_width = constrain(LS_window_width, 20 * AUDIO_BLOCK_SAMPLES, LS_buffer_dim); // constrain(LS_window_width, 200 * AUDIO_BLOCK_SAMPLES, LS_buffer_dim);
                    if (LS_state != REC)
                    {
                        if (!LS_XY_lock)
                        {
                            LS_update_both_X_Y_samples();
                        }
                        else // altrimenti e' gia' stato calcolato
                        {
                            LS_update_Q_sample();
                        }
                        Display_LiveSampler.Show_wave(LS_sound_id);
                    }

                    LS_X_step = LS_window_width / LS_COMB;

                    // Display_LiveSampler.Step();

                    Pointer_LiveSampler.Show_pointer(false);
                    Display_LiveSampler.Window();
                    Pointer_LiveSampler.Show_pointer(true);
                }

                // Set window_width to "ALL TAPE"
                if (Read_pushbutton(EN_PB_Value))
                {
                    Info.LS_restart_antiflicker();
                    LS_window_width = LS_buffer_dim;
                    if (LS_state != REC)
                    {
                        if (!LS_XY_lock)
                        {
                            LS_update_both_X_Y_samples();
                        }
                        else // altrimenti e' gia' stato calcolato
                        {
                            LS_update_Q_sample();
                        }
                        Display_LiveSampler.Show_wave(LS_sound_id);
                    }
                    LS_X_step = LS_window_width / LS_COMB;

                    // Display_LiveSampler.Step();

                    Pointer_LiveSampler.Show_pointer(false);
                    Display_LiveSampler.Window();
                    Pointer_LiveSampler.Show_pointer(true);
                }
            }
            break;

            case value_LS_Channel:
            {
                result = Read_encoder_simple(EN_PB_Value);
                const bool toggle_channel = Read_pushbutton(EN_PB_Value);
                if (LS_stereo && (result != 0 || toggle_channel))
                {
                    LS_instrument = toggle_channel ? 1 - LS_instrument : (result == 1 ? 1 : 0);
                    LS_sound_id = SOUNDS_MAX + LS_instrument;
                    Display_LiveSampler.Channel(LS_sound_id);
                    if (LS_state != REC)
                    {
                        if (!LS_XY_lock)
                        {
                            LS_update_both_X_Y_samples();
                        }
                        else
                        {
                            LS_update_Q_sample();
                        }
                        Display_LiveSampler.Show_wave(LS_sound_id);
                    }
                }
            }
            break;
            }
        }

        // Change or reset the start point without changing the selected channel.
        result = Read_encoder_simple(EN_PB_From);
        const bool reset_live_start = Read_pushbutton(EN_PB_From);
        if (result != 0 || reset_live_start)
        {
            // si usa LS_X_sample
            if (LS_XY_lock)
            {
                if (reset_live_start)
                {
                    LS_X_sample = 0;
                }
                else if (result == 1)
                {
                    LS_X_sample += LS_X_step;
                }
                else
                {
                    LS_X_sample -= LS_X_step;
                }

                LS_X_sample = LS_constrain_position(LS_X_sample);
                Display_LiveSampler.Start_point();

                Serial.print(F("LS_X_sample: "));
                Serial.println(LS_X_sample);

                LS_Y_sample = LS_X_sample + LS_XY_delta;
                Serial.print(F("LS_Y_sample: "));
                Serial.println(LS_Y_sample);
            }

            // si usa LS_X_delta
            else
            {
                if (reset_live_start)
                {
                    LS_X_delta = 0;
                    Info.LS_restart_antiflicker();
                }
                else if (result == 1)
                {
                    LS_X_delta += LS_X_step;
                }
                else
                {
                    LS_X_delta -= LS_X_step;
                }

                LS_X_delta = LS_constrain_position(LS_X_delta);
                Display_LiveSampler.Start_point();

                Serial.print(F("LS_X_delta: "));
                Serial.println(LS_X_delta);
            }

            if (LS_state > REC)
            {
                AudioNoInterrupts();
                Players_Manager.Multicast_main_settings_editing(Patch_id, 0);
                if (LS_stereo)
                {
                    Players_Manager.Multicast_main_settings_editing(Patch_id, 1);
                }
                AudioInterrupts();
            }
            if (LS_state != REC)
            {
                if (!LS_XY_lock)
                {
                    LS_update_both_X_Y_samples();
                }
                else // altrimenti e' gia' stato calcolato
                {
                    LS_update_Q_sample();
                }
                Display_LiveSampler.Show_wave(LS_sound_id);
            }
        }

        // toggle LS_XY_lock/!LS_XY_lock
        if (Read_pushbutton(EN_PB_Step))
        {
            if (LS_XY_lock)
            {
                // passando a LS_XY_lock non si deve riassegnare
                AudioNoInterrupts();
                Players_Manager.Stop_all_players();
                AudioInterrupts();

                // Release the fixed start point and return it to the current write position.
                LS_XY_lock = false;
                LS_X_delta = 0;
                Info.LS_restart_antiflicker();
            }
            else
            {
                // passando a !LS_XY_lock si deve riassegnare LS_X_sample
                LS_lock_X_sample();
                Serial.print(F("LS_X_sample "));
                Serial.println(LS_X_sample);
            }

            Display_LiveSampler.Start_point();
            Serial.print(F("LS_XY_lock: "));
            Serial.println(LS_XY_lock);

            if (LS_state != REC)
            {
                if (!LS_XY_lock)
                {
                    LS_update_both_X_Y_samples();
                }
                else // altrimenti e' gia' stato calcolato
                {
                    LS_update_Q_sample();
                }
                Display_LiveSampler.Show_wave(LS_sound_id);
            }
        }

        // Change "Loop Width" (LS_XY_delta)
        result = Read_encoder_simple(EN_PB_To);
        if (result != 0)
        {
            if (result == 1)
            {
                LS_XY_delta += LS_X_step;
            }
            else
            {
                LS_XY_delta -= LS_X_step;
            }

            LS_XY_delta = constrain(LS_XY_delta, LS_XY_DELTA_MIN, LS_buffer_dim - 1);

            AudioNoInterrupts();
            Players_Manager.Multicast_main_settings_editing(Patch_id, 0);
            if (LS_stereo)
            {
                Players_Manager.Multicast_main_settings_editing(Patch_id, 1);
            }
            AudioInterrupts();

            if (LS_XY_lock)
            {
                LS_Y_sample = LS_X_sample + LS_XY_delta;
            }
            Display_LiveSampler.Loop_time();

            Serial.print(F("LS_XY_delta: "));
            Serial.println(LS_XY_delta);

            if (LS_state != REC)
            {
                if (!LS_XY_lock)
                {
                    LS_update_both_X_Y_samples();
                }
                else // altrimenti e' gia' stato calcolato
                {
                    LS_update_Q_sample();
                }
                Display_LiveSampler.Show_wave(LS_sound_id);
            }
        }

        // Change "Step" (LS_X_step)
        result = Read_encoder_simple(EN_PB_Step);
        if (result != 0)
        {
            if (result == 1)
            {
                LS_COMB = LS_COMB / 2;
            }

            else // Aumenta LS_X_step
            {
                LS_COMB = 2 * LS_COMB;
            }

            // Bound the waveform subdivision and derive the start-point step.
            LS_COMB = constrain(LS_COMB, 8, 1024);
            LS_X_step = LS_window_width / LS_COMB;
            Display_LiveSampler.Step();
        }

        // Update wave
        if (LS_state == REC) // Open
        {
            if (LS_wave_refresh_timer >= LS_REFRESH) // ms
            {
                LS_wave_refresh_timer = 0;

                if (!LS_XY_lock)
                {
                    LS_update_both_X_Y_samples();
                }
                else // altrimenti e' gia' stato calcolato
                {
                    LS_update_Q_sample();
                }

                Display_LiveSampler.Show_wave(LS_sound_id);
            }
        }

        // Retain the TO shortcut for the right waveform and VCF.
        if (LS_stereo)
        {
            // Display Right wave or VCF
            if (Read_pushbutton(EN_PB_To))
            {
                if (LS_instrument == 0) // Left
                {
                    LS_instrument = 1;            // Right
                    LS_sound_id = SOUNDS_MAX + 1; // Right
                    if (LS_state != REC)
                    {
                        if (!LS_XY_lock)
                        {
                            LS_update_both_X_Y_samples();
                        }
                        else // altrimenti e' gia' stato calcolato
                        {
                            LS_update_Q_sample();
                        }
                        Display_LiveSampler.Show_wave(LS_sound_id);
                    }
                }
            }
        }

        // Switch Mode
        if (Switches_manager.Get_change(SwitchModes))
        {
            switch (Switches_manager.Get_value(SwitchModes))
            {
            case SwModesSampler:
            {
                Switch_from_LIVE_SAMPLING_to_DIRECT_SAMPLING();
            }
            break;

            case SwModesLiveSampler:
                break;

            case SwModesPerformance:
            {
                Switch_from_LIVE_SAMPLING_to_PERFORMANCE();
            }
            break;

            case SwModesMidiLoop:
            {
                Switch_from_LIVE_SAMPLING_to_MIDI_LOOP();
            }
            break;
            }
        }

        // Switch verso un TOOL
        if (Read_pushbutton(PB_Tools))
        {
            TOOLS_pushbutton = true;
            Shifters_manager.Switch_led(LED_Tools, true);

            switch (Switches_manager.Get_value(SwitchTools))
            {
            case SwToolsMixer:
            {
                Lilla_state_0 = LIVE_SAMPLING;
                Switch_to_MIXER();
            }
            break;

            case SwToolsDelay:
            {
                Switch_from_LIVE_SAMPLING_to_DELAY(); // setta anche: Lilla_state_0 = LIVE_SAMPLING;
            }
            break;

            case SwToolsSetup:
            {
                Lilla_state_0 = LIVE_SAMPLING;
                Golive_SETUP();
            }
            break;

            case SwToolsTest:
            {
                Lilla_state_0 = LIVE_SAMPLING;
                Golive_MIDI_MONITOR();
            }
            break;
            }
        }
    }

#pragma endregion // LIVE_SAMPLING

#pragma region Direct Sampler [rgba(182, 243, 233, 0.32)]

    // *************************************************************
    // ********************  DIRECT SAMPLING  **********************
    // *************************************************************

    if (Lilla_state == DIRECT_SAMPLING)
    {
        /*
        Direct Sampling (SAMPLER) consente la registrazione sia Mono che Stereo. Prevede l'uso della Patch PATCHES_MAX, dei Sound SOUNDS_MAX e (SOUNDS_MAX + 1) e di 2 Instrument:
        - Patch[PATCHES_MAX].Instrument[0].sound_id == SOUNDS_MAX --> associato a ch. Left oppure Mono
        - Patch[PATCHES_MAX].Instrument[1].sound_id == SOUNDS_MAX + 1 --> associato a ch. Right

        Entrambi gli instrument hanno:
        from_note = 0
        to_note = 127
        root_key = 60
        midi_ch = 0 (midi channel 1)

        Se la registrazione è mono, PATCHES_MAX comprende 1 Instrument e il Sound SOUNDS_MAX
        */

        // Refresh playback information for the selected valid recording while idle.
        if (DS_state == DS_waiting_state && recording >= 0 && Recording[recording].consistent && Recording[recording].packets > 0)
        {
            for (int channel = 0; channel < (Recording[recording].stereo ? 2 : 1); ++channel)
            {
                if (Read_pushbutton(PB_Sound[channel]))
                {
                    DS_open_sound_edit(channel);
                    return;
                }
            }
        }

        // Show the capacity notice once per visit, after the completed recording has been published.
        if (DS_state == DS_waiting_state && DS_recording_slots_full && !recording_limit_notified)
        {
            recording_limit_notified = true;
            Show_popup_text("RECORDING LIMIT REACHED", "DELETE OR EXPORT A RECORDING", ILI9341_WHITE, ILI9341_RED);
            delay(2000);
            Display_Sampler.DS_page_upper();
            Display_Sampler.DS_page_lower(recording);
            Display_Sampler.DS_menu();
            Pointer_Sampler.Show_pointer(true);
            Clear_UI_events();
        }

        // Change volume_patch
        if (DS_state == DS_waiting_state && Read_encoder(EN_PB_LineOutVol, volume_patch, PATCH_VOLUME_MAX, 0, 1))
        {
            // Publish the line-output volume to all presets and active players.
            AudioNoInterrupts();
            Players_Manager.Update_all_Preset_volume(Patch_id, Patch_volume_gain(volume_patch));
            Players_Manager.Broadcast_volume();
            AudioInterrupts();

            Display_Sampler.DS_update_volume();
        }

        // Update VU meter
        if (DS_state == DS_pause_state || DS_state == DS_recording_state)
        {
            float val;
            if (PeakTracking_L.available())
            {
                val = 20 * log10(PeakTracking_L.read());       // 0 <= PeakTracking_L.read() <= 1.0 ; -inf < val < 0
                Display_Sampler.DS_bar(0, BAR_ELEMENTS + val); // Display_Sampler.DS_bar(0, PeakTracking_L.read() * BAR_ELEMENTS);
            }
            if (PeakTracking_R.available())
            {
                val = 20 * log10(PeakTracking_R.read());
                Display_Sampler.DS_bar(1, BAR_ELEMENTS + val); // Display_Sampler.DS_bar(1, PeakTracking_R.read() * BAR_ELEMENTS);
            }
        }

        // Handle completion or capacity limits while the Direct Sampler is recording.
        if (DS_state == DS_recording_state)
        {
            // Update blinking REC
            if (DS_blink_timer >= 500)
            {
                DS_blink_ON = !DS_blink_ON;
                Display_Sampler.DS_sampler_txt(DS_blink_ON);
                DS_blink_timer = 0;
            }

            // Update seconds and free-memory
            if (DS_recording_time_update >= 200)
            {
                DS_recording_time_update = 0;
                Display_Sampler.DS_available_memory();
            }

            // Stop if SteroSampler has stopped
            if (!DirectSampler.Is_recording())
            {
                DS_state = DS_waiting_state;

                // switch OFF Audio Input monitor
                MAIN_mixer_out_L.gain(1, 0.0);
                MAIN_mixer_out_R.gain(1, 0.0);

                if (Recording[recording].packets == 0)
                {
                    // Start from first recording existing
                    recording = DS_get_next_Recording(-1);
                }
                else
                {
                    Recording[recording].consistent = true;

                    // consistent Recording must be saved
                    Require_VFS(VFS_Save_recording_verified(recording));
                    Require_VFS(DS_read_Recording(recording) == LillaFRAM_2x512::ERROR_0); // only to update .bytes and .seconds
                }

                DS_update_recordings();

                // Switch off blinking REC
                DS_blink_ON = false;

                // Menu
                DS_define_menu();
                Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

                // Pointer
                Pointer_Sampler.Set_pointer_to_first_menu_element();
                DS_local_pointer = Pointer_Sampler.Get_pointer();

                Clear_UI_events();

                Display_Sampler.DS_available_memory();

                Display_Sampler.DS_sampler_txt(false);

                VFS_Print_FAT();

                if (!DS_Jump_to_DIRECT_SAMPLING_recording(recording))
                {
                    return;
                }

                // Reporting
                P_Recording(recording);
            }
        }

        // Move pointer
        result = Read_encoder_simple(EN_PB_Select);
        if (result != 0)
        {
            Pointer_Sampler.Move_pointer(result);
            DS_local_pointer = Pointer_Sampler.Get_pointer();

            Clear_UI_events();
        }

        // Change values
        switch (DS_local_pointer.field_name)
        {
        case field_DS_Menu:
        {
            if (Read_pushbutton(EN_PB_Select) || Read_pushbutton(EN_PB_Value))
            {
                Pointer_Sampler.Print_pointer();

                // Prepare packet-allocation values for the selected recording action.
                int first_packet_L = 0;
                int packets_per_channel = 0;
                int last_packet_L = 0;
                int first_packet_R = 0;

                switch (DS_local_pointer.menu_element)
                {
                case 0: // Delete
                {
                    AudioNoInterrupts();
                    Players_Manager.Stop_all_players();
                    AudioInterrupts();

                    Display_Sampler.DS_hide_recording();
                    Display_Sampler.DS_advice_delete(true);

                    // Delete recording
                    P_Invalidate_recording_cache(recording);
                    Recording[recording].consistent = false;
                    Require_VFS(VFS_Clean_up_VFS());
                    Require_VFS(VFS_Defragment());
                    DS_update_recordings();
                    VFS_Print_FAT();

                    Display_Sampler.DS_advice_delete(false);

                    // restart from first recording (if exist)
                    recording = DS_get_next_Recording(-1);
                    if (!DS_back_to_first_DS_Recording())
                    {
                        return;
                    }

                    Display_Sampler.DS_available_memory();
                }
                break;

                case 1: // Pause+Rec (pause before recording, listening Audio Input)
                {
                    DS_state = DS_pause_state;

                    AudioNoInterrupts();
                    Midi_reader.Stop();
                    Players_Manager.Stop_all_players();
                    AudioInterrupts();

                    Display_Sampler.DS_update_volume(false); // cambia il colore del volume in bianco (fisso)

                    // Select a free recording slot and clear its previous trim metadata.
                    recording = DS_find_Recording_free();
                    Archive.Clear_DS_edit(recording);
                    Serial.println(F("*** Pause + Record: listen to Audio Input ***"));
                    Serial.print(F("**** Prossimo recording: "));
                    Serial.println(recording);

                    // Hide last recording data
                    Display_Sampler.DS_hide_recording();

                    // Switch on Line OUT monitor
                    MAIN_mixer_out_L.gain(1, 1.0);
                    MAIN_mixer_out_R.gain(1, 1.0);

                    // Menu
                    DS_define_menu();
                    Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

                    // Pointer
                    Pointer_Sampler.Set_pointer_to_first_menu_element();
                    DS_local_pointer = Pointer_Sampler.Get_pointer();

                    Clear_UI_events();
                }
                break;

                case 2: // Mono Rec
                {
                    DS_state = DS_recording_state;
                    P_Invalidate_recording_cache(recording);

                    Recording[recording].stereo = false;
                    Recording[recording].consistent = false;

                    // packet:  0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18
                    // free:    * * * * 1 2 3 4 5 6 7  8  9  10 11 12 13 14 15
                    // result:  * * * * L L L L L L L  L  L  L  L  L  L  L  L

                    // Allocate the free packet span to a mono recording.
                    packets_per_channel = VFS_Get_packets_free();             // 15
                    first_packet_L = VFS_Get_first_packet_free();             // 4
                    last_packet_L = first_packet_L + packets_per_channel - 1; // 4 + 15 - 1 = 18

                    Serial.println(F("*** Start MONO Sampling! *** "));
                    Serial.print(F("Mono recording from packet: "));
                    Serial.print(first_packet_L);
                    Serial.print(F("  up to packet: "));
                    Serial.println(last_packet_L);

                    // Menu
                    DS_define_menu();
                    Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

                    // Pointer
                    Pointer_Sampler.Set_pointer_to_first_menu_element();
                    DS_local_pointer = Pointer_Sampler.Get_pointer();

                    Clear_UI_events();

                    Display_Sampler.DS_Recording_description(recording, false);
                    Display_Sampler.DS_sampler_txt(true);

                    DS_blink_timer = 0;
                    DS_blink_ON = true;

                    // Start the mono recording and reset its elapsed-time display.
                    Require_VFS(DirectSampler.Start(first_packet_L, last_packet_L, recording, Recording[recording].stereo)); // bool start(int from_packet, int last_packet, int recording_id_in, bool stereo_in)
                    DS_recording_time = 0;
                    DS_recording_time_update = 0;
                }
                break;

                case 3: // Stereo Rec
                {
                    DS_state = DS_recording_state;
                    P_Invalidate_recording_cache(recording);

                    Recording[recording].stereo = true;
                    Recording[recording].consistent = false;

                    // packet:  0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18
                    // free:    * * * * 1 2 3 4 5 6 7  8  9  10 11 12 13 14 15
                    // result:  * * * * L R L R L R L  R  L  R  L  R  L  R  _

                    // Divide the free packet span between the two stereo channels.
                    packets_per_channel = VFS_Get_packets_free() / 2;               // (15/2) = 7
                    first_packet_L = VFS_Get_first_packet_free();                   // 4
                    last_packet_L = first_packet_L + 2 * (packets_per_channel - 1); // 16
                    first_packet_R = first_packet_L + 1;

                    Serial.println(F("*** Start STEREO Sampling! *** "));
                    Serial.print(F("Left recording from packet: "));
                    Serial.print(first_packet_L);
                    Serial.print(F("  Right recording from packet: "));
                    Serial.println(first_packet_R);

                    // Menu
                    DS_define_menu();
                    Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

                    // Pointer
                    Pointer_Sampler.Set_pointer_to_first_menu_element();
                    DS_local_pointer = Pointer_Sampler.Get_pointer();

                    Clear_UI_events();

                    Display_Sampler.DS_Recording_description(recording, false);
                    Display_Sampler.DS_sampler_txt(true);

                    DS_blink_timer = 0;
                    DS_blink_ON = true;

                    // Start the stereo recording and reset its elapsed-time display.
                    Require_VFS(DirectSampler.Start(first_packet_L, last_packet_L, recording, Recording[recording].stereo)); // bool start(int from_packet, int last_packet, int recording_id_in, bool stereo_in)
                    DS_recording_time = 0;
                    DS_recording_time_update = 0;
                }
                break;

                case 4: // Stop
                {
                    Serial.println(F("*** Pause+Recording or Recording STOPPED! *** "));
                    if (DS_state == DS_recording_state)
                    {
                        DirectSampler.Stop_and_wait();
                    }
                    DS_state = DS_waiting_state;

                    // switch OFF Line OUT monitor
                    MAIN_mixer_out_L.gain(1, 0.0);
                    MAIN_mixer_out_R.gain(1, 0.0);

                    if (Recording[recording].packets == 0)
                    {
                        Serial.print(F("Recording: "));
                        Serial.print(recording);
                        Serial.println(F(" cancelled."));
                        recording = DS_get_next_Recording(-1);
                    }

                    else
                    {
                        Recording[recording].consistent = true;

                        // consistent Recording must be saved
                        Require_VFS(VFS_Save_recording_verified(recording));
                        Require_VFS(DS_read_Recording(recording) == LillaFRAM_2x512::ERROR_0); // only to update .bytes and .seconds
                    }

                    DS_update_recordings();

                    // Switch off blinking REC
                    DS_blink_ON = false;

                    // Menu
                    DS_define_menu();
                    Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

                    // Pointer
                    Pointer_Sampler.Set_pointer_to_first_menu_element();
                    DS_local_pointer = Pointer_Sampler.Get_pointer();

                    Clear_UI_events();

                    Display_Sampler.DS_available_memory();
                    Display_Sampler.DS_sampler_txt(false);

                    // VFS_Print_FAT();
                    P_Recording(recording);

                    if (!DS_Jump_to_DIRECT_SAMPLING_recording(recording))
                    {
                        return;
                    }
                    Midi_reader.Start();
                }
                break;

                case 5: // CONVERT_REC_TO_RAW
                {
                    int raw_conversion_choice = 0;
                    bool raw_conversion_confirmed = false;
                    Display_Sampler.DS_confirm_raw_conversion_popup();
                    Clear_UI_events();
                    while (!raw_conversion_confirmed)
                    {
                        Shifters_manager.Update();
                        if (Read_encoder(EN_PB_Select, raw_conversion_choice, 1, 0, 1))
                        {
                            Display_Sampler.DS_confirm_raw_conversion_frame(raw_conversion_choice);
                        }
                        if (Read_pushbutton(EN_PB_Select) || Read_pushbutton(EN_PB_Value))
                        {
                            raw_conversion_confirmed = true;
                        }
                    }
                    Clear_UI_events();
                    Display_Sampler.DS_page_lower(recording);
                    if (raw_conversion_choice == 0)
                    {
                        break;
                    }

                    DS_state = DS_convert_state;

                    AudioNoInterrupts();
                    Players_Manager.Stop_all_players();
                    AudioInterrupts();

                    // Initialize the recording-conversion choice and destination file identifiers.
                    confirmation = false; // no action
                    int file_L_RAW = -1;
                    int file_R_RAW = -1;
                    const DS_Trim export_trim = DS_get_trim(&Sound[SOUNDS_MAX], Recording[recording].stereo);
                    const uint32_t export_bytes = (export_trim.last - export_trim.first + 1) * 2;

                    if (!Recording[recording].stereo)
                    {
                        if ((Get_flash_size() - Get_flash_occupation()) >= export_bytes)
                        {
                            DS_export = -1; // no filename available;
                            for (auto i = 0; i < FIRST_RECORDING_FILE; ++i)
                            {
                                if (FileNameRegistry::Numeric_available(i) && Capture_find(i) == nullptr && !SerialFlash.exists(Get_file_name(i, audio_filename)))
                                {
                                    file_L_RAW = i;
                                    DS_export = 1;
                                    break;
                                }
                            }
                        }
                        else
                            DS_export = 0; // no space available
                    }

                    else
                    {
                        if ((Get_flash_size() - Get_flash_occupation()) >= (2 * export_bytes))
                        {
                            DS_export = -1; // no filename available;
                            for (auto i = 0; i < FIRST_RECORDING_FILE; ++i)
                            {
                                if (FileNameRegistry::Numeric_available(i) && Capture_find(i) == nullptr && !SerialFlash.exists(Get_file_name(i, audio_filename)))
                                {
                                    file_L_RAW = i;
                                    DS_export = 1;
                                    break;
                                }
                            }
                            if (DS_export == 1)
                            {
                                for (auto i = file_L_RAW + 1; i < FIRST_RECORDING_FILE; ++i)
                                {
                                    if (FileNameRegistry::Numeric_available(i) && Capture_find(i) == nullptr && !SerialFlash.exists(Get_file_name(i, audio_filename)))
                                    {
                                        file_R_RAW = i;
                                        DS_export = 2;
                                        break;
                                    }
                                }
                            }
                        }
                        else if ((Get_flash_size() - Get_flash_occupation()) >= export_bytes)
                        {
                            DS_export = -1; // no filename available;
                            for (auto i = 0; i < FIRST_RECORDING_FILE; ++i)
                            {
                                if (FileNameRegistry::Numeric_available(i) && Capture_find(i) == nullptr && !SerialFlash.exists(Get_file_name(i, audio_filename)))
                                {
                                    file_L_RAW = i;
                                    DS_export = 1;
                                    break;
                                }
                            }
                        }
                        else
                            DS_export = 0; // no space available
                    }

                    Serial.print("DS_export ");
                    Serial.println(DS_export);
                    Serial.print("file_L_RAW proposto ");
                    Serial.println(file_L_RAW);
                    Serial.print("file_R_RAW proposto ");
                    Serial.println(file_R_RAW);
                    Serial.println();

                    if (DS_export <= 0)
                    {
                        Display_Sampler.DS_hide_recording();
                        Display_Sampler.DS_advice_no_conversion(DS_export, true);
                        delay(7000);

                        Display_Sampler.DS_advice_no_conversion(DS_export, false);

                        // Menu
                        DS_define_menu();
                        Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

                        // Pointer
                        Pointer_Sampler.Set_pointer_to_first_menu_element();
                        DS_local_pointer = Pointer_Sampler.Get_pointer();

                        Clear_UI_events();

                        Display_Sampler.DS_Recording_description(recording, true);

                        // Restore LED
                        Performance_led_set.Restore_all_LED();

                        break;
                    }

                    // Menu
                    DS_define_menu();
                    Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

                    // Pointer
                    Pointer_Sampler.Set_pointer_to_first_menu_element();
                    DS_local_pointer = Pointer_Sampler.Get_pointer();

                    Clear_UI_events();

                    Display_Sampler.DS_conversion_options(file_L_RAW, file_R_RAW, DS_export);

                    // Choose what to do
                    while (!confirmation)
                    {
                        Shifters_manager.Update();

                        // Move pointer
                        result = Read_encoder_simple(EN_PB_Select);
                        if (result != 0)
                        {
                            Pointer_Sampler.Move_pointer_within_menu(result);
                            DS_local_pointer = Pointer_Sampler.Get_pointer();

                            Clear_UI_events();
                        }

                        // Choose element
                        if (Read_pushbutton(EN_PB_Select) || Read_pushbutton(EN_PB_Value))
                        {
                            confirmation = true;
                        }
                    }
                    Clear_UI_events();

                    // Convert the requested recording channels and retain the overall result.
                    bool converted = true;
                    switch (choice_DS_menu)
                    {
                    case 6: // Cancel (don't export)
                        Serial.println(F("Don't convert any file"));
                        break;

                    case 7: // Convert Mono (file_L)
                        converted = DS_convert_file_L(file_L_RAW);

                        // occorre rifare lo scan di tutti i file per compilare tutti i metadati del nuovo file, dirindex compreso
                        File_scanner.Read_all_file_data();
                        break;

                    case 8: // Convert file_L
                        converted = DS_convert_file_L(file_L_RAW);

                        // occorre rifare lo scan di tutti i file per compilare tutti i metadati del nuovo file, dirindex compreso
                        File_scanner.Read_all_file_data();
                        break;

                    case 9: // Convert file_R
                        converted = DS_convert_file_R(file_R_RAW);

                        // occorre rifare lo scan di tutti i file per compilare tutti i metadati del nuovo file, dirindex compreso
                        File_scanner.Read_all_file_data();
                        break;

                    case 10: // Convert both file_L and file_R
                        converted = DS_convert_file_L(file_L_RAW) && DS_convert_file_R(file_R_RAW);

                        // occorre rifare lo scan di tutti i file per compilare tutti i metadati del nuovo file, dirindex compreso
                        File_scanner.Read_all_file_data();
                        break;

                    default:

                        // Reporting
                        Serial.println(F("Don't convert any file"));
                        break;
                    }

                    // Report a failed conversion before returning to the recording controls.
                    if (!converted)
                    {
                        Show_popup_text("RAW EXPORT FAILED", ILI9341_WHITE, ILI9341_RED, 75);
                        delay(2000);
                    }

                    // Reclaim the source only after every requested channel was exported.
                    if (choice_DS_menu > 6 && converted)
                    {
                        P_Invalidate_recording_cache(recording);
                        Recording[recording].consistent = false;
                        Require_VFS(VFS_Clean_up_VFS());
                        Require_VFS(VFS_Defragment());
                        DS_update_recordings();
                        VFS_Print_FAT();

                        // Load first recording (if exist)
                        recording = DS_get_next_Recording(-1);
                        if (!DS_back_to_first_DS_Recording())
                        {
                            return;
                        }
                    }

                    Print_flash_file_list();

                    // Return
                    DS_state = DS_waiting_state;

                    Display_Sampler.DS_page_upper();
                    Display_Sampler.DS_page_lower(recording);

                    // Menu
                    DS_define_menu();
                    Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

                    // Pointer
                    Pointer_Sampler.Set_pointer_to_first_menu_element();
                    DS_local_pointer = Pointer_Sampler.Get_pointer();

                    Clear_UI_events();

                    // Switch bar_display ON
                    PeakTracking_L.reset();
                    PeakTracking_R.reset();
                    Display_Sampler.DS_bar(0, 0);
                    Display_Sampler.DS_bar(1, 0);
                }
                break;

                case 11: // EXPORT AS WAV TO SD
                {
                    DS_state = DS_export_SD_state;
                    const bool exported = DS_export_wav_to_SD();
                    if (!exported)
                    {
                        Show_popup_text("EXPORT FAILED", ILI9341_WHITE, ILI9341_RED, 0);
                    }
                    else if (!Recording[recording].stereo)
                    {
                        Show_popup_text("MONO WAV EXPORTED TO SD", ILI9341_BLACK, ILI9341_GREEN);
                    }
                    else
                    {
                        Show_popup_text("STEREO WAV EXPORTED TO SD", ILI9341_BLACK, ILI9341_GREEN);
                    }

                    delay(exported ? 2000 : 4000);
                    DS_state = DS_waiting_state;
                    if (exported)
                    {
                        AudioNoInterrupts();
                        Players_Manager.Stop_all_players();
                        AudioInterrupts();

                        // Reclaim the source only after the WAV has been written, synced and closed successfully.
                        P_Invalidate_recording_cache(recording);
                        Recording[recording].consistent = false;
                        Require_VFS(VFS_Clean_up_VFS());
                        Require_VFS(VFS_Defragment());
                        DS_update_recordings();
                        recording = DS_get_next_Recording(-1);
                        if (!DS_back_to_first_DS_Recording())
                        {
                            return;
                        }
                    }

                    PeakTracking_L.reset();
                    PeakTracking_R.reset();
                    Display_Sampler.DS_page_lower(recording);
                    DS_define_menu();
                    Display_Sampler.DS_menu();
                    Pointer_Sampler.Set_pointer_to_first_menu_element();
                    DS_local_pointer = Pointer_Sampler.Get_pointer();
                    Clear_UI_events();
                }
                break;

                default:
                    PRINT_ERROR(F("Switch MISSING! "));
                    break;
                } // END switch(choice_DS_menu)
            }
        }
        break;

        case field_DS_Value:
        {
            if (DS_local_pointer.value_element == value_DS_Gain)
            {
                // Share the LINE IN gain with Mixer; allow adjustment while monitoring or recording.
                if ((DS_state == DS_pause_state || DS_state == DS_recording_state) && Read_encoder(EN_PB_Value, Line_in_gain, 15, 0, 1))
                {
                    Audio_shield.lineInLevel(Line_in_gain);
                    Display_Sampler.DS_show_gain();
                }
            }
            else if (DS_local_pointer.value_element == value_DS_Recording && DS_state == DS_waiting_state)
            {
                result = Read_encoder_simple(EN_PB_Value);
                if (result != 0)
                {
                    DS_recording_change = recording;
                    if (result == +1)
                    {
                        DS_recording_change = DS_get_next_Recording(recording);
                    }
                    else
                    {
                        DS_recording_change = DS_get_previous_Recording(recording);
                    }

                    // Load the newly selected recording before updating the page.
                    if (DS_recording_change != recording)
                    {
                        AudioNoInterrupts();
                        Players_Manager.Stop_all_players();
                        AudioInterrupts();

                        recording = DS_recording_change;
                        if (!DS_Jump_to_DIRECT_SAMPLING_recording(recording))
                        {
                            return;
                        }

                        // Recording
                        P_Recording(recording);
                    }
                }
            }
        }
        break;
        }

        // Switch verso un TOOL
        if (Read_pushbutton(PB_Tools))
        {
            TOOLS_pushbutton = true;
            Shifters_manager.Switch_led(LED_Tools, true);

            switch (Switches_manager.Get_value(SwitchTools))
            {
            case SwToolsMixer:
            {
                Lilla_state_0 = DIRECT_SAMPLING;
                Switch_to_MIXER();
            }
            break;

            case SwToolsDelay:
            {
                Lilla_state_0 = DIRECT_SAMPLING;
                Golive_DELAY_SETTINGS();
            }
            break;

            case SwToolsSetup:
            {
                Lilla_state_0 = DIRECT_SAMPLING;
                Golive_SETUP();
            }
            break;

            case SwToolsTest:
            {
                Lilla_state_0 = DIRECT_SAMPLING;
                Golive_MIDI_MONITOR();
            }
            break;
            }
        }

        // Switch Mode
        if (Switches_manager.Get_change(SwitchModes))
        {
            switch (Switches_manager.Get_value(SwitchModes))
            {
            case SwModesSampler:
                break;

            case SwModesLiveSampler:
            {
                Switch_from_DIRECT_SAMPLING_to_LIVE_SAMPLING();
            }
            break;

            case SwModesPerformance:
            {
                Switch_from_DIRECT_SAMPLING_to_PERFORMANCE();
            }
            break;

            case SwModesMidiLoop:
            {
                Switch_from_DIRECT_SAMPLING_to_MIDI_LOOP();
            }
            break;
            }
        }
    } // END if(Lilla_state == DIRECT_SAMPLING)

#pragma endregion // DIRECT SAMPLING

#pragma region

    // *************************************************************
    // ****************        MIDI_MONITOR      *******************
    // *************************************************************
    if (Lilla_state == MIDI_MONITOR)
    {
        // Change Patch VOLUME
        if (Read_encoder(EN_PB_LineOutVol, volume_patch, PATCH_VOLUME_MAX, 0, 1))
        {
            // Publish the line-output volume to all presets and active players.
            AudioNoInterrupts();
            Players_Manager.Update_all_Preset_volume(Patch_id, Patch_volume_gain(volume_patch));
            Players_Manager.Broadcast_volume();
            AudioInterrupts();
        }

        // Visualizza incoming MIDI
        if (display_wait)
        {
            switch (midi_message_received)
            {
            case 0: // no message received
                break;

            case 1: // note ON
                Display_Diagnostics.Midi_monitor_data(MM_midi_channel, 0, MM_note_number, MM_velocity, -1, -1);
                break;

            case 2: // note OFF
                Display_Diagnostics.Midi_monitor_data(MM_midi_channel, 1, MM_note_number, MM_velocity, -1, -1);
                break;

            case 3: // pitch bend
                Display_Diagnostics.Midi_monitor_data(MM_midi_channel, 2, -1, -1, (MM_pitch_bend_most << 7) + MM_pitch_bend_least, -1);
                break;

            case 4: // after touch poly
                Display_Diagnostics.Midi_monitor_data(MM_midi_channel, 3, MM_least_bits, -1, MM_most_bits, -1);
                break;

            case 5: // control change
                Display_Diagnostics.Midi_monitor_data(MM_midi_channel, 4, -1, -1, MM_midi_value, MM_midi_controller);
                break;

            case 6: // program change
                Display_Diagnostics.Midi_monitor_data(MM_midi_channel, 5, -1, -1, -1, MM_least_bits);
                break;

            case 7: // After Touch Channel
                Display_Diagnostics.Midi_monitor_data(MM_midi_channel, 6, -1, -1, MM_least_bits, -1);
                break;

            case 8: // System Exclusive
                Display_Diagnostics.Midi_monitor_data(MM_midi_channel, 7, -1, -1, -1, -1);
                break;

            default:
                PRINT_ERROR(F("Switch MISSING! "));
                break;
            }
            display_wait = false;
        }

        // Switch TOOL
        switch (Switches_manager.Get_value(SwitchTools))
        {
        case SwToolsMixer:
        {
            Switch_to_MIXER();
        }

        break;

        case SwToolsDelay:
        {
            Golive_DELAY_SETTINGS();
        }
        break;

        case SwToolsSetup:
        {
            Golive_SETUP();
        }
        break;

        case SwToolsTest:
            break;
        }

        // Switch Mode
        if (Read_pushbutton(PB_Tools))
        {
            TOOLS_pushbutton = false;
            Shifters_manager.Switch_led(LED_Tools, false);
            switch (Switches_manager.Get_value(SwitchModes))
            {
            case SwModesSampler:
            {
                switch (Lilla_state_0)
                {
                case PERFORMANCE:
                    Switch_to_DIRECT_SAMPLING();
                    break;

                case DIRECT_SAMPLING:
                    Lilla_state = DIRECT_SAMPLING;

                    Display_Sampler.DS_page_upper();
                    Display_Sampler.DS_page_lower(recording);

                    // Menu
                    DS_define_menu();
                    Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

                    // Pointer
                    Pointer_Sampler.Set_pointer_to_first_menu_element();
                    DS_local_pointer = Pointer_Sampler.Get_pointer();

                    // Display the VU meter
                    Display_Sampler.DS_bar(0, 0);
                    Display_Sampler.DS_bar(1, 0);

                    Clear_UI_events();
                    break;

                case LIVE_SAMPLING:
                    Switch_from_LIVE_SAMPLING_to_DIRECT_SAMPLING();
                    break;

                case MIDI_LOOP:
                    Switch_from_MIDI_LOOP_to_DIRECT_SAMPLING();
                    break;

                default:
                    PRINT_ERROR(F("Switch MISSING! "));
                    break;
                }
            }
            break;

            case SwModesLiveSampler:
            {
                switch (Lilla_state_0)
                {
                case PERFORMANCE:
                    Switch_from_PERFORMANCE_to_LIVE_SAMPLING();
                    break;

                case DIRECT_SAMPLING:
                    Switch_from_DIRECT_SAMPLING_to_LIVE_SAMPLING();
                    break;

                case LIVE_SAMPLING:
                    LS_refresh_LS_page();
                    break;

                case MIDI_LOOP:
                    Switch_from_MIDI_LOOP_to_LIVE_SAMPLING();
                    break;

                default:
                    PRINT_ERROR(F("Switch MISSING! "));
                    break;
                };
            }
            break;

            case SwModesPerformance:
            {
                switch (Lilla_state_0)
                {
                case PERFORMANCE:
                    Golive_with_PERFORMANCE(Patch_id);
                    break;

                case DIRECT_SAMPLING:
                    Switch_from_DIRECT_SAMPLING_to_PERFORMANCE();
                    break;

                case LIVE_SAMPLING:
                    Switch_from_LIVE_SAMPLING_to_PERFORMANCE();
                    break;

                case MIDI_LOOP:
                    Switch_from_MIDI_LOOP_to_PERFORMANCE();
                    break;

                default:
                    PRINT_ERROR(F("Switch MISSING! "));
                    break;
                }
            }
            break;

            case SwModesMidiLoop:
            {
                switch (Lilla_state_0)
                {
                case PERFORMANCE:
                    Switch_from_PERFORMANCE_to_MIDI_LOOP();
                    break;

                case DIRECT_SAMPLING:
                    Switch_from_DIRECT_SAMPLING_to_MIDI_LOOP();
                    break;

                case LIVE_SAMPLING:
                    Switch_from_LIVE_SAMPLING_to_MIDI_LOOP();
                    break;

                case MIDI_LOOP:
                    Golive_with_MIDI_LOOP(false);
                    break;

                default:
                    PRINT_ERROR(F("Switch MISSING! "));
                    break;
                }
            }
            break;
            }
        }
    }

#pragma endregion // MIDI_MONITOR

#pragma region[rgba(255, 195, 230, 0.13)]

    // *************************************************************
    // ******************       MIDI_LOOP      *********************
    // *************************************************************

    if (Lilla_state == MIDI_LOOP)
    {
        if (Display_MidiLoop.Update_save_failed())
        {
            Pointer_MidiLoop.Show_pointer(true);
        }

        // Change volume_patch
        if (Read_encoder(EN_PB_LineOutVol, volume_patch, PATCH_VOLUME_MAX, 0, 1))
        {
            // Publish the line-output volume to all presets and active players.
            AudioNoInterrupts();
            Players_Manager.Update_all_Preset_volume(Patch_id, Patch_volume_gain(volume_patch));
            Players_Manager.Broadcast_volume();
            AudioInterrupts();

            Display_Common.P_Patch_volume_value(true);
        }

        // Move pointerMenu
        if (LOOP_events[MASTER_TRACK] > 0)
        {
            result = Read_encoder_simple(EN_PB_Select);
            if (result != 0)
            {
                Pointer_MidiLoop.Move_pointer(result);
                LOOP_local_pointer = Pointer_MidiLoop.Get_pointer();

                Clear_UI_events();
            }
        }

        // Change LOOP_id
        result = Read_encoder_simple(EN_PB_Loop);
        if (result != 0)
        {
            const int navigation_id = LOOP_id == NEW_LOOP ? LOOP_suggested_id : LOOP_id;
            int new_loop_id = navigation_id;
            if (result == +1)
            {
                new_loop_id = LOOP_Get_next_loop_id_in_SD(navigation_id);
            }
            else if (result == -1)
            {
                new_loop_id = LOOP_Get_previous_loop_id_in_SD(navigation_id);
            }
            if (new_loop_id == navigation_id)
            {
                new_loop_id = LOOP_id; // No saved neighbour: keep the current loop, including an unsaved NEW loop.
            }

            PRINT_CONTROL_POINT(new_loop_id);

            // Handle the absence of a saved loop for the requested selection.
            if (new_loop_id == -1)
            {
                LOOP_run_button_state = true;
            }

            else if (new_loop_id != LOOP_id)
            {
                // Validation leaves the current loop untouched; a failed second pass clears it safely.
                const bool loaded = LOOP_Copy_midi_loop_from_SD_to_RAM(new_loop_id);
                if (loaded || LOOP_events[MASTER_TRACK] == 0)
                {
                    if (loaded)
                    {
                        LOOP_id = new_loop_id;
                    }

                    // Show the saved identity, or refresh the destination after a failed load.
                    if (LOOP_id == NEW_LOOP)
                    {
                        LOOP_suggested_id = LOOP_Get_first_loop_id_free();
                    }

                    Display_MidiLoop.Show_loop_id();

                    // Show LOOP_time on display
                    Display_MidiLoop.Loop_total_time();

                    // Show track infos on display
                    for (auto track = 0; track < TRACKS; ++track)
                    {
                        Display_MidiLoop.Show_track_all_data(track);
                    }

                    // Update menu and pointer
                    Pointer_MidiLoop.Show_pointer(false);
                    LOOP_select_menu_elements();
                    Display_MidiLoop.Show_menu();
                    Pointer_MidiLoop.Set_pointer_to_first_menu_element();
                    LOOP_local_pointer = Pointer_MidiLoop.Get_pointer();

                    Clear_UI_events();

                    // Switch off all tracks LEDs on display
                    Loop_led_set.Request_all_LED_switch_off();

                    if (LOOP_time > 0)
                    {
                        LOOP_metronomo.Led_ON(0);
                        LOOP_metronomo.Setup(LOOP_time);
                    }

                    // restart clock
                    LOOP_restart_clock();

                    // Set first event for each track
                    for (auto track = 0; track < TRACKS; ++track)
                    {
                        memset(LOOP_play_event[track], 0, sizeof(LOOP_play_event[track]));
                    }

                    // Sort events by timestamp
                    for (auto track = 0; track < TRACKS; ++track)
                    {
                        LOOP_set_time_order(track);
                    }

                    // Simulate all tracks Start/Stop, with all tracks active
                    LOOP_run_button_state = LOOP_events[MASTER_TRACK] == 0;

                    // Save track states before stopping
                    for (auto track = 0; track < TRACKS; ++track)
                    {
                        LOOP_track_run_memo[track] = LOOP_events[track] > 0;
                        LOOP_track_run[track] = false;
                    }
                }

                // Report
                if (loaded)
                {
                    Serial.println("Loop uploaded; data in RAM:");
                    LOOP_Print_midi_loop_complete_data(LOOP_id);
                }
                else
                {
                    Serial.println(F("Loop import failed."));
                }
            }
        }

        // Use the first track encoder rotation on a menu item to select LEVEL.
        if (LOOP_events[MASTER_TRACK] > 0 && LOOP_local_pointer.field_name == field_LOOP_Menu)
        {
            bool select_level = false;
            for (auto track = 0; track < TRACKS; ++track)
            {
                if (Read_encoder_simple(EN_PB_Track[track]) != 0)
                {
                    select_level = true;
                }
            }
            if (select_level)
            {
                Pointer_MidiLoop.Set_pointer_to_level();
                LOOP_local_pointer = Pointer_MidiLoop.Get_pointer();
            }
        }

        // Recording
        for (auto track = 0; track < TRACKS; ++track)
        {
            if (Read_pushbutton(PB_Rec[track]) && ((track == MASTER_TRACK && LOOP_events[MASTER_TRACK] == 0) || (LOOP_run_button_state && LOOP_events[MASTER_TRACK] != 0)))
            {
                const int layer = LOOP_First_free_layer(track);
                if (layer < 0)
                {
                    Display_MidiLoop.Show_layers_full();
                    continue;
                }
                const bool defining_master = track == MASTER_TRACK && layer == 0;
                if (defining_master)
                {
                    LOOP_run_button_state = true;
                    LOOP_metronomo.Leds_off();
                    LOOP_id = NEW_LOOP;
                    LOOP_suggested_id = LOOP_Get_first_loop_id_free();
                    Display_MidiLoop.Show_loop_id();
                    LOOP_time = 0;
                    Display_MidiLoop.Loop_total_time();
                }

                Clear_UI_events();

                AudioNoInterrupts();
                LOOP_Begin_recording(track, layer);
                AudioInterrupts();

                Shifters_manager.Switch_led(LED_Rec[track], true);
                Display_MidiLoop.Loop_REC_advice(track, true);
                Pointer_MidiLoop.Show_pointer(false);
                bool cancel_layer = false;
                while (LOOP_learn_flag)
                {
                    if (Display_MidiLoop.Update_save_failed())
                    {
                        Display_MidiLoop.Loop_REC_advice(track, true);
                    }
                    Shifters_manager.Update();
                    if (Read_pushbutton(PB_Rec[track]))
                    {
                        // Only the first master layer is committed by pressing REC again.
                        cancel_layer = !defining_master;
                        LOOP_learn_flag = false;
                        break;
                    }
                    if (LOOP_elements == 0 && LOOP_learn_clock > 20000)
                    {
                        cancel_layer = true;
                        LOOP_learn_flag = false;
                        break;
                    }
                    if (defining_master && LOOP_metronomo_flag_IN[0])
                    {
                        LOOP_metronomo_flag_IN[0] = false;
                        LOOP_metronomo.Led_ON(0);
                    }
                    Update_instruments_leds();
                    if (LOOP_metronomo_flag_IN[1])
                    {
                        LOOP_metronomo_flag_IN[1] = false;
                        LOOP_metronomo.Update();
                        LOOP_metronomo.metro_time += LOOP_metronomo.Read_metro_delta_ms();
                    }
                }

                Shifters_manager.Switch_led(LED_Rec[track], false);
                Clear_UI_events();

                AudioNoInterrupts();
                const bool recorded = LOOP_Finish_recording(cancel_layer);
                if (recorded)
                {
                    if (defining_master)
                    {
                        LOOP_time = max(1u, min(static_cast<uint32_t>(LOOP_learn_clock), LOOP_MAX_DURATION_MS));
                        LOOP_restart_clock();
                        LOOP_stretch_int = 100;
                        LOOP_stretch = 1.0f;
                        LOOP_metronomo.Setup(LOOP_time);
                        LOOP_metronomo.metro_time = LOOP_metronomo.Read_metro_delta_ms();
                        LOOP_metronomo_run = true;
                    }
                    LOOP_set_time_order(track);
                    if (LOOP_track_run[track])
                    {
                        // Existing playing layers retain their cursors throughout overdubbing.
                        LOOP_restart_layer(track, layer);
                    }
                    else
                    {
                        // A muted track resumes every layer from the current master position.
                        LOOP_restart_procedure(track);
                    }
                    LOOP_track_run_memo[track] = true;
                    LOOP_original = LOOP_id == NEW_LOOP;
                }
                AudioInterrupts();

                // Discard an empty master recording instead of defining a zero-length loop.
                if (defining_master && !recorded)
                {
                    LOOP_metronomo.Leds_off();
                    LOOP_metronomo_flag_IN[0] = false;
                }

                Display_MidiLoop.Loop_REC_advice(track, false);
                Display_MidiLoop.Show_track_all_data(track);
                if (defining_master)
                {
                    Display_MidiLoop.Loop_total_time();
                }
                LOOP_select_menu_elements();
                Display_MidiLoop.Show_menu();
                Pointer_MidiLoop.Set_pointer_to_first_menu_element();
                LOOP_local_pointer = Pointer_MidiLoop.Get_pointer();
                Clear_UI_events();
            }

            // Change values
            if (LOOP_events[track] > 0)
            {
                // Track start-stop
                if (Read_pushbutton(EN_PB_Track[track]))
                {
                    // The deletion row consumes presses without toggling track playback.
                    if (LOOP_local_pointer.field_name == field_LOOP_TrackValues && LOOP_local_pointer.track_value_element == value_LOOP_delete)
                    {
                        if (Display_MidiLoop.Confirm_track_delete(track))
                        {
                            LOOP_Delete_track(track);
                        }
                        continue;
                    }

                    // Stop track
                    if (LOOP_track_run[track])
                    {
                        LOOP_track_run[track] = false;

                        // interrompi i Player di track
                        AudioNoInterrupts();
                        Players_Manager.Release_all_players_loop(track);
                        AudioInterrupts();

                        // spegni i led del loop
                        Loop_led_set.Request_track_LED_switch_off(track);
                    }

                    // Play track
                    else
                    {
                        // accendi il primo led del metronomo
                        // LOOP_metronomo.Led_ON(0);
                        AudioNoInterrupts();
                        // dopo uno stop a tutti i loop, alla prima ripartenza va azzerato LOOP_clock e va fatto ripartire il metronomo
                        if (!LOOP_metronomo_run)
                        {
                            // se LOOP_run_button_state == false va ripristinato
                            LOOP_run_button_state = true;

                            LOOP_restart_clock();

                            // calcolo prossimo evento metronomo
                            LOOP_metronomo.metro_time = 0 + LOOP_metronomo.Read_metro_delta_ms();

                            // avvia il metronomo
                            LOOP_metronomo_run = true;
                        }
                        LOOP_restart_procedure(track); // Procedura di ripartenza
                        AudioInterrupts();
                    }
                }

                if (LOOP_local_pointer.field_name == field_LOOP_TrackValues)
                {
                    // Change track parameters
                    switch (LOOP_local_pointer.track_value_element)
                    {
                    case value_LOOP_Track_none:
                    case value_LOOP_delete:
                        break;

                    // Slide temporale
                    case value_LOOP_shift:
                    {
                        result = Read_encoder_simple(EN_PB_Track[track]);
                        if (result != 0)
                        {
                            LOOP_original = false;

                            // Move the track by ten milliseconds per encoder step in either direction.
                            constexpr int shift_step_ms = 10;
                            int jump;
                            if (result == 1)
                            {
                                jump = shift_step_ms;
                            }
                            else
                            {
                                if (LOOP_time >= shift_step_ms)
                                {
                                    jump = LOOP_time - shift_step_ms;
                                }
                                else
                                {
                                    jump = 0;
                                }
                            }

                            // Report
                            Serial.print("Shift ms:");
                            Serial.println(jump);

                            AudioNoInterrupts();
                            LOOP_Shift_track(track, jump);

                            // Stop Players for this track
                            Players_Manager.Release_all_players_loop(track);

                            // Sort events by timestamp
                            LOOP_set_time_order(track);

                            // Restart procedure
                            LOOP_restart_procedure(track);
                            AudioInterrupts();

                            // Switch off track LEDs
                            Loop_led_set.Request_track_LED_switch_off(track);

                            LOOP_slide[track] = (LOOP_slide[track] + jump) % LOOP_time;

                            Display_MidiLoop.Show_track_all_data(track);
                        }
                    }
                    break;

                    case value_LOOP_pitch:
                    {
                        int next_pitch = LOOP_pitch_int[track];
                        if (Read_encoder(EN_PB_Track[track], next_pitch, 24, -24, 1))
                        {
                            AudioNoInterrupts();
                            Players_Manager.Multicast_stop_players_for_loop_track(track);
                            LOOP_pitch_int[track] = next_pitch;
                            AudioInterrupts();

                            LOOP_original = false;

                            Display_MidiLoop.Show_track_all_data(track);

                            // Report
                            Serial.print("LOOP_pitch_int: ");
                            Serial.println(LOOP_pitch_int[track]);
                        }
                    }
                    break;

                    case value_LOOP_level:
                    {
                        if (Read_encoder(EN_PB_Track[track], LOOP_volume_int[track], 40, 0, 1))
                        {
                            LOOP_original = false;

                            AudioNoInterrupts();
                            LOOP_volume[track] = LOOP_volume_int[track] / 20.0f;
                            Players_Manager.Multicast_volume_for_MIDI_LOOP_running(track, LOOP_volume[track]);
                            AudioInterrupts();

                            Display_MidiLoop.Show_track_all_data(track);

                            // Report
                            Serial.print("LOOP_volume: ");
                            Serial.println(LOOP_volume[track]);
                        }
                    }
                    break;
                    }
                }
            }
        }

        // All track active commands (if MASTER_TRACK exists)
        if (LOOP_events[MASTER_TRACK] > 0)
        {
            // Update metronomo
            if (LOOP_metronomo_flag_IN[1])
            {
                LOOP_metronomo_flag_IN[1] = false;
                LOOP_metronomo.Update();
                LOOP_metronomo.metro_time += LOOP_metronomo.Read_metro_delta_ms();
            }

            // Choose menu item
            if (LOOP_local_pointer.field_name == field_LOOP_Menu)
            {
                if (Read_pushbutton(EN_PB_Select))
                {
                    switch (LOOP_local_pointer.menu_element)
                    {
                    case value_LOOP_Menu_none:
                        break;

                    case value_LOOP_New:
                    {
                        LOOP_stop_and_reset_runnig_loop_data(); // LOOP_track_run[track] = false; LOOP_metronomo_run == false; LOOP_metronomo_flag_IN[1] = false;
                        LOOP_id = NEW_LOOP;
                        LOOP_original = true;
                        LOOP_run_button_state = true;

                        Golive_with_MIDI_LOOP(true);
                    }
                    break;

                    case value_LOOP_Save:
                    {
                        const int saved_loop_id = LOOP_id == NEW_LOOP ? LOOP_Get_first_loop_id_free() : LOOP_id;
                        if (LOOP_id == NEW_LOOP)
                        {
                            // Recheck the card at Save: the displayed slot is a suggestion, not a reservation.
                            LOOP_suggested_id = saved_loop_id;
                            Display_MidiLoop.Show_loop_id();
                        }
                        if (saved_loop_id < 0 || !LOOP_Copy_midi_loop_from_RAM_to_SD(saved_loop_id))
                        {
                            Serial.println(F("Loop save failed; RAM loop remains unsaved."));
                            Display_MidiLoop.Show_save_failed();
                            Clear_UI_events();
                            break;
                        }
                        LOOP_id = saved_loop_id;
                        LOOP_original = true;
                        Display_MidiLoop.Show_loop_id();

                        // Update menu and pointerMenu
                        Pointer_MidiLoop.Show_pointer(false);
                        LOOP_select_menu_elements();
                        Display_MidiLoop.Show_menu();
                        Pointer_MidiLoop.Set_pointer_to_first_menu_element();
                        LOOP_local_pointer = Pointer_MidiLoop.Get_pointer();

                        Clear_UI_events();
                    }
                    break;

                    case value_LOOP_SaveAsNew:
                    {
                        result = LOOP_Get_first_loop_id_free();
                        if (result >= 0)
                        {
                            if (!LOOP_Copy_midi_loop_from_RAM_to_SD(result))
                            {
                                Serial.println(F("Loop Save As New failed; loop ID unchanged."));
                                Display_MidiLoop.Show_save_failed();
                                Clear_UI_events();
                                break;
                            }
                            LOOP_id = result;

                            // Update menu
                            LOOP_original = true;

                            // Update menu and pointerMenu
                            Pointer_MidiLoop.Show_pointer(false);
                            LOOP_select_menu_elements();
                            Display_MidiLoop.Show_menu();
                            Pointer_MidiLoop.Set_pointer_to_first_menu_element();
                            LOOP_local_pointer = Pointer_MidiLoop.Get_pointer();

                            // Update loop_id
                            Display_MidiLoop.Show_loop_id();

                            Clear_UI_events();
                        }
                        else
                        {
                            Display_MidiLoop.Show_save_failed();
                            Clear_UI_events();
                        }
                    }
                    break;

                    case value_LOOP_Delete:
                    {
                        if (LOOP_id != NEW_LOOP && !LOOP_Delete_midi_loop_from_SD(LOOP_id))
                        {
                            Serial.println(F("Loop delete failed."));
                            Clear_UI_events();
                            break;
                        }

                        // Clear the deleted loop and select the first remaining SD loop on page entry.
                        LOOP_stop_and_reset_runnig_loop_data(); // LOOP_track_run[track] = false; LOOP_metronomo_run == false; LOOP_metronomo_flag_IN[1] = false;
                        LOOP_id = NEW_LOOP;
                        LOOP_original = true;
                        LOOP_run_button_state = true;
                        LOOP_initial_selection_pending = true;

                        Golive_with_MIDI_LOOP(true);
                    }
                    break;
                    }
                }
            }

            // Change tempo
            if (Read_encoder_inverse(EN_PB_Tempo, LOOP_stretch_int, 198, 1, 1))
            {
                AudioNoInterrupts();
                // Memorizza il tempo virtuale attuale
                LOOP_clock_memo = LOOP_Clock();

                // Update LOOP_stretch
                if (LOOP_stretch_int <= 100)
                {
                    LOOP_stretch = LOOP_stretch_int / 100.0;
                }
                else
                {
                    LOOP_stretch = 1.0 / (2.0f - LOOP_stretch_int / 100.0f);
                }

                // Update LOOP_clock
                LOOP_clock = LOOP_clock_memo * LOOP_stretch;
                AudioInterrupts();

                Display_MidiLoop.Loop_total_time();

                // Report
                Serial.print("LOOP_stretch: ");
                Serial.println(LOOP_stretch);
            }

            // Back to original tempo
            if (Read_pushbutton(EN_PB_Tempo))
            {
                AudioNoInterrupts();
                // Memorizza il tempo virtuale attuale
                LOOP_clock_memo = LOOP_Clock();

                // Aggiorna LOOP_stretch
                LOOP_stretch_int = 100;
                LOOP_stretch = 1.0;

                // Ricalcolo LOOP_clock
                LOOP_clock = LOOP_clock_memo;
                AudioInterrupts();

                Display_MidiLoop.Loop_total_time();

                Serial.print("LOOP_stretch: ");
                Serial.println(LOOP_stretch);
            }

            // Start/Stop all tracks
            if (Read_pushbutton(EN_PB_Loop))
            {
                // stop all tracks
                if (LOOP_run_button_state)
                {
                    LOOP_run_button_state = false;

                    AudioNoInterrupts();
                    // memorizza lo stato dei track prima di fermarli
                    for (auto local_track = 0; local_track < TRACKS; ++local_track)
                    {
                        LOOP_track_run_memo[local_track] = LOOP_track_run[local_track];
                        LOOP_track_run[local_track] = false;
                    }

                    // Interrompi i Player di loop
                    Players_Manager.Release_all_players_loop();

                    // Ferma il metronomo
                    LOOP_metronomo_run = false;

                    // Annulla l'ultima richiesta di aggiornamento proveniente da MidiReader
                    LOOP_metronomo_flag_IN[1] = false;
                    AudioInterrupts();

                    // Aggiorna (spegni) tutti i led
                    Loop_led_set.Request_all_LED_switch_off();

                    // Spegni i led del metronomo
                    LOOP_metronomo.Leds_off();

                    // Accendi led_0
                    LOOP_metronomo.Led_ON(0);
                }

                // enable all tracks
                else
                {
                    LOOP_run_button_state = true;

                    AudioNoInterrupts();
                    LOOP_restart_clock();

                    // il led 0 e' gia' acceso, riavvia il metronomo
                    LOOP_metronomo.metro_time = 0 + LOOP_metronomo.Read_metro_delta_ms();
                    LOOP_metronomo_run = true;
                    for (auto local_track = 0; local_track < TRACKS; ++local_track)
                    {
                        if (LOOP_track_run_memo[local_track])
                        {
                            LOOP_restart_procedure(local_track);
                        }
                    }
                    AudioInterrupts();
                }
            }
        }

        // Switch verso un TOOL
        if (Read_pushbutton(PB_Tools))
        {
            TOOLS_pushbutton = true;
            Shifters_manager.Switch_led(LED_Tools, true);

            switch (Switches_manager.Get_value(SwitchTools))
            {
            case SwToolsMixer:
            {
                Lilla_state_0 = MIDI_LOOP;
                Switch_to_MIXER();
            }
            break;

            case SwToolsDelay:
            {
                Lilla_state_0 = MIDI_LOOP;
                Golive_DELAY_SETTINGS();
            }
            break;

            case SwToolsSetup:
            {
                Switch_from_MIDI_LOOP_to_SETUP();
            }
            break;

            case SwToolsTest:
            {
                Switch_from_MIDI_LOOP_to_MIDI_MONITOR();
            }
            break;
            }
        }

        // Switch Mode
        if (Switches_manager.Get_change(SwitchModes))
        {
            switch (Switches_manager.Get_value(SwitchModes))
            {
            case SwModesSampler:
            {
                Switch_from_MIDI_LOOP_to_DIRECT_SAMPLING();
            }
            break;

            case SwModesLiveSampler:
            {
                Switch_from_MIDI_LOOP_to_LIVE_SAMPLING();
            }
            break;

            case SwModesPerformance:
            {
                Switch_from_MIDI_LOOP_to_PERFORMANCE();
            }
            break;

            case SwModesMidiLoop:
                break;
            }
        }

        // Edit Sounds
        for (auto Inst_id = 0; Inst_id < INSTRUMENTS; ++Inst_id)
        {
            if (Read_pushbutton(PB_Sound[Inst_id]))
            {
                if (Patch[Patch_id].Instrument[Inst_id].used)
                {
                    Lilla_state_0 = MIDI_LOOP;
                    Lilla_state = SOUND_EDIT;

                    Instrument_id = Inst_id;
                    Sound_id = Get_sound_id(Patch_id, Instrument_id);

                    samples_in_file = Get_samples_in_raw_file(Sound[Sound_id].file);
                    Noclick_max = S_Calc_Noclick_max(Preset[Instrument_id].use_Wavetable);
                    S_trim_step = S_Calc_trim_step(trim_speed);

                    S_flash_first = Get_next_raw_file_in_flash(-1);
                    S_sd_files = SdSoundSource::Catalog_count();

                    Display_Sound.Show_SOUND_page(Patch_id, Instrument_id);

                    // Menu
                    S_sound_original = S_Verify_is_Sound_original(Sound_id);
                    S_Select_menu_elements(); // updates "SO_menu_max" used by encoder_menu
                    Display_Sound.Show_SOUND_menu();

                    // Pointer
                    Pointer_Sound.Set_pointer_to_first_menu_element();
                    S_pointer = Pointer_Sound.Get_pointer();
                    Pointer_Sound.Display_pointer();

                    Performance_led_set.Restore_all_LED();

                    Display_Sound.Show_wave(Instrument_id);

                    Clear_UI_events();

                    // Report
                    Serial.print("Editing Instrument: ");
                    Serial.print(Instrument_id);
                    Print_Sound(Sound_id);
                }
            }
        }
    }
#pragma endregion // MIDI_LOOP

#pragma region[rgba(172, 203, 233, 0.2)]

    // *************************************************************
    // ********************      SETUP      ************************
    // *************************************************************
    if (Lilla_state == SETUP)
    {
        // Change Patch VOLUME
        if (Read_encoder(EN_PB_LineOutVol, volume_patch, PATCH_VOLUME_MAX, 0, 1))
        {
            // Publish the line-output volume to all presets and active players.
            AudioNoInterrupts();
            Players_Manager.Update_all_Preset_volume(Patch_id, Patch_volume_gain(volume_patch));
            Players_Manager.Broadcast_volume();
            AudioInterrupts();
        }

        // Set Key Step
        if (SET_menu == 2 && Read_encoder_inverse(EN_PB_Value, key_step, 3, 0, 1))
        {
            Display_Setup.SETUP_show_Key_step_value();
            Calc_pitch_from_note(key_step);
            Archive.Save_key_step(static_cast<uint8_t>(key_step));
        }

        // Set Prima ottava
        if (SET_menu == 3 && Read_encoder(EN_PB_Value, first_octave, 0, -2, 1))
        {
            Display_Setup.SETUP_show_First_octave_value();
        }

        // Change menu item  -  uint8_t SET_menu;
        result = Read_encoder_simple(EN_PB_Select);
        if (result != 0)
        {
            SET_menu = (SET_menu + result + SET_elements) % SET_elements;
            Display_Setup.SETUP_show_frame(SET_menu);

            Clear_UI_events();
        }

        // Choose menu item
        if (Read_pushbutton(EN_PB_Select))
        {
            const bool sd_missing = (SET_menu == value_SET_Convert || SET_menu == value_SET_Import || SET_menu == value_SET_Backup || SET_menu == value_SET_Restore) && !SD.begin(BUILTIN_SDCARD);
            switch (sd_missing ? -1 : SET_menu)
            {
            case -1: // Cancel SD operations before opening their confirmation dialogs.
                Show_popup_text("SD MISSING", ILI9341_WHITE, ILI9341_RED);
                delay(4500);
                Display_Setup.SETUP_show_SETUP_page();
                Display_Setup.SETUP_show_frame(SET_menu);
                Clear_UI_events();
                break;

            case 0:
            {
                int action = 0;
                Display_Setup.SETUP_show_convert_popup();
                Clear_UI_events();
                while (true)
                {
                    Shifters_manager.Update();
                    if (Read_encoder(EN_PB_Select, action, 1, 0, 1))
                    {
                        Display_Setup.SETUP_show_convert_frame(action);
                    }
                    if (Read_pushbutton(EN_PB_Select))
                    {
                        break;
                    }
                }
                Clear_UI_events();
                if (action == 1)
                {
                    SET_Prepare_user_audio();
                }
                Display_Setup.SETUP_show_SETUP_page();
                Display_Setup.SETUP_show_frame(SET_menu);
            }
            break;

            case 4: // switch to CC Settings
            {
                Lilla_state = CC_SETTINGS;

                display_wait = false;

                // Snapshot the existing Sound CC assignments before opening the assignment page.
                for (auto local_instrument_id = 0; local_instrument_id < INSTRUMENTS; ++local_instrument_id)
                {
                    CC_Sound_gain_cache[local_instrument_id] = CC_Sound_gain[local_instrument_id];
                }

                CC_lowpass_filter_cache = CC_lowpass_filter_value;
                Display_ControlChange.CC_show_ControlChange_page();

                // Draw every assignable CC destination before placing the selection frame.
                Display_ControlChange.CC_show_all_sound_gains();
                Display_ControlChange.CC_show_lowpass_filter_value();
                Display_ControlChange.CC_show_line_out_volume();

                Pointer_ControlChange.Set_pointer_to_return();

                Clear_UI_events();
            }
            break;

            case 1: // import audio files from SD
            {
                int action = 0;
                Display_Setup.SETUP_show_import_info_popup();
                Clear_UI_events();
                while (true)
                {
                    Shifters_manager.Update();
                    if (Read_encoder(EN_PB_Select, action, 1, 0, 1))
                    {
                        Display_Setup.SETUP_show_import_info_frame(action);
                    }
                    if (Read_pushbutton(EN_PB_Select))
                    {
                        break;
                    }
                }
                Clear_UI_events();
                Display_Setup.SETUP_show_SETUP_page();
                Display_Setup.SETUP_show_frame(SET_menu);
                if (action == 0)
                {
                    break;
                }
                const bool resume_controls = Trigger.Is_running();
                if (!P_Quiesce_audio_players())
                {
                    break;
                }

                // Import the selected audio files and track whether the Flash archive changed.
                bool flash_changed = false;
                if (SET_Copy_audio_files_from_SD_to_Flash(flash_changed))
                {
                    VFS_Make_VFS();
                    DS_seed_all_Recordings();
                    File_scanner.Read_all_file_data();

                    // switch off Tools LED
                    TOOLS_pushbutton = false;
                    Shifters_manager.Switch_led(LED_Tools, false);

                    Reload_system_state();
                }
                else
                {
                    // Cancellation can resume the old inventory; a failed destructive import cannot.
                    if (!flash_changed && resume_controls)
                    {
                        AudioNoInterrupts();
                        const bool ready = S_Fill_all_tables();
                        if (ready)
                        {
                            Midi_reader.Start();
                            Trigger.Start();
                        }
                        AudioInterrupts();
                    }

                    if (flash_changed)
                    {
                        Serial.println(F("RAW import failed; audio remains stopped. Retry the import."));
                    }
                    Display_Setup.SETUP_show_SETUP_page();
                    Display_Setup.SETUP_show_frame(SET_menu);
                }
            }
            break;

            case 6: // Restore configuration and Recording audio from the backup root.
            {
                Display_Storage.Confirm_config_import_popup();
                Display_Storage.Confirm_config_restore_frame(0);
                SET_Ask_if_IMPORT_EXPORT_setup();
                if (result == 0)
                {
                    Display_Setup.SETUP_show_SETUP_page();
                    Display_Setup.SETUP_show_frame(SET_menu);
                    break;
                }

                // check SD presence
                if (!SD.begin(BUILTIN_SDCARD))
                {
                    Display_Setup.SETUP_show_SETUP_page();
                    Display_Setup.SETUP_show_frame(SET_menu);
                    break;
                }

                if (!SD.exists("/RESTORE_FROM_BACKUP/LILLA_CONFIG.fram"))
                {
                    Display_Setup.SETUP_show_SETUP_page();
                    Display_Setup.SETUP_show_frame(SET_menu);
                    break;
                }
                else
                {
                    const bool resume_controls = Trigger.Is_running();
                    if (!P_Quiesce_audio_players())
                    {
                        break;
                    }
                    bool config_error = false;
                    if (!BACKUP_Restore(&config_error))
                    {
                        if (config_error)
                        {
                            // Validation failed before changing storage, but quiescing discarded the runtime tables.
                            if (resume_controls)
                            {
                                const bool audio_enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

                                AudioNoInterrupts();
                                const bool ready = S_Fill_all_tables();
                                if (ready)
                                {
                                    Midi_reader.Start();
                                    Trigger.Start();
                                }
                                if (audio_enabled)
                                {
                                    AudioInterrupts();
                                }
                            }

                            Display_Setup.SETUP_show_SETUP_page();
                            Display_Setup.SETUP_show_frame(SET_menu);
                            break;
                        }
                        Serial.println(F("Full restore failed: check configuration, audio CRCs and packet capacity. Retry from /RESTORE_FROM_BACKUP."));
                        Display_Storage.Config_import_FILE_error_popup();
                        delay(5000);
                        Reload_system_state();
                        break;
                    }
                    Serial.println(F("Configuration and Recording audio restored and verified."));

                    // switch off Tools LED
                    TOOLS_pushbutton = false;
                    Shifters_manager.Switch_led(LED_Tools, false);

                    Reload_system_state();
                }
            }
            break;

            case 5: // Create a new numbered backup with Recording audio.
            {
                Display_Storage.Confirm_config_export_popup();
                Display_Storage.Confirm_config_export_frame(0);
                SET_Ask_if_IMPORT_EXPORT_setup(true);
                if (result == 0)
                {
                    Display_Setup.SETUP_show_SETUP_page();
                    Display_Setup.SETUP_show_frame(SET_menu);
                    break;
                }

                // check SD presence
                if (SD.begin(BUILTIN_SDCARD))
                {
                    if (BACKUP_Export())
                    {
                        Display_Storage.Config_export_save_popup();
                    }
                    else
                    {
                        Display_Storage.Config_export_SD_error_popup();
                    }
                    delay(5000);
                    Display_Setup.SETUP_show_SETUP_page();
                    Display_Setup.SETUP_show_frame(SET_menu);
                }

                else
                {
                    Display_Storage.SD_missing(ILI9341_BLACK);
                    delay(5000);
                    Display_Setup.SETUP_show_SETUP_page();
                    Display_Setup.SETUP_show_frame(SET_menu);
                    break;
                }
            }
            break;

            case value_SET_SystemInfo:
                SET_Show_system_info();
                break;

            case 7: // Factory reset
            {
                Display_Storage.Confirm_factory_reset_popup();
                Display_Storage.Confirm_factory_reset_frame(0);

                SET_Ask_if_FACTORY_RESET();
                if (result == 0)
                {
                    Display_Setup.SETUP_show_SETUP_page();
                    Display_Setup.SETUP_show_frame(SET_menu);
                    break;
                }
                Display_Storage.Factory_reset_wait_popup();

                delay(3000); // per ripensamenti last minute!

                // switch off Tools LED
                TOOLS_pushbutton = false;
                Shifters_manager.Switch_led(LED_Tools, false);

                // Drain playback before changing persistent system data.
                if (!P_Quiesce_audio_players())
                {
                    break;
                }

                Factory_setup_FRAM();
                Reload_system_state();
            }
            break;

            default:
                PRINT_ERROR(F("Switch MISSING! "));
                break;
            }
        }

        // Switch verso un TOOL
        if (Switches_manager.Get_change(SwitchTools))
        {
            switch (Switches_manager.Get_value(SwitchTools))
            {
            case SwToolsMixer:
            {
                if (first_octave != first_octave_cache)
                {
                    Archive.Save_first_octave(first_octave);
                }
                Switch_to_MIXER();
            }
            break;

            case SwToolsDelay:
            {
                if (first_octave != first_octave_cache)
                {
                    Archive.Save_first_octave(first_octave);
                }

                Golive_DELAY_SETTINGS();
            }
            break;

            case SwToolsSetup:
                break;

            case SwToolsTest:
            {
                if (first_octave != first_octave_cache)
                {
                    Archive.Save_first_octave(first_octave);
                }

                Golive_MIDI_MONITOR();
            }
            break;
            }
        }
    }

    // Switch Mode
    if ((Lilla_state == SETUP || Lilla_state == CC_SETTINGS) && Read_pushbutton(PB_Tools))
    {
        if (Lilla_state == CC_SETTINGS)
        {
            CC_Save_settings();
        }

        TOOLS_pushbutton = false;
        Shifters_manager.Switch_led(LED_Tools, false);

        // Return from Tools to the operating mode selected by the hardware switch.
        switch (Switches_manager.Get_value(SwitchModes))
        {
        case SwModesSampler:
        {
            if (first_octave != first_octave_cache)
            {
                Archive.Save_first_octave(first_octave);
            }

            switch (Lilla_state_0)
            {
            case PERFORMANCE:
                Switch_to_DIRECT_SAMPLING();
                break;

            case DIRECT_SAMPLING:
                Lilla_state = DIRECT_SAMPLING;

                Display_Sampler.DS_page_upper();
                Display_Sampler.DS_page_lower(recording);

                // Menu
                DS_define_menu();
                Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

                // Pointer
                Pointer_Sampler.Set_pointer_to_first_menu_element();
                DS_local_pointer = Pointer_Sampler.Get_pointer();

                // Display the VU meter
                Display_Sampler.DS_bar(0, 0);
                Display_Sampler.DS_bar(1, 0);

                Clear_UI_events();
                break;

            case LIVE_SAMPLING:
                Switch_from_LIVE_SAMPLING_to_DIRECT_SAMPLING();
                break;

            case MIDI_LOOP:
                Switch_from_MIDI_LOOP_to_DIRECT_SAMPLING();
                break;

            default:
                PRINT_ERROR(F("Switch MISSING! "));
                break;
            }
        }
        break;

        case SwModesLiveSampler:
        {
            if (first_octave != first_octave_cache)
            {
                Archive.Save_first_octave(first_octave);
            }

            switch (Lilla_state_0)
            {
            case PERFORMANCE:
                Switch_from_PERFORMANCE_to_LIVE_SAMPLING();
                break;

            case DIRECT_SAMPLING:
                Switch_from_DIRECT_SAMPLING_to_LIVE_SAMPLING();
                break;

            case LIVE_SAMPLING:

                LS_refresh_LS_page();
                break;

            case MIDI_LOOP:
                Switch_from_MIDI_LOOP_to_LIVE_SAMPLING();
                break;

            default:
                PRINT_ERROR(F("Switch MISSING! "));
                break;
            }
        }
        break;

        case SwModesPerformance:
        {
            if (first_octave != first_octave_cache)
            {
                Archive.Save_first_octave(first_octave);
            }

            switch (Lilla_state_0)
            {
            case PERFORMANCE:
                Golive_with_PERFORMANCE(Patch_id);
                break;

            case DIRECT_SAMPLING:
                Switch_from_DIRECT_SAMPLING_to_PERFORMANCE();
                break;

            case LIVE_SAMPLING:
                Switch_from_LIVE_SAMPLING_to_PERFORMANCE();
                break;

            case MIDI_LOOP:
                Switch_from_MIDI_LOOP_to_PERFORMANCE();
                break;

            default:
                PRINT_ERROR(F("Switch MISSING! "));
                break;
            }
        }
        break;

        case SwModesMidiLoop:
        {
            if (first_octave != first_octave_cache)
            {
                Archive.Save_first_octave(first_octave);
            }
            switch (Lilla_state_0)
            {
            case PERFORMANCE:
                Switch_from_PERFORMANCE_to_MIDI_LOOP();
                break;

            case DIRECT_SAMPLING:
                Switch_from_DIRECT_SAMPLING_to_MIDI_LOOP();
                break;

            case LIVE_SAMPLING:
                Switch_from_LIVE_SAMPLING_to_MIDI_LOOP();
                break;

            case MIDI_LOOP:
                Golive_with_MIDI_LOOP(false);
                break;

            default:
                PRINT_ERROR(F("Switch MISSING! "));
                break;
            }
        }
        break;
        }
    }

#pragma endregion // SETUP

#pragma region CC Settings [rgba(250, 250, 168, 0.37)]

    // *************************************************************
    // ********************   CC_SETTINGS   ************************
    // *************************************************************
    if (Lilla_state == CC_SETTINGS)
    {
        // Move the CC selection and synchronize the value encoder with its assignment.
        auto CC_pointer = Pointer_ControlChange.Get_pointer();
        result = Read_encoder_simple(EN_PB_Select);
        if (result != 0 && Pointer_ControlChange.Move_pointer(result))
        {
            CC_pointer = Pointer_ControlChange.Get_pointer();

            Clear_UI_events();

            if (CC_pointer.field_name == field_CC_SoundGain)
            {
                CC_number = CC_Sound_gain[CC_pointer.instrument];
            }
            else if (CC_pointer.field_name == field_CC_LowpassFilter)
            {
                CC_number = CC_lowpass_filter_value;
            }
            else if (CC_pointer.field_name == field_CC_LineOutVolume)
            {
                CC_number = CC_line_out_volume;
            }
        }

        // Apply a manually selected CC number to the highlighted destination.
        if (Read_encoder(EN_PB_Value, CC_number, 127, 0, 1))
        {
            if (CC_pointer.field_name == field_CC_SoundGain)
            {
                CC_Sound_gain[CC_pointer.instrument] = CC_number;
                Display_ControlChange.CC_show_sound_gain(CC_pointer.instrument);
            }
            else if (CC_pointer.field_name == field_CC_LowpassFilter)
            {
                CC_lowpass_filter_value = CC_number;
                Display_ControlChange.CC_show_lowpass_filter_value();
            }
            else if (CC_pointer.field_name == field_CC_LineOutVolume)
            {
                CC_line_out_volume = CC_number;
                Display_ControlChange.CC_show_line_out_volume();
            }
        }

        // Clear the CC assignment for the highlighted destination.
        if (Read_pushbutton(EN_PB_Value))
        {
            if (CC_pointer.field_name == field_CC_SoundGain)
            {
                CC_Sound_gain[CC_pointer.instrument] = 0;
                Display_ControlChange.CC_show_sound_gain(CC_pointer.instrument);
            }
            else if (CC_pointer.field_name == field_CC_LowpassFilter)
            {
                CC_lowpass_filter_value = 0;
                Display_ControlChange.CC_show_lowpass_filter_value();
            }
            else if (CC_pointer.field_name == field_CC_LineOutVolume)
            {
                CC_line_out_volume = 0;
                Display_ControlChange.CC_show_line_out_volume();
            }
        }

        // Autolearning
        if (display_wait)
        {
            if (CC_pointer.field_name == field_CC_SoundGain)
            {
                CC_Sound_gain[CC_pointer.instrument] = CC_midi_controller;
                Display_ControlChange.CC_show_sound_gain(CC_pointer.instrument);
                CC_number = CC_Sound_gain[CC_pointer.instrument];
            }
            else if (CC_pointer.field_name == field_CC_LowpassFilter)
            {
                CC_lowpass_filter_value = CC_midi_controller;
                Display_ControlChange.CC_show_lowpass_filter_value();
                CC_number = CC_lowpass_filter_value;
            }
            else if (CC_pointer.field_name == field_CC_LineOutVolume)
            {
                CC_line_out_volume = CC_midi_controller;
                Display_ControlChange.CC_show_line_out_volume();
                CC_number = CC_line_out_volume;
            }
            display_wait = false;
        }

        // Return to SETUP
        if (Read_pushbutton(EN_PB_Select) && CC_pointer.field_name == field_CC_Return)
        {
            CC_Save_settings();
            Golive_SETUP();
        }
    }

    // Refresh instrument LEDs when the background-upload popup changes visibility.
    if (Display_Performance.P_update_upload_popup(Lilla_state == PERFORMANCE && PatchCache_Manager.Has_pending_copy(), P_pointer))
    {
        Performance_led_set.Restore_all_LED();
    }
}
#pragma endregion // CC_SETTINGS

// **************************************************************************************************************************
// **************************************************************************************************************************
// *************************************************   FUNCTIONS   **********************************************************
// **************************************************************************************************************************
// **************************************************************************************************************************

// Startup and encoder helper definitions.
inline void P_UpdatePatchOriginalAndMenu(void)
{
    // Recheck patch changes and redraw the menu if its original status changed.
    patch_original_0 = patch_original;
    patch_original = P_Verify_is_Patch_original(Patch_id);
    if (patch_original != patch_original_0)
    {
        P_Select_menu_elements();
        Display_Performance.P_show_Performance_menu();
    }
}

// Patch edit snapshots: capture and restore the editable model.
PatchEditSnapshot::PatchEditSnapshot(void)
{
    // Capture the editable model while preserving the caller's audio IRQ state.
    const bool enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

    AudioNoInterrupts();
    patch = Patch[patch_id];
    for (int instrument_id = 0; instrument_id < INSTRUMENTS; ++instrument_id)
    {
        if (patch.Instrument[instrument_id].used && !Capture_sound(patch.Instrument[instrument_id].sound_id))
        {
            break;
        }
    }
    if (enabled)
    {
        AudioInterrupts();
    }
}

PatchEditSnapshot::~PatchEditSnapshot(void)
{
    // Release the Sound copies owned by this edit snapshot.
    delete[] sounds;
}

bool PatchEditSnapshot::Capture_sound(int sound_id)
{
    // Capture each Sound once, growing the snapshot storage as needed and reporting allocation failures.
    if (!valid || sound_id < 0 || sound_id >= SOUNDS_MAX + 2)
    {
        valid = false;
        audio_tables_error_pending = true;
        return false;
    }
    for (size_t i = 0; i < count; ++i)
    {
        if (sounds[i].sound_id == sound_id)
        {
            return true;
        }
    }
    if (count == capacity)
    {
        const size_t next_capacity = capacity == 0 ? INSTRUMENTS : (capacity * 2 > SOUNDS_MAX + 2 ? SOUNDS_MAX + 2 : capacity * 2);
        SavedSound *expanded = new (std::nothrow) SavedSound[next_capacity];
        if (expanded == nullptr)
        {
            valid = false;
            audio_tables_error_pending = true;
            return false;
        }
        if (count != 0)
        {
            memcpy(expanded, sounds, count * sizeof(SavedSound));
        }
        delete[] sounds;
        sounds = expanded;
        capacity = next_capacity;
    }
    const bool enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

    AudioNoInterrupts();
    sounds[count].sound_id = sound_id;
    sounds[count].value = Sound[sound_id];
    ++count;
    if (enabled)
    {
        AudioInterrupts();
    }
    return true;
}

const Sound_struct *PatchEditSnapshot::Find_sound(int sound_id) const
{
    // Find the saved Sound in this snapshot, or report that it was not captured.
    for (size_t i = 0; i < count; ++i)
    {
        if (sounds[i].sound_id == sound_id)
        {
            return &sounds[i].value;
        }
    }
    return nullptr;
}

void PatchEditSnapshot::Restore(void) const // Restore the model and note maps after a failed preparation; published presets remain unchanged.
{
    const bool enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

    AudioNoInterrupts();
    Patch_id = patch_id;
    Patch[patch_id] = patch;
    for (size_t i = 0; i < count; ++i)
    {
        Sound[sounds[i].sound_id] = sounds[i].value;
    }
    P_Update_all_maps_Instrument_for_notes();
    if (enabled)
    {
        AudioInterrupts();
    }
}

// ***************************************************************************************************************
// **********************************                   TABLES                  **********************************
// ***************************************************************************************************************
FLASHMEM void Compile_tables(void)
{
    // Build lookup tables required by playback and the interface.
    const float value_float = 16.0;
    Serial.println("void Compile_tables(void)");

    // Compute segment slopes for envelope and waveform interpolation.
    for (auto i = 0; i < 10; ++i)
    {
        m_exp_table[i] = exp_table[i + 1] - exp_table[i];
        Serial.println(m_exp_table[i], 20);

        m_sin_table[i] = sin_table[i + 1] - sin_table[i];
        m_decay_table[i] = decay_table[i + 1] - decay_table[i];
        m_release_table[i] = release_table[i + 1] - release_table[i];
    }

    // Build equal-power left and right gains for every pan position.
    for (auto i = 0; i <= 32; ++i)
    {
        pan_gain_L_table[i] = sin((value_float - (i - 16)) * 0.049087f); // Left channel , 0.049087 = M_PI/64.0
        pan_gain_R_table[i] = sin((value_float + (i - 16)) * 0.049087f); // Right channel , 0.049087 = M_PI/64.0
    }
}

// ***************************************************************************************************************
// **********************************                 UTILITIES                 **********************************
// ***************************************************************************************************************

void Calc_pitch_from_note(const int &key_step)
{
    // Recalculate the note pitch multipliers for the selected keyboard scale.
    const float keys = static_cast<float>(12 << key_step); // 12, 24, 48 or 96 MIDI keys per octave.

    // Enable this instrument for every note on its assigned MIDI channel.
    for (auto note = 0; note < NOTE_NUMBERS; ++note)
    {
        pitch_from_note[note] = pow(2.0f, (note - 60.0f) / keys); // array used to translate note number to pitch value
    }

    return;
}

// ***************************************************************************************************************
// **********************************          INSTRUMENT MAPPING               **********************************
// ***************************************************************************************************************

void P_Reset_map_Instrument_for_notes(const int instrument_id)
{
    // Enable this instrument for every note on its assigned MIDI channel.
    for (auto note = 0; note < NOTE_NUMBERS; ++note)
    {
        bitWrite(map_instrument_for_note[Get_midi_channel(Patch_id, instrument_id)][note], instrument_id, 0);
    }
}

void P_Delete_one_map_Instrument_for_notes(const int instrument_id)
{
    // Enable this instrument for every note on its assigned MIDI channel.
    for (auto note = 0; note < NOTE_NUMBERS; ++note)
    {
        bitWrite(map_instrument_for_note[Get_midi_channel(Patch_id, instrument_id)][note], instrument_id, 0);
    }
}

void P_Update_all_maps_Instrument_for_notes()
{
    // Rebuild the mapping from MIDI channel and note to patch instruments.
    P_Reset_all_maps_Instrument_for_notes();
    for (auto instrument_id = 0; instrument_id < INSTRUMENTS; ++instrument_id)
    {
        if (Patch[Patch_id].Instrument[instrument_id].used)
        {
            Update_map_Instrument_for_notes(Patch[Patch_id].Instrument[instrument_id].from_note, Patch[Patch_id].Instrument[instrument_id].to_note, instrument_id);
        }
    }
}

void S_Map_one_Instrument_for_all_notes(const int instrument_id)
{
    // Replace the note map with this instrument on every note of its assigned MIDI channel.
    P_Reset_all_maps_Instrument_for_notes();

    // Enable this instrument for every note on its assigned MIDI channel.
    for (auto note = 0; note < NOTE_NUMBERS; ++note)
    {
        bitWrite(map_instrument_for_note[Get_midi_channel(Patch_id, instrument_id)][note], instrument_id, 1);
    }
}

void P_Reset_all_maps_Instrument_for_notes()
{
    // Clear all instrument mappings for MIDI channels and notes.
    for (auto midi_ch = 0; midi_ch < 16; ++midi_ch)
    {
        // Enable this instrument for every note on its assigned MIDI channel.
        for (auto note = 0; note < NOTE_NUMBERS; ++note)
        {
            map_instrument_for_note[midi_ch][note] = 0;
        }
    }
}

// ***************************************************************************************************************
// **********************************                 PERFORMANCE               **********************************
// ***************************************************************************************************************

FLASHMEM void P_Delete_all_Patches_and_Sounds(void)
{
    // Delete all patch and Sound metadata.
    const Patch_struct empty_patch{};

    // Clear every patch slot in RAM and persistent storage.
    for (auto patch_id = 0; patch_id < PATCHES_MAX; ++patch_id)
    {
        Patch[patch_id] = empty_patch;
    }

    Sound_struct empty_sound{};
    empty_sound.data = 2;

    // Clear every Sound slot in RAM and persistent storage.
    for (auto sound_id = 0; sound_id < SOUNDS_MAX; ++sound_id)
    {
        Sound[sound_id] = empty_sound;
    }
}

void P_Read_all_Patches(void)
{
    // Load every persistent patch slot into the in-memory patch model.
    for (auto patch_id = 0; patch_id < PATCHES_MAX; ++patch_id)
    {
        Archive.Read_Patch(patch_id);
    }
}

void P_Update_Patches_number(void)
{
    // Recount the patch slots currently in use.
    patches_number = 0;
    for (auto patch_id = 0; patch_id < PATCHES_MAX; ++patch_id)
    {
        if (Patch[patch_id].used)
        {
            ++patches_number;
        }
    }
}

uint8_t P_Get_first_Patch_id_existing(void)
{
    // Find the first patch slot in use.
    for (auto patch_id = 0; patch_id < PATCHES_MAX; ++patch_id)
    {
        if (Patch[patch_id].used)
        {
            return patch_id;
        }
    }

    return 0;
}

uint8_t P_Get_next_Patch_id_existing(void)
{
    // Find the next existing patch relative to the current selection.
    uint8_t patch_id = Patch_id;
    do
    {
        ++patch_id;
        if (patch_id == PATCHES_MAX)
        {
            return Patch_id;
        }
        else if (Patch[patch_id].used)
        {
            return patch_id;
        }
    } while (1);
}

uint8_t P_Get_previous_Patch_id_existing(void)
{
    // Find the previous existing patch relative to the current selection.
    int patch_id = Patch_id;
    do
    {
        --patch_id;
        if (patch_id == -1)
        {
            return Patch_id;
        }
        if (Patch[patch_id].used)
        {
            return patch_id;
        }
    } while (1);
}

bool P_Verify_if_Instrument_original(const int patch_id, const int instrument_id)
{
    // Treat two unused slots as unchanged; otherwise compare both the instrument settings and its Sound.
    if (!Patch[patch_id].Instrument[instrument_id].used && !Patch_cache_P.Instrument[instrument_id].used)
    {
        return true;
    }

    return (Patch[patch_id].Instrument[instrument_id] == Patch_cache_P.Instrument[instrument_id]) && S_Verify_is_Sound_original(Get_sound_id(patch_id, instrument_id));
}

bool P_Rebuild_patch_old(void)
{
    // Restore the previous performance patch only after its tables are ready; call with audio interrupts disabled.
    Preset_struct next_presets[INSTRUMENTS] = {};
    uint16_t tables_mask = 0;
    if (!P_Prepare_audio_tables(Patch_id_old, Patch_volume_gain(volume_patch), next_presets, tables_mask, true))
    {
        audio_tables_error_pending = true;
        return false;
    }

    if (!Players_Manager.Activate_prepared_presets(next_presets))
    {
        Audio_tables.Cancel_prepare();
        audio_tables_error_pending = true;
        return false;
    }
    Players_Manager.Release_softly_all_players(Patch_id);
    Players_statistics.Reset_total_Players_per_instrument();
    Patch_id = Patch_id_old;
    if (Patch_id == Capture_new_patch)
    {
        Delay_manager.New_values(&Capture_patch_delay);
    }
    P_Update_line_of_all_instruments();
    P_Update_all_maps_Instrument_for_notes();
    return true;
}

FLASHMEM int P_Ask_if_change_Patch(void)
{
    // Show the patch-change dialog and return the selected action.
    bool confirmation = false;
    int action = 0;

    // Show the save-changes choices with cancellation selected initially.
    Display_Performance.P_Confirm_patch_change_popup();
    Display_Performance.P_Confirm_patch_change_popup_frame(0);
    delay(200);

    Serial.println("OK P_Ask_if_change_Patch(void)");

    // Wait for an explicit encoder-button confirmation of the selected action.
    Clear_UI_events();
    while (!confirmation)
    {
        Shifters_manager.Update();

        if (Read_encoder(EN_PB_Select, action, 2, 0, 1))
        {
            Display_Performance.P_Confirm_patch_change_popup_frame(action);
        }

        if (Read_pushbutton(EN_PB_Select))
        {
            confirmation = true;
        }
    }
    Clear_UI_events();

    return action;
}

FLASHMEM bool P_Ask_if_delete_this_Patch(void)
{
    // Ask whether to delete the current patch; return true if confirmed.
    bool confirmation = false;
    int action = 0; // CANCEL

    // Show the deletion choices with the non-destructive option selected.
    Display_Performance.P_Confirm_patch_delete_popup();
    Display_Performance.P_Confirm_patch_delete_popup_frame(0);
    delay(200);

    // Wait for an explicit confirmation before returning the deletion decision.
    Clear_UI_events();
    while (!confirmation)
    {
        Shifters_manager.Update();

        if (Read_encoder(EN_PB_Select, action, 1, 0, 1))
        {
            Display_Performance.P_Confirm_patch_delete_popup_frame(action);
        }
        if (Read_pushbutton(EN_PB_Select))
        {
            confirmation = true;
        }
    }
    Clear_UI_events();

    return (action == 1 ? true : false);
}

bool P_Jump_to_Patch(uint8_t next_patch)
{
    // Publish the destination patch only after its presets and tables are ready.
    Delay_data_struct next_delay{};
    Archive.Read_Delay(next_patch, next_delay);
    Preset_struct next_presets[INSTRUMENTS] = {};
    uint16_t next_tables_mask = 0;
    if (!P_Prepare_audio_tables(next_patch, Patch_volume_gain(volume_patch), next_presets, next_tables_mask, true))
    {
        audio_tables_error_pending = true;
        return false;
    }

    const bool enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

    AudioNoInterrupts();
    if (!Players_Manager.Activate_prepared_presets(next_presets))
    {
        Audio_tables.Cancel_prepare();
        audio_tables_error_pending = true;
        if (enabled)
        {
            AudioInterrupts();
        }
        return false;
    }

    // Release the outgoing patch and publish the new patch identity, delay and note mappings together.
    Players_Manager.Release_softly_all_players(Patch_id);
    Players_statistics.Reset_total_Players_per_instrument();
    Patch_id = next_patch;
    Delay_manager.New_values(&next_delay);
    P_Update_all_maps_Instrument_for_notes();
    Players_Manager.Update_all_Preset_volume(Patch_id, Patch_volume_gain(volume_patch));
    uint8_t active_bank_mask = 0;
    for (uint8_t instrument_id = 0; instrument_id < INSTRUMENTS; ++instrument_id)
    {
        active_bank_mask |= Audio_tables.Get_active_pointers(instrument_id).bank_mask;
    }
    if (enabled)
    {
        AudioInterrupts();
    }
    Serial.print(F("AudioTables patch activated, bank mask: 0x"));
    Serial.print(active_bank_mask, HEX);
    Serial.print(F(", instruments: 0x"));
    Serial.println(next_tables_mask, HEX);
    Patch_id_old = Patch_id;
    Patch_cache_P = Patch[Patch_id];
    S_Copy_all_Sound_to_Sound_cache_P();
    if (Capture_new_patch >= 0 && !Patch[Capture_new_patch].used)
    {
        Capture_new_patch = -1;
        Capture_target = -1;
    }
    LS_Capture_collect();
    P_Update_Patches_number();
    Golive_with_PERFORMANCE(Patch_id);
    return true;
}

FLASHMEM bool P_Delete_saved_patch(int patch_id)
{
    // Commit the patch removal before releasing any of its Sound records.
    Patch[patch_id].used = false;
    if (Archive.Save_Patch(patch_id) != LillaFRAM_2x512::ERROR_0)
    {
        Patch[patch_id].used = true;
        Golive_with_PERFORMANCE(Patch_id);
        Show_popup_text("PATCH DELETE FAILED", ILI9341_WHITE, ILI9341_RED);
        return false;
    }

    // The patch is now deleted; distinguish a later Sound cleanup failure from deletion failure.
    for (int instrument_id = 0; instrument_id < INSTRUMENTS; ++instrument_id)
    {
        if (Patch[patch_id].Instrument[instrument_id].used)
        {
            Sound[Get_sound_id(patch_id, instrument_id)].used = false;
        }
    }
    P_Update_Patches_number();
    if (!S_Save_all_Sounds_changed())
    {
        Golive_with_PERFORMANCE(Patch_id);
        Show_popup_text("PATCH DELETED", "SOUND CLEANUP FAILED", ILI9341_WHITE, ILI9341_RED);
        return false;
    }
    return true;
}

FLASHMEM bool P_Save_current_patch(void)
{
    // Keep the saved baseline unchanged unless every persistent component was written.
    if (!S_Save_all_Sounds_changed())
    {
        return false;
    }
    if (Archive.Save_Delay(Patch_id, Delay_data) != LillaFRAM_2x512::ERROR_0)
    {
        return false;
    }
    return Archive.Save_Patch(Patch_id) == LillaFRAM_2x512::ERROR_0;
}

FLASHMEM bool P_Save_current_patch_as_new(void)
{
    // Prepare the cloned patch before saving its sounds and metadata.
    if (!LS_Capture_materialize())
    {
        Golive_with_PERFORMANCE(Patch_id);
        return false;
    }

    const Delay_data_struct cloned_delay = Delay_data;
    const bool enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

    AudioNoInterrupts();
    PatchEditSnapshot previous;
    const int new_patch = S_Get_Patch_id_free();
    if (!previous.valid || new_patch < 0)
    {
        if (enabled)
        {
            AudioInterrupts();
        }
        return false;
    }
    const Patch_struct unused_patch = Patch[new_patch];
    if (!S_Pull_all_Sound_from_Sound_cache_P(&previous))
    {
        previous.Restore();
        if (enabled)
        {
            AudioInterrupts();
        }
        return false;
    }

    // Restore the source patch and copy the edited model into the free patch slot.
    Patch[previous.patch_id] = Patch_cache_P;
    Patch[new_patch] = previous.patch;
    bool complete = true;

    // Allocate independent Sound slots for every used instrument in the clone.
    for (uint8_t instrument_id = 0; instrument_id < INSTRUMENTS; ++instrument_id)
    {
        if (!Patch[new_patch].Instrument[instrument_id].used)
        {
            continue;
        }
        const int sound_id = S_Get_sound_free();
        if (sound_id < 0)
        {
            complete = false;
            break;
        }
        const Sound_struct *source = previous.Find_sound(previous.patch.Instrument[instrument_id].sound_id);
        if (source == nullptr)
        {
            complete = false;
            break;
        }
        const Sound_struct cloned_sound = *source;
        if (!previous.Capture_sound(sound_id))
        {
            complete = false;
            break;
        }
        Sound[sound_id] = cloned_sound;
        Patch[new_patch].Instrument[instrument_id].sound_id = sound_id;
    }

    // Publish the clone only if all Sound copies and replacement tables are ready.
    Patch_id = new_patch;
    if (!complete || !S_Fill_all_tables())
    {
        Patch[new_patch] = unused_patch;
        previous.Restore();
        if (enabled)
        {
            AudioInterrupts();
        }
        return false;
    }

    // Release voices from the previous patch and rebuild MIDI note routing.
    Players_Manager.Release_softly_all_players(previous.patch_id);
    Players_statistics.Reset_total_Players_per_instrument();
    P_Update_all_maps_Instrument_for_notes();
    if (enabled)
    {
        AudioInterrupts();
    }

    // Keep the active clone discardable until its first complete save succeeds.
    if (Capture_new_patch != previous.patch_id)
    {
        Capture_return_patch = previous.patch_id;
    }
    Capture_new_patch = Patch_id;
    Capture_patch_delay = cloned_delay;
    Patch_cache_P = unused_patch;
    if (Capture_target == previous.patch_id)
    {
        Capture_target = Patch_id;
    }
    P_Update_Patches_number();

    // Retain the unsaved clone in RAM on failure; Save retries and Exit discards it.
    if (!P_Save_current_patch())
    {
        Golive_with_PERFORMANCE(Patch_id);
        return false;
    }

    // Finalize saved captures and refresh the new patch's reference metadata and page.
    LS_Capture_finish_save();
    Archive.Copy_Patch_from_RAM_to_SD(Patch_id);
    P_Update_Patches_number();
    Patch_cache_P = Patch[Patch_id];
    S_Copy_all_Sound_to_Sound_cache_P();
    P_Update_line_of_all_instruments();
    Golive_with_PERFORMANCE(Patch_id);
    Print_Patch(Patch_id);
    return true;
}

void P_Macro_Instrument_editing(const int patch_id, const int instrument_id, const int element)
{
    // Apply an instrument edit and publish the related playback changes.
    switch (element)
    {
    case value_P_Tone: // TONE
        Display_Performance.P_show_Tone_value(patch_id, instrument_id, true);
        break;

    case value_P_Precedence: // Precedence
        Display_Performance.P_show_Precedence_value(patch_id, instrument_id, true);
        break;

    case value_P_Midi: // Midi (channel)
        Display_Performance.P_show_Midi_value(patch_id, instrument_id, true);
        break;

    case value_P_RootKey: // Root key
        Display_Performance.P_show_RootKey_value(patch_id, instrument_id, true);
        break;

    case value_P_FromKey: // From Key
        Display_Performance.P_show_FromKey_value(patch_id, instrument_id, true);
        break;

    case value_P_ToKey: // To key
        Display_Performance.P_show_ToKey_value(patch_id, instrument_id, true);
        break;

    case value_P_Pan: // Pan
        Display_Performance.P_show_Pan_value(patch_id, instrument_id, true);
        break;

    case value_P_Gain: // Gain
        Display_Performance.P_show_Gain_value(patch_id, instrument_id, true);
        break;
    }
}

bool P_Verify_is_Patch_original(const int patch_id)
{
    // Compare a patch and its used instruments with the reference metadata.
    if (patch_id == Capture_new_patch)
    {
        return false;
    }

    bool result = true;

    if (Patch[patch_id].instruments == Patch_cache_P.instruments)
    {
        for (auto instrument_id = 0; instrument_id < INSTRUMENTS; ++instrument_id)
        {
            result = result && P_Verify_if_Instrument_original(patch_id, instrument_id);
        }

        Serial.print("VERIFY_is_Patch_original: ");
        Serial.println(result);

        return result;
    }
    else
    {
        return false;
    }
}

void P_Select_menu_elements(void)
{
    // voices that can be displayed
    Menu_P[value_P_Exit] = true;
    Menu_P[value_P_Save] = true;
    Menu_P[value_P_Clone] = true;
    Menu_P[value_P_SaveAsNew] = true;
    Menu_P[value_P_DeletePatch] = true;

    if (exibition)
    {
        Menu_P[value_P_Save] = false;        // Save
        Menu_P[value_P_Clone] = false;       // Clone
        Menu_P[value_P_SaveAsNew] = false;   // SaveAsNew
        Menu_P[value_P_DeletePatch] = false; // DropPatch
    }

    if (patch_original)
    {
        Menu_P[value_P_Exit] = false;      // Exit
        Menu_P[value_P_Save] = false;      // Save
        Menu_P[value_P_SaveAsNew] = false; // SaveAsNew
    }

    if (!patch_original)
    {
        Menu_P[value_P_Clone] = false; // Clone
    }

    if (patches_number == PATCHES_MAX)
    {
        Menu_P[value_P_Clone] = false;     // Clone
        Menu_P[value_P_SaveAsNew] = false; // SaveAsNew
    }

    if (patches_number == 1)
    {
        Menu_P[value_P_DeletePatch] = false;
    }

    if (S_Get_sounds_free() < Patch[Patch_id].instruments)
    {
        Menu_P[value_P_Clone] = false;     // Clone
        Menu_P[value_P_SaveAsNew] = false; // SaveAsNew
    }

    P_menu_max = Menu_P[value_P_Exit] + Menu_P[value_P_Save] + Menu_P[value_P_Clone] + Menu_P[value_P_SaveAsNew] + Menu_P[value_P_DeletePatch] - 1;
}

// ***************************************************************************************************************
// **********************************           SOUND, INSTRUMENT              ***********************************
// ***************************************************************************************************************

FLASHMEM const char *S_Auto_tune_pitch(int sound_id)
{
    // Tune the selected loop; return null on success or the reason it could not be tuned.
    const auto &sound = Sound[sound_id];
    if (sound.B <= sound.A)
    {
        return "AUTO-TUNE: INVALID RANGE";
    }

    // A timed-out request keeps draining its complete window. Never overwrite its samples.
    const uint32_t pending_started = millis();
    while (!AutoTune_input.Idle())
    {
        if (static_cast<uint32_t>(millis() - pending_started) >= 100u)
        {
            return "AUTO-TUNE: AUDIO BUSY";
        }
        yield();
    }

    // Resolve the selected audio source and reject a truncated playback range.
    const AudioFileSource source = PatchCache_Manager.Get_source(sound.file, sound.A, sound.B);
    if (source.first_sample + source.samples <= sound.B)
    {
        return "AUTO-TUNE: SOURCE UNAVAILABLE";
    }

    // Reserve fixed analysis buffers for normal windows and short loops.
    DMAMEM static int16_t window[1024];
    DMAMEM static int16_t short_loop[1024];
    const uint32_t length = sound.B - sound.A + 1u;
    const bool short_grain = length < 1024u;
    const bool looping = sound.mode >= LOOP_FWD;
    const bool pingpong = sound.mode == LOOP_FWD_REV || sound.mode == LOOP_REV_FWD;
    const auto &preset = Preset[Instrument_id];
    const uint32_t crossfade = looping && !pingpong ? static_cast<uint32_t>(preset.Noclick) : 0u;
    const uint32_t period = pingpong ? 2u * (length - 1u) : length - crossfade;

    // Acquire the prepared lookup tables needed to analyze short grains.
    AudioTables::Pointers tables;
    if (short_grain)
    {
        AudioNoInterrupts();
        tables = Audio_tables.Get_active_pointers(Instrument_id, preset);
        AudioInterrupts();

        // Reject tuning when the playback tables required by the selected mode are unavailable.
        if ((preset.use_Wavetable && tables.wavetable == nullptr) || (looping && crossfade > 0 && tables.noclick == nullptr))
        {
            return "AUTO-TUNE: TABLES UNAVAILABLE";
        }

        if (!preset.use_Wavetable)
        {
            if (source.storage == Psram && source.psram_ptr != nullptr)
            {
                memcpy(short_loop, source.psram_ptr + (sound.A - source.first_sample), length * sizeof(int16_t));
            }
            else if (!LillaSerialFlashFile::Read_audio_samples(sound.file, short_loop, sound.A, length))
            {
                return "AUTO-TUNE: READ FAILED";
            }
        }
    }

    // Initialize the peak search across the analysis windows.
    float peak = 0.0f;
    unsigned int peak_bin = 0;
    float left = 0.0f;
    float right = 0.0f;
    const uint32_t positions = length > 1024u ? length - 1024u : 0u;
    const unsigned int windows = positions == 0 ? 1 : 4;

    for (unsigned int pass = 0; pass < windows; ++pass)
    {
        const uint32_t first = sound.A + (windows == 1 ? 0u : positions * pass / (windows - 1u));

        if (short_grain)
        {
            // Repeat loop playback periods; preserve one-shot direction and pad the remaining FFT window with silence.
            for (uint32_t i = 0; i < 1024u; ++i)
            {
                if (!looping)
                {
                    if (i >= length)
                    {
                        window[i] = 0;
                    }
                    else if (preset.use_Wavetable)
                    {
                        window[i] = tables.wavetable[sound.mode == ONCE_REV ? length - 1u - i : i];
                    }
                    else
                    {
                        window[i] = short_loop[sound.mode == ONCE_REV ? length - 1u - i : i];
                    }
                }
                else
                {
                    const uint32_t phase = i % period;
                    if (preset.use_Wavetable)
                    {
                        window[i] = tables.wavetable[phase];
                    }
                    else if (pingpong)
                    {
                        window[i] = short_loop[phase < length ? phase : period - phase];
                    }
                    else if (sound.mode == LOOP_REV)
                    {
                        const uint32_t index = period - 1u - phase;
                        window[i] = index < crossfade ? tables.noclick[index] : short_loop[index];
                    }
                    else
                    {
                        const uint32_t plain = length - 2u * crossfade;
                        window[i] = phase < plain ? short_loop[crossfade + phase] : tables.noclick[phase - plain];
                    }
                }
            }
        }
        else if (source.storage == Psram && source.psram_ptr != nullptr)
        {
            memcpy(window, source.psram_ptr + (first - source.first_sample), sizeof(window));
        }
        else if (!LillaSerialFlashFile::Read_audio_samples(sound.file, window, first, 1024))
        {
            return "AUTO-TUNE: READ FAILED";
        }

        // Measure the DC component before normalizing the analysis window.
        int32_t sum = 0;
        for (int16_t sample : window)
        {
            sum += sample;
        }

        // Remove the DC component and measure the remaining signal amplitude.
        const int32_t mean = sum / 1024;
        int32_t amplitude = 0;
        for (int16_t sample : window)
        {
            amplitude = max(amplitude, abs(static_cast<int32_t>(sample) - mean));
        }

        // Reject a nearly silent window before computing its spectrum.
        if (amplitude <= 2)
        {
            continue;
        }

        // Normalize only the analysis copy so quiet recordings retain FFT precision.
        for (int16_t &sample : window)
        {
            sample = (static_cast<int32_t>(sample) - mean) * 30000 / amplitude;
        }

        AutoTune_fft.available();

        // Submit the prepared window to the audio FFT input.
        AudioNoInterrupts();
        AutoTune_input.Begin(window);
        AudioInterrupts();

        // Wait for the FFT input to consume the window, with a bounded timeout.
        const uint32_t started = millis();
        while (!AutoTune_input.Idle())
        {
            if (static_cast<uint32_t>(millis() - started) >= 100u)
            {
                return "AUTO-TUNE: FFT TIMEOUT";
            }
            yield();
        }

        // The feeder precedes the FFT in the audio IRQ. After all eight blocks, the last output contains only this window, even when the FFT retained 512 old samples.
        if (!AutoTune_fft.available())
        {
            return "AUTO-TUNE: FFT NO RESULT";
        }

        // Scale spectral magnitudes back to the original signal before comparing peaks.
        const float original_scale = amplitude / 30000.0f;
        for (unsigned int bin = 1; bin < 511; ++bin)
        {
            const float magnitude = AutoTune_fft.read(bin) * original_scale;
            if (magnitude > peak)
            {
                peak = magnitude;
                peak_bin = bin;
                left = AutoTune_fft.read(bin - 1) * original_scale;
                right = AutoTune_fft.read(bin + 1) * original_scale;
            }
        }
    }
    if (peak <= 0.0f)
    {
        return "AUTO-TUNE: NO SIGNAL";
    }

    // Interpolate around the strongest FFT bin to refine the frequency estimate.
    const float curvature = left - 2.0f * peak + right;
    const float offset = curvature < 0.0f ? constrain(0.5f * (left - right) / curvature, -0.5f, 0.5f) : 0.0f;
    float source_frequency = (peak_bin + offset) * AUDIO_SAMPLE_RATE / 1024.0f;

    if (short_grain && looping && period <= 1024u)
    {
        // A repeated short loop has spectral lines at integer multiples of its exact period.
        const float harmonic = max(1.0f, roundf(source_frequency * period / AUDIO_SAMPLE_RATE));
        source_frequency = harmonic * AUDIO_SAMPLE_RATE / period;
    }

    // Convert the detected frequency to the nearest MIDI note and pitch correction.
    const float frequency = source_frequency * powf(2.0f, sound.pitch / 192.0f);
    const float nearest_note = roundf(69.0f + 12.0f * log2f(frequency / 440.0f));
    const float target_frequency = 440.0f * powf(2.0f, (nearest_note - 69.0f) / 12.0f);
    const int corrected_pitch = static_cast<int>(sound.pitch + roundf(192.0f * log2f(target_frequency / frequency)));

    // Reject a pitch correction outside the Sound's supported range.
    if (corrected_pitch < -96 || corrected_pitch > 96)
    {
        return "AUTO-TUNE: PITCH LIMIT";
    }

    Sound[sound_id].pitch = corrected_pitch;

    return nullptr;
}

void S_Refresh_source_limits(bool force)
{
    // Keep the Sound display aligned with the preset source without scanning players or blocking audio.
    static uint32_t last_ms = 0;
    static int displayed_instrument = -1;
    static int displayed_file = -1;
    static float displayed_pitch_limit = -1.0f;
    static int displayed_voices = -1;
    const uint32_t now_ms = millis();
    if (!force && static_cast<uint32_t>(now_ms - last_ms) < 20u)
    {
        return;
    }
    last_ms = now_ms;

    // Derive the visible pitch limit from the committed playback source.
    const auto &preset = Preset[Instrument_id];
    const bool live = preset.file >= FIRST_LIVE_SAMPLING_FILE && !SdSoundSource::Is_sd(preset.file);
    const float limit = preset.file == SdSoundSource::PREVIEW ? 8.0f : Playback_pitch_limit(preset.use_Wavetable, preset.source.storage == Psram, live);
    const int voices = PLAYERS;

    // Redraw the source limits only when their values or selected source change.
    if (force || displayed_instrument != Instrument_id || displayed_file != preset.file || displayed_pitch_limit != limit || displayed_voices != voices)
    {
        Display_Sound.Show_players_Pitch_max_value(Instrument_id); // Redraw only changed limits, except when a new page entry requires a fresh display.
        displayed_instrument = Instrument_id;
        displayed_file = preset.file;
        displayed_pitch_limit = limit;
        displayed_voices = voices;
    }
}

bool S_Verify_is_Sound_original(const int sound_id)
{
    // Compare the Sound against its sampler editing baseline or the saved patch baseline.
    if (Lilla_state_0 == DIRECT_SAMPLING && sound_id >= SOUNDS_MAX)
    {
        return Sound[sound_id] == DS_sound_before_edit[sound_id - SOUNDS_MAX];
    }
    return Sound[sound_id] == S_Sound_cache_P[sound_id];
}

void S_Copy_all_Sound_to_Sound_cache_P(void)
{
    // Snapshot all regular Sounds as the baseline for detecting unsaved patch edits.
    for (auto sound_id = 0; sound_id < SOUNDS_MAX; ++sound_id)
    {
        S_Sound_cache_P[sound_id] = Sound[sound_id];
    }
}

FLASHMEM bool S_Save_all_Sounds_changed(void)
{
    // Save modified Sound metadata to FRAM; report whether the operation succeeded.
    if (!LS_Capture_materialize())
    {
        return false;
    }

    // Persist changed Sound usage and edited properties against the reference snapshot.
    for (auto sound_id = 0; sound_id < SOUNDS_MAX; ++sound_id)
    {
        // Sound which have been changed only for .used
        if (Sound[sound_id].used != S_Sound_cache_P[sound_id].used)
        {
            if (Archive.Save_Sound(sound_id) != LillaFRAM_2x512::ERROR_0)
            {
                Serial.println(F("Sound save failed; patch save stopped"));
                return false;
            }
            Serial.println("S_Save_all_Sounds_changed: attenzione! Sound[sound_id].used e' variato per sound_id: ");
            Serial.println(sound_id);
        }

        // Sound used which have been changed
        else if ((Sound[sound_id].used == 1) && !S_Verify_is_Sound_original(sound_id)) // save Sound used and changed in phisical properties
        {
            if (Archive.Save_Sound(sound_id) != LillaFRAM_2x512::ERROR_0)
            {
                Serial.println(F("Sound save failed; patch save stopped"));
                return false;
            }
            Serial.println("S_Save_all_Sounds_changed: attenzione! S_Verify_is_Sound_original ha dato esito NEGATIVO che ha richiesto salvataggio su FRAM per sound_id: ");
            Serial.println(sound_id);
        }
    }
    return true;
}

bool S_Pull_all_Sound_from_Sound_cache_P(PatchEditSnapshot *snapshot)
{
    // Restore Sound metadata from the reference, optionally using an edit snapshot.
    for (auto sound_id = 0; sound_id < SOUNDS_MAX; ++sound_id)
    {
        if (snapshot != nullptr && memcmp(&Sound[sound_id], &S_Sound_cache_P[sound_id], sizeof(Sound_struct)) != 0 && !snapshot->Capture_sound(sound_id))
        {
            audio_tables_error_pending = true;
            return false;
        }
        Sound[sound_id] = S_Sound_cache_P[sound_id];
    }

    return true;
}

uint16_t S_Get_sounds_free(void)
{
    // Count unused Sound slots.
    auto result = 0;

    for (auto sound_id = 0; sound_id < SOUNDS_MAX; ++sound_id)
    {
        if (!Sound[sound_id].used)
        {
            result++;
        }
    }
    return result;
}

bool S_Read_all_Sounds(PatchEditSnapshot *snapshot)
{
    // Load Sound metadata from FRAM, optionally preserving an edit snapshot.
    for (auto sound_id = 0; sound_id < SOUNDS_MAX; ++sound_id)
    {
        if (snapshot != nullptr && !snapshot->Capture_sound(sound_id))
        {
            audio_tables_error_pending = true;
            return false;
        }
        Archive.Read_Sound(sound_id);
    }

    return true;
}

void S_Set_midi_channel_for_Sound(int sound_id, int midi_channel)
{
    // .data contains midi channel in its bits: 7 6 5 M I D I 0
    Sound[sound_id].data = (midi_channel << 1) + (Sound[sound_id].data & 0b11100001);
}

uint8_t S_Get_midi_channel_from_Sound(int sound_id)
{
    // .data contains midi channel in its bits: 7 6 5 M I D I 0
    return ((Sound[sound_id].data & 30) >> 1);
}

int S_Get_Patch_id_free(void)
{
    // Return an unused patch slot, or -1 if all slots are occupied.
    for (auto local_patch = 0; local_patch < PATCHES_MAX; ++local_patch)
    {
        if (!Patch[local_patch].used)
        {
            return local_patch;
        }
    }

    return -1;
}

int S_Get_sound_free(void)
{
    // Return an unused Sound slot, or -1 when none is available.
    for (auto sound_id = 0; sound_id < SOUNDS_MAX; ++sound_id)
    {
        if (!Sound[sound_id].used)
        {
            return sound_id;
            Sound[sound_id].used = true;
        }
    }

    return -1;
}

void S_Set_Sound_SOLO_OFF(void)
{
    // Disable Sound solo mode and restore normal instrument note routing.
    AudioNoInterrupts();
    if (solo_flag)
    {
        solo_flag = false;
        P_Update_all_maps_Instrument_for_notes();
    }
    AudioInterrupts();
}

uint32_t S_Calc_trim_step(int value)
{
    // Calculate the sample increment for the selected trimming speed.
    value = value % 6;
    switch (value)
    {
    case 0:
        return 1;
        break;

    case 1:
        return 10;
        break;

    case 2:
        return 100;
        break;

    case 3:
        return 1000;
        break;

    case 4:
        return 10000;
        break;

    case 5:
        return (Sound[Sound_id].B - Sound[Sound_id].A + 1) / 16;
        break;

    default:
        return 1;
        break;
    }
}

void S_Drop_Instrument(const int instrument_id)
{
    // Remove the instrument and its Sound, then refresh the cache requirements of the remaining presets.
    Sound[Get_sound_id(Patch_id, instrument_id)].used = false;
    Patch[Patch_id].Instrument[instrument_id].used = false;
    Patch[Patch_id].instruments--;
    Preset[instrument_id] = {};
    PatchCache_Manager.Set_required_files(Preset);
    Players_Manager.Refresh_cache_sources();
}

bool S_Clone_Instrument(const int instrument_id, int &new_instrument, PatchEditSnapshot &snapshot)
{
    // Find a free instrument and Sound slot while preserving rollback metadata.
    for (new_instrument = 0; new_instrument < INSTRUMENTS; ++new_instrument)
    {
        if (!Patch[Patch_id].Instrument[new_instrument].used)
        {
            Patch[Patch_id].Instrument[new_instrument] = Patch[Patch_id].Instrument[instrument_id];
            int sound_id_new = S_Get_sound_free();
            if (sound_id_new >= 0)
            {
                if (!snapshot.Capture_sound(sound_id_new))
                {
                    audio_tables_error_pending = true;
                    return false;
                }
                Sound[sound_id_new] = Sound[Get_sound_id(Patch_id, instrument_id)];
                Patch[Patch_id].Instrument[new_instrument].sound_id = sound_id_new;
                Patch[Patch_id].instruments++;
                return true;
            }
            else
            {
                return false;
            }
        }
    }

    return false;
}

// ***************************************************************************************************************
// **********************************                 LEDS                     ***********************************
// ***************************************************************************************************************

void Update_instruments_leds()
{
    // Refresh instrument LEDs for the current operating mode.
    if (Lilla_state == MIDI_LOOP)
    {
        for (auto track = 0; track < TRACKS; ++track)
        {
            for (auto instrument_id = 0; instrument_id < INSTRUMENTS; ++instrument_id)
            {
                if (Patch[Patch_id].Instrument[instrument_id].used) // check if i is used
                {
                    // check led activity
                    const int activity = Loop_led_set.Consume_LED_activity(track, instrument_id);
                    if (activity == 2)
                    {
                        Display_MidiLoop.Loop_led(track, instrument_id, true);
                    }

                    if (activity == -2)
                    {
                        Display_MidiLoop.Loop_led(track, instrument_id, false);
                    }
                }
            }
        }
    }

    else if (Lilla_state == PERFORMANCE)
    {
        for (auto instrument_id = 0; instrument_id < INSTRUMENTS; ++instrument_id)
        {
            if (Patch[Patch_id].Instrument[instrument_id].used) // check if i is used
            {
                // // check led activity
                const int activity = Performance_led_set.Consume_LED_activity(instrument_id);
                if (activity == 2)
                {
                    Display_Performance.Led_PERFORMANCE_instrument(instrument_id, true);
                }
                if (activity == -2)
                {
                    Display_Performance.Led_PERFORMANCE_instrument(instrument_id, false);
                }
            }
        }

        if (TT_led_flag) // TUNING_TONE
        {
            TT_led_flag = false;
            Display_Performance.Led_tuning_tone(Patch_id);
        }
    }

    else if (Lilla_state == SOUND_EDIT)
    {
        // check led activity
        const int activity = Performance_led_set.Consume_LED_activity(Instrument_id);
        if (activity == 2)
        {
            Display_Sound.Led_SOUND_EDIT_instrument(Instrument_id, true);
        }

        if (activity == -2)
        {
            Display_Sound.Led_SOUND_EDIT_instrument(Instrument_id, false);
        }

        if (TT_led_flag) // TUNING_TONE
        {
            TT_led_flag = false;
        }
    }

    else if (Lilla_state == INSTRUMENT_VCF)
    {
        // check led activity
        const int activity = Performance_led_set.Consume_LED_activity(Instrument_id);
        if (activity == 2)
        {
            Display_VCF.Led_INSTRUMENT_VCF_instrument(Instrument_id, true);
        }

        if (activity == -2)
        {
            Display_VCF.Led_INSTRUMENT_VCF_instrument(Instrument_id, false);
        }

        if (TT_led_flag) // TUNING_TONE
        {
            TT_led_flag = false;
        }
    }

    else if (Lilla_state == LIVE_SAMPLING)
    {
        // check led activity

        const int activity = Performance_led_set.Consume_LED_activity(0);
        if (activity == 2)
        {
            Display_LiveSampler.Led_LIVE_SAMPLING(true);
        }

        else if (activity == -2)
        {
            Display_LiveSampler.Led_LIVE_SAMPLING(false);
        }

        if (TT_led_flag) // TUNING_TONE
        {
            TT_led_flag = false;
        }
    }
    else if (Lilla_state == DIRECT_SAMPLING)
    {
        // Snapshot and acknowledge both instruments without losing requests from the audio IRQ.
        const bool audio_enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

        AudioNoInterrupts();
        const int left_activity = Performance_led_set.Consume_LED_activity(0);
        const int right_activity = Performance_led_set.Consume_LED_activity(1);
        const bool activity_changed = abs(left_activity) == 2 || abs(right_activity) == 2;
        if (audio_enabled)
        {
            AudioInterrupts();
        }

        // Draw outside the IRQ lock; either active instrument keeps the shared LED on.
        if (DS_recording_led_visible && (activity_changed || DS_recording_led_redraw))
        {
            Display_Sampler.Led_DIRECT_SAMPLING(left_activity > 0 || right_activity > 0);
        }

        DS_recording_led_redraw = false;

        if (TT_led_flag) // TUNING_TONE
        {
            TT_led_flag = false;
        }
    }
    else
    {
        return;
    }
}

// ***************************************************************************************************************
// ******************************************       DIRECT_SAMPLING       ****************************************
// ***************************************************************************************************************

FLASHMEM bool DS_load_recording_sounds(void)
{
    // Prepare the temporary sampler patch and Sounds from the selected recording.
    DS_set_DS_Sampling_Patch();
    if (recording < 0)
    {
        Patch[PATCHES_MAX].instruments = 0;
        Patch[PATCHES_MAX].Instrument[0].used = false;
        Patch[PATCHES_MAX].Instrument[1].used = false;
        Sound[SOUNDS_MAX].file = 0;
        Sound[SOUNDS_MAX].B = 0;
        Sound[SOUNDS_MAX + 1].file = 0;
        Sound[SOUNDS_MAX + 1].B = 0;
        return true;
    }

    const bool stereo = Recording[recording].stereo;
    Patch[PATCHES_MAX].instruments = stereo ? 2 : 1;
    Patch[PATCHES_MAX].Instrument[1].used = stereo;
    Sound[SOUNDS_MAX].file = FIRST_RECORDING_FILE + 2 * recording;
    Sound[SOUNDS_MAX].B = DS_get_samples_in_Recording(recording) - 1;
    Sound[SOUNDS_MAX].pan = stereo ? -16 : 0;
    Sound[SOUNDS_MAX + 1].file = Sound[SOUNDS_MAX].file + (stereo ? 1 : 0);
    Sound[SOUNDS_MAX + 1].B = Sound[SOUNDS_MAX].B;
    uint32_t first_sample = 0;
    uint32_t last_sample = Sound[SOUNDS_MAX].B;
    Archive.Read_DS_edit(recording, first_sample, last_sample);
    Sound[SOUNDS_MAX].A = Sound[SOUNDS_MAX + 1].A = first_sample;
    Sound[SOUNDS_MAX].B = Sound[SOUNDS_MAX + 1].B = last_sample;
    return true;
}

FLASHMEM void DS_open_sound_edit(int channel)
{
    // Open Sound editing for one Direct Sampler channel.
    if (Lilla_state == DIRECT_SAMPLING)
    {
        DS_sound_before_edit[0] = Sound[SOUNDS_MAX];
        DS_sound_before_edit[1] = Sound[SOUNDS_MAX + 1];
    }

    S_Set_Sound_SOLO_OFF();
    Instrument_id = channel;
    Sound_id = SOUNDS_MAX + channel;
    Lilla_state_0 = DIRECT_SAMPLING;
    Lilla_state = SOUND_EDIT;
    samples_in_file = Get_samples_in_raw_file(Sound[Sound_id].file);
    Noclick_max = S_Calc_Noclick_max(Preset[channel].use_Wavetable);
    S_trim_step = S_Calc_trim_step(trim_speed);
    S_slicing_window = Sound[Sound_id].B - Sound[Sound_id].A + 1;
    S_sound_original = S_Verify_is_Sound_original(Sound_id);
    Display_Sound.Show_SOUND_page(Patch_id, Instrument_id);
    S_Select_menu_elements();
    Display_Sound.Show_SOUND_menu();
    Pointer_Sound.Set_pointer_to_first_menu_element();
    S_pointer = Pointer_Sound.Get_pointer();
    Performance_led_set.Restore_all_LED();
    Display_Sound.Show_wave(Instrument_id);
    Clear_UI_events();
}

FLASHMEM void DS_close_sound_edit(void)
{
    // Save the edited recording boundaries, clear Sound solo and return to Direct Sampler.
    const DS_Trim trim = DS_get_trim(&Sound[SOUNDS_MAX], Recording[recording].stereo);
    Archive.Save_DS_edit(recording, trim.first, trim.last);
    S_Set_Sound_SOLO_OFF();
    Golive_DIRECT_SAMPLING();
}

void DS_sync_stereo_parameters(void)
{
    // Apply edited parameters to the other stereo channel and update playback.
    if (Lilla_state_0 != DIRECT_SAMPLING || !Recording[recording].stereo)
    {
        return;
    }

    const int other_instrument = Instrument_id ^ 1;
    const int other_sound = SOUNDS_MAX + other_instrument;
    const Sound_struct before = Sound[other_sound];
    DS_copy_edited_parameters(DS_sound_before_edit[Instrument_id], Sound[Sound_id], Sound[other_sound]);
    const Sound_struct &after = Sound[other_sound];
    if (after.data != before.data)
    {
        if ((after.data >> 1) != (before.data >> 1))
        {
            Players_Manager.Multicast_release_players(other_sound);
            Players_Manager.Update_Preset_midi_channel(Patch_id, other_instrument);
            P_Update_all_maps_Instrument_for_notes();
            if (solo_flag)
            {
                S_Map_one_Instrument_for_all_notes(Instrument_id);
            }
        }
        Players_Manager.Update_Preset_attack_type(Patch_id, other_instrument);
    }
    if (after.pitch != before.pitch)
    {
        Players_Manager.Update_Preset_pitch(Patch_id, other_instrument);
        Players_Manager.Multicast_pitch_for_sound_edit(other_instrument);
    }
    if (after.gain != before.gain)
    {
        Players_Manager.Update_Preset_volume(Patch_id, other_instrument, Patch_volume_gain(volume_patch));
        Players_Manager.Multicast_volume_for_instrument_edit(other_instrument);
    }
    if (after.pan != before.pan)
    {
        Players_Manager.Update_Preset_pan(Patch_id, other_instrument);
        Players_Manager.Multicast_pan(other_instrument);
    }
    if (after.attack != before.attack)
    {
        Players_Manager.Update_Preset_attack(Patch_id, other_instrument);
    }
    if (after.decay != before.decay)
    {
        Players_Manager.Update_Preset_decay(Patch_id, other_instrument);
    }
    if (after.sustain != before.sustain)
    {
        Players_Manager.Update_Preset_sustain(Patch_id, other_instrument);
    }
    if (after.release != before.release)
    {
        Players_Manager.Update_Preset_release(Patch_id, other_instrument);
    }
}

bool DS_setup_DIRECT_SAMPLING_Patch_and_Preset(void)
{
    // Prepare the Direct Sampler model and tables with audio interrupts disabled.
    PatchEditSnapshot previous;
    if (!previous.Capture_sound(SOUNDS_MAX) || !previous.Capture_sound(SOUNDS_MAX + 1))
    {
        audio_tables_error_pending = true;
        return false;
    }

    const Patch_struct previous_sampler_patch = Patch[PATCHES_MAX];
    const int previous_recording = recording;
    Patch_id = PATCHES_MAX;
    recording = DS_get_last_Recording();

    PRINT_CONTROL_POINT(recording);

    // Build the recording playback tables before accepting the temporary sampler model.
    if (!DS_load_recording_sounds() || !S_Fill_all_tables())
    {
        Patch[PATCHES_MAX] = previous_sampler_patch;
        previous.Restore();
        recording = previous_recording;
        return false;
    }

    P_Update_all_maps_Instrument_for_notes();
    Turn_ON_Delay(false);
    return true;
}

FLASHMEM bool DS_export_wav_to_SD(void)
{
    // Export the selected Direct Sampler recording to one mono or stereo PCM WAV on SD.
    char packet_filename[NAME_PACKET_SIZE];
    const auto &entry = Recording[recording];
    const int channels = entry.stereo ? 2 : 1;
    if (entry.first_packet < 0 || entry.packets <= 0 || entry.packets > VFS_PACKETS_MAX / channels || entry.first_packet > VFS_PACKETS_MAX - entry.packets * channels || entry.bytes == 0 || entry.bytes > static_cast<uint32_t>(entry.packets) * PACKET_DIM || (entry.bytes & 1) != 0)
    {
        return false;
    }

    const DS_Trim trim = DS_get_trim(&Sound[SOUNDS_MAX], entry.stereo);
    const uint32_t channel_bytes = (trim.last - trim.first + 1) * 2;
    if (!SD.begin(BUILTIN_SDCARD) || (!SD.exists("/EXPORTED_AUDIO_FILES") && !SD.mkdir("/EXPORTED_AUDIO_FILES")))
    {
        return false;
    }
    char paths[2][48];
    bool available = false;
    for (int id = 0; id < 100000; ++id)
    {
        snprintf(paths[0], sizeof(paths[0]), "/EXPORTED_AUDIO_FILES/%dM.wav", id);
        snprintf(paths[1], sizeof(paths[1]), "/EXPORTED_AUDIO_FILES/%dS.wav", id);
        if (!SD.exists(paths[0]) && !SD.exists(paths[1]))
        {
            available = true;
            break;
        }
    }
    if (!available)
    {
        return false;
    }
    const char *path = paths[entry.stereo ? 1 : 0];
    FsFile destination = SD.sdfs.open(path, O_WRONLY | O_CREAT | O_EXCL);
    if (!destination)
    {
        return false;
    }

    // Serialize the canonical 44-byte PCM header explicitly in little-endian order.

    // Build a little-endian PCM WAV header for 44.1 kHz, 16-bit mono or stereo audio.
    byte header[44] = {};

    // Encode a 16-bit WAV header field in little-endian byte order.
    const auto put16 = [&header](int offset, uint16_t value)
    {
        header[offset] = static_cast<byte>(value);
        header[offset + 1] = static_cast<byte>(value >> 8);
    };

    // Encode a 32-bit WAV header field in little-endian byte order.
    const auto put32 = [&header](int offset, uint32_t value)
    {
        header[offset] = static_cast<byte>(value);
        header[offset + 1] = static_cast<byte>(value >> 8);
        header[offset + 2] = static_cast<byte>(value >> 16);
        header[offset + 3] = static_cast<byte>(value >> 24);
    };
    const uint32_t data_bytes = channel_bytes * channels;
    memcpy(header, "RIFF", 4);
    put32(4, data_bytes + 36);
    memcpy(header + 8, "WAVEfmt ", 8);
    put32(16, 16);
    put16(20, 1);
    put16(22, channels);
    put32(24, 44100);
    put32(28, 44100 * channels * 2);
    put16(32, channels * 2);
    put16(34, 16);
    memcpy(header + 36, "data", 4);
    put32(40, data_bytes);
    bool exported = destination.write(header, sizeof(header)) == sizeof(header);

    // Copy the trimmed recording across Flash packet boundaries using bounded per-channel buffers.
    byte channel_buffer[2][256];
    byte interleaved[512];
    uint32_t remaining = channel_bytes;
    uint32_t packet_offset = (trim.first * 2) % PACKET_DIM;
    for (int index = (trim.first * 2) / PACKET_DIM; remaining > 0 && exported; ++index)
    {
        SerialFlashFile source[2];
        for (int channel = 0; channel < channels; ++channel)
        {
            source[channel] = SerialFlash.open(Get_packet_name(entry.first_packet + index * channels + channel, packet_filename));
            if (!source[channel])
            {
                exported = false;
                break;
            }
            source[channel].seek(packet_offset);
        }
        uint32_t packet_remaining = remaining < PACKET_DIM - packet_offset ? remaining : PACKET_DIM - packet_offset;
        packet_offset = 0;
        while (packet_remaining > 0 && exported)
        {
            const uint32_t count = packet_remaining < sizeof(channel_buffer[0]) ? packet_remaining : sizeof(channel_buffer[0]);
            for (int channel = 0; channel < channels; ++channel)
            {
                if (source[channel].read(channel_buffer[channel], count) != count)
                {
                    exported = false;
                    break;
                }
            }
            if (!exported)
            {
                break;
            }

            // Interleave left and right PCM samples for stereo; mono can use its channel buffer directly.
            const byte *output = channel_buffer[0];
            if (entry.stereo)
            {
                for (uint32_t offset = 0; offset < count; offset += 2)
                {
                    interleaved[offset * 2] = channel_buffer[0][offset];
                    interleaved[offset * 2 + 1] = channel_buffer[0][offset + 1];
                    interleaved[offset * 2 + 2] = channel_buffer[1][offset];
                    interleaved[offset * 2 + 3] = channel_buffer[1][offset + 1];
                }
                output = interleaved;
            }
            exported = destination.write(output, count * channels) == count * channels;
            packet_remaining -= count;
            remaining -= count;
        }
        for (int channel = 0; channel < channels; ++channel)
        {
            source[channel].close();
        }
    }

    const bool synced = destination.sync();
    const bool sized = destination.fileSize() == data_bytes + sizeof(header);
    const bool closed = destination.close();
    exported = exported && synced && sized && closed;
    if (!exported && !SD.remove(path))
    {
        Serial.print(F("Unable to remove incomplete export: "));
        Serial.println(path);
    }
    return exported;
}

void DS_ask_if_EXIT_from_DS(void)
{
    // Ask whether to stop recording and leave Direct Sampler; store the choice in action.
    confirmation = false;
    action = 0; // NO
    Display_Sampler.DS_confirm_EXIT_from_DS();
    Display_Common.Confirm_no_yes_popup_frame(0);
    delay(200);

    // Wait for confirmation before stopping the Direct Sampler recording.
    Clear_UI_events();
    while (!confirmation)
    {
        Shifters_manager.Update();

        if (Read_encoder(EN_PB_Select, action, 1, 0, 1))
        {
            Display_Common.Confirm_no_yes_popup_frame(action);
        }
        if (Read_pushbutton(EN_PB_Select))
        {
            confirmation = true;
        }
    }
    Clear_UI_events();
}

bool DS_Jump_to_DIRECT_SAMPLING_recording(int &recording)
{
    // Prepare the selected recording before updating its playback presets and display.
    const Patch_struct previous_sampler_patch = Patch[PATCHES_MAX];
    const Sound_struct previous_left = Sound[SOUNDS_MAX];
    const Sound_struct previous_right = Sound[SOUNDS_MAX + 1];
    const int previous_recording = Preset[0].file >= FIRST_RECORDING_FILE && Preset[0].file < FIRST_LIVE_SAMPLING_FILE ? (Preset[0].file - FIRST_RECORDING_FILE) / 2 : -1;

    AudioNoInterrupts();
    if (!DS_load_recording_sounds() || !S_Fill_all_tables())
    {
        Patch[PATCHES_MAX] = previous_sampler_patch;
        Sound[SOUNDS_MAX] = previous_left;
        Sound[SOUNDS_MAX + 1] = previous_right;
        recording = previous_recording;
        AudioInterrupts();

        return false;
    }

    P_Update_all_maps_Instrument_for_notes();
    AudioInterrupts();

    Display_Sampler.DS_hide_recording();
    Display_Sampler.DS_Recording_description(recording, true);

    // Restore LEDs
    Performance_led_set.Restore_all_LED();

    // Report
    Print_Sound(SOUNDS_MAX);
    Print_Sound(SOUNDS_MAX + 1);
    return true;
}

bool DS_back_to_first_DS_Recording(void)
{
    // Prepare the first remaining recording before restoring the Direct Sampler page.
    const Patch_struct previous_sampler_patch = Patch[PATCHES_MAX];
    const Sound_struct previous_left = Sound[SOUNDS_MAX];
    const Sound_struct previous_right = Sound[SOUNDS_MAX + 1];
    const int previous_recording = Preset[0].file >= FIRST_RECORDING_FILE && Preset[0].file < FIRST_LIVE_SAMPLING_FILE ? (Preset[0].file - FIRST_RECORDING_FILE) / 2 : -1;

    AudioNoInterrupts();
    if (!DS_load_recording_sounds() || !S_Fill_all_tables())
    {
        Patch[PATCHES_MAX] = previous_sampler_patch;
        Sound[SOUNDS_MAX] = previous_left;
        Sound[SOUNDS_MAX + 1] = previous_right;
        recording = previous_recording;
        AudioInterrupts();

        return false;
    }

    P_Update_all_maps_Instrument_for_notes();
    AudioInterrupts();

    Print_Sound(SOUNDS_MAX);
    Print_Sound(SOUNDS_MAX + 1);

    // Menu
    DS_define_menu();
    Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

    // Pointer
    Pointer_Sampler.Set_pointer_to_first_menu_element();
    DS_local_pointer = Pointer_Sampler.Get_pointer();

    Clear_UI_events();

    Display_Sampler.DS_hide_recording();
    Display_Sampler.DS_Recording_description(recording, true);

    // restore LEDs
    Performance_led_set.Restore_all_LED();
    return true;
}

FLASHMEM bool DS_convert_channel_to_raw(int file_id, int channel)
{
    // Export one trimmed recording channel to the requested RAW file ID.
    if (!FileNameRegistry::Bind_numeric(file_id) || !FileNameRegistry::Save())
    {
        return false;
    }

    char audio_filename[NAME_FILE_SIZE];
    char packet_filename[NAME_PACKET_SIZE];
    const auto &entry = Recording[recording];
    const int channels = entry.stereo ? 2 : 1;
    const DS_Trim trim = DS_get_trim(&Sound[SOUNDS_MAX], entry.stereo);
    const uint32_t bytes = (trim.last - trim.first + 1) * 2;
    P_Invalidate_file_cache(file_id);
    Get_file_name(file_id, audio_filename);
    if (!SerialFlash.create(audio_filename, bytes))
    {
        return false;
    }
    SerialFlashFile destination = SerialFlash.open(audio_filename);
    bool converted = static_cast<bool>(destination);
    byte buffer[256];
    uint32_t remaining = bytes;
    uint32_t packet_offset = (trim.first * 2) % PACKET_DIM;
    for (int index = (trim.first * 2) / PACKET_DIM; remaining > 0 && converted; ++index)
    {
        SerialFlashFile source = SerialFlash.open(Get_packet_name(entry.first_packet + index * channels + channel, packet_filename));
        if (!source)
        {
            converted = false;
            break;
        }
        source.seek(packet_offset);
        uint32_t packet_remaining = remaining < PACKET_DIM - packet_offset ? remaining : PACKET_DIM - packet_offset;
        packet_offset = 0;
        while (packet_remaining > 0 && converted)
        {
            const uint32_t count = packet_remaining < sizeof(buffer) ? packet_remaining : sizeof(buffer);
            converted = source.read(buffer, count) == count && destination.write(buffer, count) == count;
            packet_remaining -= count;
            remaining -= count;
        }
        source.close();
    }
    destination.close();
    if (!converted)
    {
        SerialFlash.remove(audio_filename);
    }
    return converted;
}

FLASHMEM bool DS_convert_file_L(int file_L_RAW)
{
    // Export the recording left channel to the requested RAW file.
    return DS_convert_channel_to_raw(file_L_RAW, 0);
}

FLASHMEM bool DS_convert_file_R(int file_R_RAW)
{
    // Export the recording right channel to the requested RAW file.
    return DS_convert_channel_to_raw(file_R_RAW, 1);
}

FLASHMEM void DS_Print_Directory(File dir, int numSpaces)
{
    // Recursively print an SD directory with the requested indentation.
    while (true)
    {
        File entry = dir.openNextFile();
        if (!entry)
        {
            // Serial.println("** no more files **");
            break;
        }
        Serial.print("   ");
        Serial.print(entry.name());
        if (entry.isDirectory())
        {
            Serial.println("/");
            DS_Print_Directory(entry, numSpaces + 2);
        }
        else
        {
            // files have sizes, directories do not
            Serial.print("   ");
            Serial.println(entry.size(), DEC);
            big_result += entry.size();
        }
        entry.close();
    }
}

FLASHMEM void DS_seed_all_Recordings(void)
{
    // Initialize empty recording metadata and save it to FRAM.
    Serial.println(F("*** DS_seed_all_Recordings() ***"));
    for (auto i = 0; i < RECORDINGS; ++i)
    {
        Recording[i].first_packet = 0;
        Recording[i].packets = 0;
        Recording[i].bytes = 0;
        Recording[i].seconds = 0.0; // float
        Recording[i].stereo = 0;
        Recording[i].consistent = true;
        Archive.Save_DS_Recording(i);
        Serial.print(F("Seeded Recording: "));
        Serial.println(i);
    }

    Serial.println(F("*** Finished ***"));
    Serial.println();
}

FLASHMEM void DS_update_recordings(void)
{
    // Recount valid Direct Sampler recordings.
    recordings = 0;

    // Count the recordings that still contain valid allocated audio.
    for (auto i = 0; i < RECORDINGS; ++i)
    {
        if (Recording[i].packets > 0 && Recording[i].consistent == true)
        {
            ++recordings;
        }
    }

    Serial.print(F("recordings are: "));
    Serial.println(recordings);
    Serial.println();
}

FLASHMEM byte DS_read_all_Recordings(void)
{
    // Load all recording metadata and stop at the first FRAM error.
    for (auto i = 0; i < RECORDINGS; ++i)
    {
        const byte result = DS_read_Recording(i);
        if (result != LillaFRAM_2x512::ERROR_0)
        {
            return result;
        }
    }

    return LillaFRAM_2x512::ERROR_0;
}

FLASHMEM byte DS_read_Recording(int recording)
{
    // Load one recording and derive its byte count and duration; return the FRAM status.
    if (recording >= 0 && recording < RECORDINGS)
    {
        const byte result = Archive.Read_DS_Recording(recording);
        if (result != LillaFRAM_2x512::ERROR_0)
        {
            return result;
        }
        Recording[recording].bytes = 2U * static_cast<uint32_t>(DS_get_samples_in_Recording(recording));
        Recording[recording].seconds = DS_get_Recording_seconds(recording);

        Serial.print(F("Read from FRAM Recording: "));
        Serial.println(recording);
        P_Recording(recording);
        return LillaFRAM_2x512::ERROR_0;
    }

    Serial.println(F("***** WARNING! --> DS_read_Recording: 'recording' out of range"));
    return LillaFRAM_2x512::ERROR_11;
}

float DS_get_Recording_seconds(int value)
{
    // Estimate recording duration from complete audio blocks using the existing block-time conversion.
    return (DS_get_samples_in_Recording(value) / AUDIO_BLOCK_SAMPLES * 0.0029f); // float
}

int DS_find_Recording_free(void)
{
    // Return a recording slot with no allocated packets, or -1 if none exists.
    for (auto i = 0; i < RECORDINGS; ++i)
    {
        if (Recording[i].packets == 0)
        {
            return i;
        }
    }

    return -1;
}

int DS_get_next_Recording(int value)
{
    // Find the next valid recording, retaining the supplied selection if none follows.
    if (value == RECORDINGS - 1)
    {
        return value;
    }

    for (auto i = (value + 1); i < RECORDINGS; ++i)
    {
        if (Recording[i].consistent && Recording[i].packets > 0)
        {
            return i;
        }
    }
    return value;
}

int DS_get_last_Recording(void)
{
    // Return the last valid recording, or -1 when none exists.
    for (auto i = RECORDINGS - 1; i >= 0; --i)
    {
        if (Recording[i].consistent && Recording[i].packets > 0)
        {
            return i;
        }
    }

    return -1;
}

int DS_get_previous_Recording(int value)
{
    // Find the previous valid recording relative to the supplied selection.
    if (value < 0)
        return -1;

    for (auto i = (value - 1); i >= 0; --i)
    {
        if (Recording[i].consistent && Recording[i].packets > 0)
        {
            return i;
        }
    }
    return value;
}

void DS_define_menu(void) // {"Exit"}, {"Delete"}, {"Pause+Rec"}, {"Mono Rec"}, {"Stereo Rec"}, {"Stop"}
{
    DS_recording_slots_full = DS_find_Recording_free() == -1;

    // voices that can be displayed
    Menu_DS[0] = true; // CANCEL_RECORDING
    Menu_DS[1] = true; // PAUSE+REC
    Menu_DS[2] = true; // MONO-REC
    Menu_DS[3] = true; // STEREO-REC
    Menu_DS[4] = true; // STOP
    Menu_DS[5] = true; // CONVERT REC-TO-RAW

    Menu_DS[6] = true;  // CANCEL
    Menu_DS[7] = true;  // CONVERT MONO
    Menu_DS[8] = true;  // CONVERT LEFT
    Menu_DS[9] = true;  // CONVERT RIGHT
    Menu_DS[10] = true; // CONVERT BOTH
    Menu_DS[11] = true; // EXPORT_WAV_TO_SD

    // Disable WAV export while busy or when no recordings exist.
    if (DS_state == DS_pause_state || DS_state == DS_recording_state || DS_state == DS_convert_state || recordings == 0)
    {
        Menu_DS[11] = false; // EXPORT TO SD
    }

    // Hide conversion choices outside the conversion workflow.
    if (DS_state != DS_convert_state)
    {
        Menu_DS[6] = false;  // CANCEL
        Menu_DS[7] = false;  // CONVERT MONO
        Menu_DS[8] = false;  // CONVERT LEFT
        Menu_DS[9] = false;  // CONVERT RIGHT
        Menu_DS[10] = false; // CONVERT BOTH
    }

    // Hide normal recording actions while choosing a conversion channel.
    if (DS_state == DS_convert_state && DS_export > 0)
    {
        Menu_DS[0] = false; // DELETE
        Menu_DS[1] = false; // PAUSE+REC
        Menu_DS[2] = false; // MONO-REC
        Menu_DS[3] = false; // STEREO-REC
        Menu_DS[4] = false; // STOP
        Menu_DS[5] = false; // CONVERT REC-TO-RAW
    }

    if (DS_state == DS_convert_state && DS_export == 0)
    {
        Menu_DS[7] = false;  // CONVERT_MONO
        Menu_DS[8] = false;  // CONVERT_LEFT
        Menu_DS[9] = false;  // CONVERT_RIGHT
        Menu_DS[10] = false; // CONVERT_BOTH
    }

    if (DS_state == DS_convert_state && DS_export == 1)
    {
        Menu_DS[8] = false;  // CONVERT LEFT
        Menu_DS[9] = false;  // CONVERT RIGHT
        Menu_DS[10] = false; // CONVERT BOTH
    }

    if (DS_state == DS_convert_state && DS_export == 2)
    {
        Menu_DS[7] = false; // CONVERT MONO
    }

    if (recordings == 0)
    {
        Menu_DS[0] = false; // CANCEL
    }

    // Disable new recordings when slots or free Flash packets are insufficient.
    if (DS_recording_slots_full || VFS_Get_packets_free() < 4)
    {
        Serial.print("VFS_Get_packets_free(): ");
        Serial.println(VFS_Get_packets_free());

        Menu_DS[1] = false; // PAUSE+REC
    }

    if (DS_state == DS_waiting_state)
    {
        Menu_DS[2] = false; // MONO-REC
        Menu_DS[3] = false; // STEREO-REC
        Menu_DS[4] = false; // STOP
    }

    if (DS_state == DS_pause_state) // Pause+Rec
    {
        Menu_DS[0] = false; // CANCEL
        Menu_DS[1] = false; // PAUSE+REC
        Menu_DS[5] = false; // CONVERT REC-TO-RAW
    }

    if (DS_state == DS_recording_state || DS_state == DS_convert_state) // Recording
    {
        Menu_DS[0] = false; // DELETE
        Menu_DS[1] = false; // PAUSE+REC
        Menu_DS[2] = false; // MONO-REC
        Menu_DS[3] = false; // STEREO-REC
        Menu_DS[5] = false; // CONVERT REC-TO-RAW
    }

    if (recording == -1)
    {
        Menu_DS[5] = false; // CONVERT REC-TO-RAW
    }
    else
    {
        if ((Get_flash_size() - Get_flash_occupation()) < Recording[recording].bytes) // if recording is stereo, at least one file can be saved
        {
            Menu_DS[5] = false; // CONVERT REC-TO-RAW
        }
    }

    Display_Sampler.DS_set_recording_controls(DS_state == DS_pause_state || DS_state == DS_recording_state);

    // Recompute the final navigation limit from the enabled sampler menu entries.
    DS_menu_max = -1;
    for (auto i = 0; i < DS_menu_elements; ++i)
    {
        DS_menu_max += Menu_DS[i];
    }

    // Reporting
    if (true)
    {
        Serial.println("DS_define_menu(void) - Result: ");
        for (auto i = 0; i < DS_menu_elements; ++i)
        {
            Serial.println(Menu_DS[i]);
        }
        Serial.println("*****************************");
    }
}

FLASHMEM void DS_set_DS_Sampling_Patch(void)
{
    // set DS Patch and Sounds
    Patch[PATCHES_MAX].used = true;
    Patch[PATCHES_MAX].instruments = 2;

    // Left channel recording/instrument
    Patch[PATCHES_MAX].Instrument[0].used = true;
    Patch[PATCHES_MAX].Instrument[0].sound_id = SOUNDS_MAX;
    Patch[PATCHES_MAX].Instrument[0].root_key = 60;
    Patch[PATCHES_MAX].Instrument[0].from_note = 0;
    Patch[PATCHES_MAX].Instrument[0].to_note = 127;
    Patch[PATCHES_MAX].Instrument[0].precedence = false;
    Patch[PATCHES_MAX].Instrument[0].lock = 0;
    Patch[PATCHES_MAX].Instrument[0].Filter.use = false;

    // Right channel recording/instrument
    Patch[PATCHES_MAX].Instrument[1].used = true;
    Patch[PATCHES_MAX].Instrument[1].sound_id = SOUNDS_MAX + 1;
    Patch[PATCHES_MAX].Instrument[1].root_key = 60;
    Patch[PATCHES_MAX].Instrument[1].from_note = 0;
    Patch[PATCHES_MAX].Instrument[1].to_note = 127;
    Patch[PATCHES_MAX].Instrument[1].precedence = false;
    Patch[PATCHES_MAX].Instrument[1].lock = 0;
    Patch[PATCHES_MAX].Instrument[1].Filter.use = false;

    // Disable unused instruments in the temporary Direct Sampler patch.
    Patch[PATCHES_MAX].Instrument[2].used = false;
    Patch[PATCHES_MAX].Instrument[3].used = false;
    Patch[PATCHES_MAX].Instrument[4].used = false;
    Patch[PATCHES_MAX].Instrument[5].used = false;
    Patch[PATCHES_MAX].Instrument[6].used = false;
    Patch[PATCHES_MAX].Instrument[7].used = false;

    // LEFT Sound
    Sound[SOUNDS_MAX].used = true;
    Sound[SOUNDS_MAX].mode = 0;

    // Sound[SOUNDS_MAX].file = must be defined;
    Sound[SOUNDS_MAX].pitch = 0; // -128 + 127
    Sound[SOUNDS_MAX].A = 0;

    // Sound[SOUNDS_MAX].B = must be defined;
    Sound[SOUNDS_MAX].Noclick = 0;
    Sound[SOUNDS_MAX].slide = 0;
    Sound[SOUNDS_MAX].pan = -16; // full Left
    Sound[SOUNDS_MAX].data = 0;  // bit4-3-2-1: midi_channel bit0: Attack ramp ("0" Slow, "1" Fast)
    Sound[SOUNDS_MAX].attack = 0;
    Sound[SOUNDS_MAX].decay = 50;
    Sound[SOUNDS_MAX].sustain = 50;
    Sound[SOUNDS_MAX].release = 10;
    Sound[SOUNDS_MAX].gain = 28;

    // RIGHT Sound
    Sound[SOUNDS_MAX + 1].used = true;
    Sound[SOUNDS_MAX + 1].mode = 0;

    // Sound[SOUNDS_MAX + 1].file = must be defined;
    Sound[SOUNDS_MAX + 1].pitch = 0; // -128 + 127
    Sound[SOUNDS_MAX + 1].A = 0;

    // Sound[SOUNDS_MAX + 1].B = must be defined;
    Sound[SOUNDS_MAX + 1].Noclick = 0;
    Sound[SOUNDS_MAX + 1].slide = 0;
    Sound[SOUNDS_MAX + 1].pan = 16; // full Right
    Sound[SOUNDS_MAX + 1].data = 0; // bit4-3-2-1: midi_channel bit0: Attack ramp ("0" Slow, "1" Fast)
    Sound[SOUNDS_MAX + 1].attack = 0;
    Sound[SOUNDS_MAX + 1].decay = 50;
    Sound[SOUNDS_MAX + 1].sustain = 50;
    Sound[SOUNDS_MAX + 1].release = 10;
    Sound[SOUNDS_MAX + 1].gain = 28;
}

int DS_get_samples_in_Recording(int recording)
{
    // Read the sample count recorded in the Direct Sampler metadata.
    return Info.DS_recording_samples(recording);
}

FLASHMEM void P_Recording(int value)
{
    // Print one recording's metadata to Serial.
    Serial.print("Recording[");
    Serial.print(value);
    Serial.println("]");
    Serial.print(".first_packet = ");
    Serial.println(Recording[value].first_packet);
    Serial.print(".packets = ");
    Serial.print(Recording[value].packets);
    Serial.println(F(" (totale packets if mono, only file_L packets if stereo)"));
    Serial.print(".bytes = ");
    Serial.print(Recording[value].bytes);
    Serial.println(F(" (totale bytes if mono, only file_L bytes if stereo) "));
    Serial.print(".seconds = ");
    Serial.println(Recording[value].seconds, 1); // float
    Serial.print(".stereo = ");
    Serial.println((Recording[value].stereo ? "stereo" : "mono"));
    Serial.print(".consistent = ");
    Serial.println((Recording[value].consistent ? "yes" : "no"));
    Serial.println();
}

// ***************************************************************************************************************
// ******************************************            SWITCH           ****************************************
// ***************************************************************************************************************

void Golive_with_LIVE_SAMPLING(void)
{
    // Discard notices from the previous page before entering Live Sampler.

    AudioNoInterrupts();
    AudioPlayer::Take_live_unrecorded_notice();
    AudioInterrupts();

    Lilla_state = LIVE_SAMPLING;

    Display_LiveSampler.Page();

    Clear_UI_events();

    // restore LEDs
    Performance_led_set.Restore_all_LED();

    // Refresh Live Sampler actions and restore the menu selection.
    LS_update_menu_elements();
    Display_LiveSampler.Menu();
    Pointer_LiveSampler.Set_pointer_to_first_menu_element();
    LS_local_pointer = Pointer_LiveSampler.Get_pointer();

    if (!LS_XY_lock)
    {
        LS_update_both_X_Y_samples();
    }
    else // altrimenti e' gia' stato calcolato
    {
        LS_update_Q_sample();
    }

    Display_LiveSampler.Show_wave(LS_sound_id);

    Print_Patch(Patch_id);
}

void Golive_DIRECT_SAMPLING(void)
{
    // Enter and redraw the Direct Sampler page and its controls.
    Lilla_state = DIRECT_SAMPLING;

    Clear_UI_events();

    DS_state = DS_waiting_state;

    // Switch ON the VU meter
    PeakTracking_L.reset();
    PeakTracking_R.reset();

    Display_Sampler.DS_page_upper();
    Display_Sampler.DS_page_lower(recording);

    // Menu
    DS_define_menu();
    Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

    // Pointer
    Pointer_Sampler.Set_pointer_to_first_menu_element();
    DS_local_pointer = Pointer_Sampler.Get_pointer();

    // Display the VU meter
    Display_Sampler.DS_bar(0, 0);
    Display_Sampler.DS_bar(1, 0);

    // Reporting
    Print_Patch(Patch_id);
    Serial.println(F("*** DIRECT_SAMPLING ***  Sounds are:"));
    Print_Sound(SOUNDS_MAX);
    Print_Sound(SOUNDS_MAX + 1);
}

void Golive_with_PERFORMANCE(int patch_id)
{
    // Enter the Performance page for the requested patch.
    Lilla_state = PERFORMANCE;

    // Recompute save-menu availability for the patch being displayed.
    patch_original = P_Verify_is_Patch_original(patch_id);
    P_Select_menu_elements();
    P_Update_line_of_all_instruments();

    // Draw Performance and restore instrument LED feedback.
    Display_Performance.P_show_PERFORMANCE_page(true, true);
    Performance_led_set.Restore_all_LED();
    Update_instruments_leds();

    Clear_UI_events();

    // pointer
    Pointer_Performance.Set_pointer_to_Patch();
    P_pointer = Pointer_Performance.Get_pointer();

    Print_Lilla_state();
    Print_Patch(patch_id);
}

void Golive_DELAY_SETTINGS(void)
{
    // Enter and initialize the Delay settings page.
    Lilla_state = DELAY_SETTINGS;

    // Draw Delay settings with the values appropriate to the return mode.
    Display_Delay.D_show_page();
    if (Lilla_state_0 != DIRECT_SAMPLING)
    {
        Pointer_Delay.Set_pointer_to_Feedback();
        DELAY_local_pointer = Pointer_Delay.Get_element_name();
    }

    Clear_UI_events();
}

FLASHMEM void Golive_with_MIDI_LOOP(bool restart)
{
    // Enter MIDI Loop; preserve running tracks unless restart is requested.
    Lilla_state = MIDI_LOOP;

    Clear_UI_events();

    // Select the first stored loop at startup or after deletion before drawing its page.
    if (LOOP_initial_selection_pending)
    {
        LOOP_initial_selection_pending = false;
        const int first_loop_id = LOOP_Get_next_loop_id_in_SD(NEW_LOOP);
        if (first_loop_id != NEW_LOOP && LOOP_Copy_midi_loop_from_SD_to_RAM(first_loop_id))
        {
            LOOP_id = first_loop_id;
            if (LOOP_time > 0)
            {
                LOOP_metronomo.Setup(LOOP_time);
            }
            for (auto track = 0; track < TRACKS; ++track)
            {
                memset(LOOP_play_event[track], 0, sizeof(LOOP_play_event[track]));
                LOOP_set_time_order(track);
                LOOP_track_run_memo[track] = LOOP_events[track] > 0;
                LOOP_track_run[track] = false;
            }
            LOOP_run_button_state = LOOP_events[MASTER_TRACK] == 0;
            restart = true;
        }
    }

    if (LOOP_id == NEW_LOOP)
    {
        LOOP_suggested_id = LOOP_Get_first_loop_id_free();
    }
    LOOP_select_menu_elements();
    Display_MidiLoop.Show_Loop_page();

    // Pointer
    Pointer_MidiLoop.Set_pointer_to_first_menu_element();
    LOOP_local_pointer = Pointer_MidiLoop.Get_pointer();

    // LEDs setup
    if (restart)
    {
        Players_statistics.Reset_total_Players_per_track_instrument();
        Loop_led_set.Request_all_LED_switch_off();
    }

    // Restore loop-track and instrument activity indicators.
    Loop_led_set.Restore_all_LED();
    Update_instruments_leds();
    LOOP_metronomo.Leds_off(); // spegni i LED del metronomo

    // Se esiste loop_0, accendi il metronomo
    if (LOOP_events[0] != 0)
    {
        if (restart)
        {
            LOOP_restart_clock();

            // Accendi primo led metronomo
            LOOP_metronomo.Led_ON(0);

            /*
            // calcolo prossimo evento metronomo
            LOOP_metronomo.metro_time = 0 + LOOP_metronomo.Read_metro_delta_ms();

            // avvia il metronomo
            LOOP_metronomo_run = true
            */
        }
    }
    else
    {
        LOOP_run_button_state = true; // stato pulsante EN_PB_Loop (arresta/riavvia tutti i loop)
    }
}

void Switch_to_DIRECT_SAMPLING(void)
{
    // Prepare the temporary recording patch and enter Direct Sampler.
    AudioNoInterrupts();
    Players_Manager.Stop_all_players();
    if (!DS_setup_DIRECT_SAMPLING_Patch_and_Preset())
    {
        AudioInterrupts();

        return;
    }
    AudioInterrupts();

    Golive_DIRECT_SAMPLING();
}

void Switch_from_MIDI_LOOP_to_DIRECT_SAMPLING(void)
{
    // Stop loop tracks and enter Direct Sampler.
    AudioNoInterrupts();
    LOOP_stop_all_midi_tracks();
    if (!DS_setup_DIRECT_SAMPLING_Patch_and_Preset())
    {
        AudioInterrupts();

        return;
    }
    AudioInterrupts();

    Golive_DIRECT_SAMPLING();
}

void Switch_from_LIVE_SAMPLING_to_DIRECT_SAMPLING(void)
{
    // Handle Live Sampler recording exit before entering Direct Sampler.
    if (LS_state == REC)
    {
        if (!LS_ask_if_exit_from_LS()) // false: remain
        {
            if (Lilla_state == MIXER)
            {
                Golive_MIXER();
            }

            else if (Lilla_state == LIVE_SAMPLING)
            {
                LS_refresh_LS_page();
            }
            else if (Lilla_state == INSTRUMENT_VCF)
            {
                Display_VCF.VCF_show_VCF_page(Patch_id, Instrument_id);

                // restore LEDs
                Performance_led_set.Restore_all_LED();
            }
            else if (Lilla_state == SETUP)
            {
                Golive_SETUP();
            }
        }
        else // true: stop and exit
        {
            LS_state = PLAYONLY;
            LiveSampler.Stop();
            Switch_to_DIRECT_SAMPLING();
        }
    }
    else // true: stop and exit
    {
        Switch_to_DIRECT_SAMPLING();
    }
}

void Switch_from_PERFORMANCE_to_MIDI_LOOP(void)
{
    // Stop current voices before entering the MIDI Loop page.
    AudioNoInterrupts();
    Players_Manager.Stop_all_players();
    AudioInterrupts();

    Golive_with_MIDI_LOOP(true);
}

FLASHMEM void Switch_from_DIRECT_SAMPLING_to_MIDI_LOOP(void)
{
    // Leave Direct Sampler and restore the previous patch for MIDI Loop.
    switch (DS_state)
    {
    case DS_waiting_state: // no activity

        AudioNoInterrupts();
        if (!P_Rebuild_patch_old())
        {
            AudioInterrupts();

            return;
        }
        Turn_ON_Delay(true);
        AudioInterrupts();

        Switch_from_PERFORMANCE_to_MIDI_LOOP();
        break;

    case DS_pause_state: // pause + rec

        // switch OFF Line OUT monitor
        MAIN_mixer_out_L.gain(1, 0.0);
        MAIN_mixer_out_R.gain(1, 0.0);

        // Switch off blinking REC
        DS_blink_ON = false;

        AudioNoInterrupts();
        if (!P_Rebuild_patch_old())
        {
            AudioInterrupts();

            return;
        }
        Turn_ON_Delay(true);
        AudioInterrupts();

        Switch_from_PERFORMANCE_to_MIDI_LOOP();
        break;

    case DS_recording_state: // recording
        DS_ask_if_EXIT_from_DS();
        if (action == 0) // remain
        {
            Lilla_state = DIRECT_SAMPLING;

            Display_Sampler.DS_page_upper();
            Display_Sampler.DS_page_lower(recording);

            // Menu
            DS_define_menu();
            Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

            // Pointer
            Pointer_Sampler.Set_pointer_to_first_menu_element();
            DS_local_pointer = Pointer_Sampler.Get_pointer();

            // Display the VU meter
            Display_Sampler.DS_bar(0, 0);
            Display_Sampler.DS_bar(1, 0);

            Clear_UI_events();
        }
        else // stop and exit
        {
            DirectSampler.Stop_and_wait();

            // switch OFF Line OUT monitor
            MAIN_mixer_out_L.gain(1, 0.0);
            MAIN_mixer_out_R.gain(1, 0.0);
            if (Recording[recording].packets == 0)
            {
                // Recording cancelled
                recording = DS_get_next_Recording(-1);
            }
            else
            {
                Recording[recording].consistent = true;

                // consistent Recording must be saved
                Require_VFS(VFS_Save_recording_verified(recording));
                Require_VFS(DS_read_Recording(recording) == LillaFRAM_2x512::ERROR_0); // only to update .bytes and .seconds
            }

            DS_update_recordings();

            // Switch off blinking REC
            DS_blink_ON = false;

            AudioNoInterrupts();
            if (!P_Rebuild_patch_old())
            {
                AudioInterrupts();

                return;
            }
            Turn_ON_Delay(true);
            AudioInterrupts();

            Switch_from_PERFORMANCE_to_MIDI_LOOP();
        }
        break;

    case DS_convert_state: // convert REC --> RAW

        AudioNoInterrupts();
        if (!P_Rebuild_patch_old())
        {
            AudioInterrupts();

            return;
        }
        Turn_ON_Delay(true);
        AudioInterrupts();

        Switch_from_PERFORMANCE_to_MIDI_LOOP();
        break;

    default:
        PRINT_ERROR(F("Switch MISSING! "));
        break;
    }
}

void Switch_from_LIVE_SAMPLING_to_MIDI_LOOP(void)
{
    // Handle recording exit and restore the previous patch for MIDI Loop.
    if (LS_state == REC)
    {
        if (!LS_ask_if_exit_from_LS()) // false: remain
        {
            if (Lilla_state == LIVE_SAMPLING)
            {
                LS_refresh_LS_page();
            }
            else if (Lilla_state == INSTRUMENT_VCF)
            {
                Display_VCF.VCF_show_VCF_page(Patch_id, Instrument_id);

                // restore LEDs
                Performance_led_set.Restore_all_LED();
            }
        }
        else // true: stop and exit
        {
            LS_state = PLAYONLY;
            LiveSampler.Stop();

            AudioNoInterrupts();
            if (!P_Rebuild_patch_old())
            {
                AudioInterrupts();

                return;
            }
            AudioInterrupts();

            Switch_from_PERFORMANCE_to_MIDI_LOOP();
        }
    }
    else // true: stop and exit
    {
        AudioNoInterrupts();
        if (!P_Rebuild_patch_old())
        {
            AudioInterrupts();

            return;
        }
        AudioInterrupts();

        Switch_from_PERFORMANCE_to_MIDI_LOOP();
    }
}

void Switch_from_PERFORMANCE_to_LIVE_SAMPLING(void)
{
    // Prepare the temporary Live Sampler patch and enter its page.
    AudioNoInterrupts();
    Players_Manager.Stop_all_players();

    // Setup LIVE_SAMPLING

    Patch_id = PATCHES_MAX; // Live Sampler uses PATCHES_MAX
    LS_setup_LS_Patch(LS_stereo);

    // Rebuild note routing and playback presets for Live Sampler.
    P_Update_all_maps_Instrument_for_notes();
    Players_Manager.Update_all_Preset(Patch_id, Patch_volume_gain(volume_patch));
    AudioInterrupts();

    Golive_with_LIVE_SAMPLING();
}

void Switch_from_MIDI_LOOP_to_LIVE_SAMPLING(void)
{
    // Stop loop tracks, prepare the Live Sampler patch and enter its page.
    AudioNoInterrupts();
    LOOP_stop_all_midi_tracks();

    // imposta LIVE_SAMPLING

    Patch_id = PATCHES_MAX; // Live Sampler uses PATCHES_MAX
    LS_setup_LS_Patch(LS_stereo);

    // Rebuild note routing and playback presets for Live Sampler.
    P_Update_all_maps_Instrument_for_notes();
    Players_Manager.Update_all_Preset(Patch_id, Patch_volume_gain(volume_patch));
    AudioInterrupts();

    Golive_with_LIVE_SAMPLING();
}

FLASHMEM void Switch_from_DIRECT_SAMPLING_to_LIVE_SAMPLING(void)
{
    // Handle Direct Sampler exit before preparing Live Sampler.
    switch (DS_state)
    {
    case DS_waiting_state: // no activity
        Switch_from_PERFORMANCE_to_LIVE_SAMPLING();

        AudioNoInterrupts();
        Turn_ON_Delay(true);
        AudioInterrupts();

        break;

    case DS_pause_state: // pause + rec

        // switch OFF Line OUT monitor
        MAIN_mixer_out_L.gain(1, 0.0);
        MAIN_mixer_out_R.gain(1, 0.0);

        // Switch off blinking REC
        DS_blink_ON = false;

        Switch_from_PERFORMANCE_to_LIVE_SAMPLING();

        AudioNoInterrupts();
        Turn_ON_Delay(true);
        AudioInterrupts();

        break;

    case DS_recording_state: // recording
        DS_ask_if_EXIT_from_DS();
        if (action == 0) // remain
        {
            Lilla_state = DIRECT_SAMPLING;

            Display_Sampler.DS_page_upper();
            Display_Sampler.DS_page_lower(recording);

            // Menu
            DS_define_menu();
            Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

            // Pointer
            Pointer_Sampler.Set_pointer_to_first_menu_element();
            DS_local_pointer = Pointer_Sampler.Get_pointer();

            // Display the VU meter
            Display_Sampler.DS_bar(0, 0);
            Display_Sampler.DS_bar(1, 0);

            Clear_UI_events();
        }
        else // stop and exit
        {
            DirectSampler.Stop_and_wait();

            // switch OFF Line OUT monitor
            MAIN_mixer_out_L.gain(1, 0.0);
            MAIN_mixer_out_R.gain(1, 0.0);
            if (Recording[recording].packets == 0)
            {
                // Recording cancelled
                recording = DS_get_next_Recording(-1);
            }
            else
            {
                Recording[recording].consistent = true;

                // consistent Recording must be saved
                Require_VFS(VFS_Save_recording_verified(recording));
                Require_VFS(DS_read_Recording(recording) == LillaFRAM_2x512::ERROR_0); // only to update .bytes and .seconds
            }

            DS_update_recordings();

            // Switch off blinking REC
            DS_blink_ON = false;

            Switch_from_PERFORMANCE_to_LIVE_SAMPLING();

            AudioNoInterrupts();
            Turn_ON_Delay(true);
            AudioInterrupts();
        }
        break;

    case DS_convert_state: // convert REC --> RAW
        Switch_from_PERFORMANCE_to_LIVE_SAMPLING();

        AudioNoInterrupts();
        Turn_ON_Delay(true);
        AudioInterrupts();

        break;

    default:
        PRINT_ERROR(F("Switch MISSING! "));
        break;
    }
}

void Switch_to_PERFORMANCE_patch_old(void)
{
    // Restore the saved Performance patch and return to its page.
    Delay_data_struct next_delay{};
    Archive.Read_Delay(Patch_id_old, next_delay);

    AudioNoInterrupts();
    if (!P_Rebuild_patch_old())
    {
        AudioInterrupts();

        return;
    }

    Delay_manager.New_values(&next_delay);
    AudioInterrupts();

    Golive_with_PERFORMANCE(Patch_id);
}

void Switch_from_MIDI_LOOP_to_PERFORMANCE(void)
{
    // Stop loop tracks and return to Performance.
    if (Patch_id < PATCHES_MAX)
    {
        D_Save_current_delay();
    }

    AudioNoInterrupts();
    LOOP_stop_all_midi_tracks();
    AudioInterrupts();

    // fissa lo stato run delle track (se registrate) e fermale; in questo modo al riento in MIDI_LOOP ripartiranno con ALL_START/STOP
    for (auto track = 0; track < TRACKS; ++track)
    {
        LOOP_track_run_memo[track] = LOOP_events[track] > 0;
        LOOP_track_run[track] = false;
    }

    Golive_with_PERFORMANCE(Patch_id);
}

void Switch_from_LIVE_SAMPLING_to_PERFORMANCE(void)
{
    // Handle recording exit and restore the previous Performance patch.
    if (LS_state == REC) // Recording
    {
        if (!LS_ask_if_exit_from_LS()) // false: remain
        {
            if (Lilla_state == LIVE_SAMPLING)
            {
                LS_refresh_LS_page();
            }
            else if (Lilla_state == INSTRUMENT_VCF)
            {
                // restore LEDs
                Performance_led_set.Restore_all_LED();
                Display_VCF.VCF_show_VCF_page(Patch_id, Instrument_id);
            }
            else if (Lilla_state == MIXER)
            {
                Switch_to_MIXER();
            }
            else if (Lilla_state == DELAY_SETTINGS)
            {
                Display_Delay.D_show_page();
                Pointer_Delay.Set_pointer_to_Feedback();
                DELAY_local_pointer = Pointer_Delay.Get_element_name();
            }
        }
        else // true: stop and exit
        {
            LS_state = PLAYONLY;
            LiveSampler.Stop();
            Switch_to_PERFORMANCE_patch_old();
        }
    }
    else
    {
        Switch_to_PERFORMANCE_patch_old();
    }
}

FLASHMEM void Switch_from_DIRECT_SAMPLING_to_PERFORMANCE(void)
{
    // Handle Direct Sampler exit and restore the previous Performance patch.
    switch (DS_state)
    {
    case DS_waiting_state:   // no activity
        Turn_ON_Delay(true); // switch on/off Delay (using Instrument routing)
        Switch_to_PERFORMANCE_patch_old();
        break;

    case DS_pause_state: // pause + rec

        // switch OFF Line OUT monitor
        MAIN_mixer_out_L.gain(1, 0.0);
        MAIN_mixer_out_R.gain(1, 0.0);

        // Switch off blinking REC
        DS_blink_ON = false;

        Turn_ON_Delay(true); // switch on/off Delay (using Instrument routing)
        Switch_to_PERFORMANCE_patch_old();
        break;

    case DS_recording_state: // recording
        DS_ask_if_EXIT_from_DS();
        if (action == 0) // remain
        {
            Lilla_state = DIRECT_SAMPLING;

            Display_Sampler.DS_page_upper();
            Display_Sampler.DS_page_lower(recording);

            // Menu
            DS_define_menu();
            Display_Sampler.DS_menu(); // display the menu and updates DS_menu_max

            // Pointer
            Pointer_Sampler.Set_pointer_to_first_menu_element();
            DS_local_pointer = Pointer_Sampler.Get_pointer();

            // Display the VU meter
            Display_Sampler.DS_bar(0, 0);
            Display_Sampler.DS_bar(1, 0);

            Clear_UI_events();
        }
        else // stop and exit
        {
            DirectSampler.Stop_and_wait();

            // switch OFF Line OUT monitor
            MAIN_mixer_out_L.gain(1, 0.0);
            MAIN_mixer_out_R.gain(1, 0.0);
            if (Recording[recording].packets == 0)
            {
                Serial.print(F("Recording: "));
                Serial.print(recording);
                Serial.println(F(" cancelled."));
                recording = DS_get_next_Recording(-1);
            }
            else
            {
                Recording[recording].consistent = true;

                // consistent Recording must be saved
                Require_VFS(VFS_Save_recording_verified(recording));
                Require_VFS(DS_read_Recording(recording) == LillaFRAM_2x512::ERROR_0); // call for updating .bytes and .seconds
            }

            DS_update_recordings();

            // Switch off blinking REC
            DS_blink_ON = false;

            Turn_ON_Delay(true); // switch on/off Delay (using Instrument routing)
            Switch_to_PERFORMANCE_patch_old();
        }
        break;

    case DS_convert_state:
        Turn_ON_Delay(true);
        Switch_to_PERFORMANCE_patch_old();
        break;

    default:
        PRINT_ERROR(F("Switch MISSING! "));
        break;
    }
}

void Switch_from_MIDI_LOOP_to_MIDI_MONITOR(void)
{
    // Stop loop playback before handing the interface to the MIDI monitor.
    AudioNoInterrupts();
    LOOP_stop_all_midi_tracks();
    AudioInterrupts();

    Golive_MIDI_MONITOR();
}

void Switch_from_MIDI_LOOP_to_SETUP(void)
{
    // Preserve MIDI Loop as the return context while opening Setup.
    Lilla_state_0 = MIDI_LOOP;
    Golive_SETUP();
}

void Switch_from_LIVE_SAMPLING_to_DELAY(void)
{
    // Open Delay settings while retaining Live Sampler as the return page.
    Lilla_state_0 = LIVE_SAMPLING;

    // Keep the delay input routing consistent with the live stereo channels.
    if (Delay_values.instrument_route[0] || Delay_values.instrument_route[1])
    {
        Delay_values.instrument_route[0] = true;
        Delay_values.instrument_route[1] = true;
    }

    Golive_DELAY_SETTINGS();
}

void Golive_MIDI_MONITOR(void)
{
    // Enter the MIDI Monitor page and initialize its display.
    AudioNoInterrupts();
    Players_Manager.Stop_all_players();
    AudioInterrupts();

    Lilla_state = MIDI_MONITOR;

    display_wait = false;
    Display_Diagnostics.Midi_monitor_page();

    Clear_UI_events();
}

void Golive_SETUP(void)
{
    // Enter and initialize the Setup page.
    Lilla_state = SETUP;

    SET_menu = 0;
    Display_Setup.SETUP_show_SETUP_page();

    Clear_UI_events();

    Display_Setup.SETUP_show_frame(SET_menu);
}

// ***************************************************************************************************************
// **********************************                  DELAY                    **********************************
// ***************************************************************************************************************

FLASHMEM void D_Save_current_delay(void)
{
    // Queue failures for the next UI pass so drawing the destination cannot erase the notice.
    const byte result = Archive.Save_Delay(Patch_id, Delay_data);
    if (result != LillaFRAM_2x512::ERROR_0)
    {
        Serial.print(F("Delay save failed, FRAM error: "));
        Serial.println(result);
        D_save_error_pending = true;
    }
}

void D_Show_save_error(void)
{
    // Report each pending failure once without stopping playback or navigation.
    if (D_save_error_pending)
    {
        D_save_error_pending = false;
        Show_popup_text("DELAY SAVE FAILED", ILI9341_WHITE, ILI9341_RED);
    }
}

void D_Set_value(int item, int value)
{
    // Publish one UI request through the same parameter owner used by patch changes.
    const bool enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

    AudioNoInterrupts();
    Delay_manager.Set_value(item, value); // Retarget only this parameter; the audio callback applies the change.
    if (enabled)
    {
        AudioInterrupts();
    }
}

bool D_Read_value(int item)
{
    // Edit a requested value locally so the encoder never writes intermediate DSP state.
    int value = Delay_manager.Get_value(item);
    const int offset_limit = item == SAMPLES_LR ? Calc_delay_samples_LR_limit(Delay_manager.Get_value(SAMPLES)) : 0;
    const int lowest = item == DELAY_THRESHOLD ? -24 : item == SAMPLES_LR ? -offset_limit
                                                                          : (item < DELAY_LPF_ITEMS ? Delay_data_limits[item][0] : 0);
    const int highest = item == DELAY_THRESHOLD ? LillaCompressor::THRESHOLD_OFF : item == SAMPLES_LR ? offset_limit
                                                                                                      : (item < DELAY_LPF_ITEMS ? Delay_data_limits[item][1] : 2);

    // Clockwise lowers the compressor threshold or increases the Right delay through negative offsets.
    const bool changed = (item == SAMPLES_LR || item == DELAY_THRESHOLD) ? Read_encoder_inverse(EN_PB_Value, value, highest, lowest, 1) : Read_encoder(EN_PB_Value, value, highest, lowest, 1);
    if (!changed)
    {
        return false;
    }

    D_Set_value(item, value); // Submit the encoder result with audio interrupts disabled.
    return true;
}

// ***************************************************************************************************************
// **********************************                MIDI_LOOP                  **********************************
// ***************************************************************************************************************
// Setup MIDI_LOOP

FLASHMEM void LOOP_Delete_track(int track)
{
    // Stop active and queued notes before any SD access, retaining data until deletion succeeds.
    const int first = track == MASTER_TRACK ? 0 : track;
    const int end = track == MASTER_TRACK ? TRACKS : track + 1;

    AudioNoInterrupts();
    for (int stopped = first; stopped < end; ++stopped)
    {
        if (track == MASTER_TRACK && LOOP_run_button_state)
        {
            LOOP_track_run_memo[stopped] = LOOP_track_run[stopped];
        }
        LOOP_track_run[stopped] = false;
        Players_Manager.Stop_loop_track(stopped);
    }
    if (track == MASTER_TRACK)
    {
        LOOP_run_button_state = false;
        LOOP_metronomo_run = false;
        LOOP_metronomo_flag_IN[1] = false;
    }
    AudioInterrupts();

    // Stop the master-loop indicators without waiting for file deletion and replacement loading.
    if (track == MASTER_TRACK)
    {
        Loop_led_set.Request_all_LED_switch_off();
        LOOP_metronomo.Leds_off();
    }

    // A failed SD delete leaves the loop intact and stopped, with its previous track selection ready to resume.
    if (track == MASTER_TRACK && LOOP_id != NEW_LOOP && !LOOP_Delete_midi_loop_from_SD(LOOP_id))
    {
        Display_MidiLoop.Show_track_delete(track);
        Serial.println(F("Loop delete failed."));
        Clear_UI_events();
        return;
    }

    // Clear committed events only after the saved master has been removed successfully.
    AudioNoInterrupts();
    for (int deleted = first; deleted < end; ++deleted)
    {
        LOOP_track_run_memo[deleted] = false;
        LOOP_events[deleted] = 0;
        memset(LOOP_layer_events[deleted], 0, sizeof(LOOP_layer_events[deleted]));
        memset(LOOP_play_event[deleted], 0, sizeof(LOOP_play_event[deleted]));
        memset(LOOP_play_time[deleted], 0, sizeof(LOOP_play_time[deleted]));
        LOOP_slide[deleted] = 0;
        LOOP_pitch_int[deleted] = 0;
        LOOP_volume[deleted] = 1.0f;
        LOOP_volume_int[deleted] = 20;
    }
    AudioInterrupts();

    // Deleting the master follows whole-loop deletion and selects the next available content.
    if (track == MASTER_TRACK)
    {
        LOOP_stop_and_reset_runnig_loop_data();
        LOOP_id = NEW_LOOP;
        LOOP_original = true;
        LOOP_run_button_state = true;
        LOOP_initial_selection_pending = true;
        Golive_with_MIDI_LOOP(true);
    }
    else
    {
        // Preserve the other tracks and expose SAVE for the edited loop.
        LOOP_original = false;
        Loop_led_set.Request_track_LED_switch_off(track);
        Pointer_MidiLoop.Show_pointer(false);
        Display_MidiLoop.Show_track_all_data(track);
        LOOP_select_menu_elements();
        Display_MidiLoop.Show_menu();
        Pointer_MidiLoop.Show_pointer(true);
    }
    Clear_UI_events();
}

void LOOP_reset_all_data(void)
{
    // Clear MIDI Loop event data and reset loop state.
    LOOP_time = 0;
    LOOP_stretch_int = 100;
    LOOP_stretch = 1.0f;
    for (auto track = 0; track < TRACKS; ++track)
    {
        LOOP_events[track] = 0; // Total committed events in the track.
        memset(LOOP_layer_events[track], 0, sizeof(LOOP_layer_events[track]));
        memset(LOOP_play_event[track], 0, sizeof(LOOP_play_event[track]));
        memset(LOOP_play_time[track], 0, sizeof(LOOP_play_time[track]));
        LOOP_track_run[track] = false; // true --> il track va suonato
        LOOP_volume[track] = 1.0;
        LOOP_volume_int[track] = 20;
        LOOP_slide[track] = 0;     // slittamento temporale
        LOOP_pitch_int[track] = 0; // slittamento pitch
    }
}

void LOOP_stop_all_midi_tracks(void) // to be called inside AudioNoInterrupt()
{
    // stops running tracks
    for (auto track = 0; track < TRACKS; ++track)
    {
        LOOP_track_run[track] = false; // true --> il track va suonato
    }

    Players_Manager.Stop_all_players();

    // stops the metronome
    LOOP_metronomo_run = false;

    // cancel (if exists) last metronomo update request from MidiReader
    LOOP_metronomo_flag_IN[1] = false;

    // simulates all tracks Start/Stop when all tracks are active
    LOOP_run_button_state = false;
}

void LOOP_stop_and_reset_runnig_loop_data(void)
{
    // Stop running tracks and reset their playback state.
    AudioNoInterrupts();
    // stop all Player that execute notes of any track
    Players_Manager.Release_all_players_loop();

    LOOP_reset_all_data();

    // stops the metronome
    LOOP_metronomo_run = false;

    // cancels (if exists) last metronomo update request from MidiReader
    LOOP_metronomo_flag_IN[1] = false;
    AudioInterrupts();

    // switchs off metronomo leds
    LOOP_metronomo.Leds_off(); // va eseguito fuori da AudioNoInterrupt()
}

void LOOP_select_menu_elements(void)
{
    // voices that can be displayed
    Menu_LOOP[0] = true; // New
    Menu_LOOP[1] = true; // Save
    Menu_LOOP[2] = true; // Save as New
    Menu_LOOP[3] = true; // Delete

    // Hide actions that require events when the selected loop is empty.
    if (LOOP_id >= 0 && LOOP_events[0] == 0) // loop vuoto
    {
        Menu_LOOP[0] = false; // New
        Menu_LOOP[1] = false; // Save
        Menu_LOOP[2] = false; // Save as New
    }

    // Hide save actions when the stored loop has no edits.
    if (LOOP_id >= 0 && LOOP_original) // loop su SD e inalterato
    {
        Menu_LOOP[1] = false; // Save
        Menu_LOOP[2] = false; // Save as New
    }

    // Restrict actions to those available for an unsaved loop.
    if (LOOP_id == NEW_LOOP) // nuovo loop
    {
        Menu_LOOP[0] = false;    // New
        Menu_LOOP[2] = false;    // Save as New
        if (LOOP_events[0] == 0) // nuovo loop vuoto
        {
            Menu_LOOP[1] = false; // Save
            Menu_LOOP[3] = false; // Delete
        }
    }

    LOOP_menu_max = Menu_LOOP[0] + Menu_LOOP[1] + Menu_LOOP[2] + Menu_LOOP[3] - 1;
}

void LOOP_restart_clock(void)
{
    // Reset the loop time origin and report the restart on the serial console.
    LOOP_clock = 0;
    Serial.println("restart LOOP_clock");
}

unsigned long LOOP_Clock(void)
{
    // Convert the running loop clock to the time scale selected by the stretch factor.
    return LOOP_clock / LOOP_stretch;
}

unsigned long LOOP_zero_time(void)
{
    // Ultimo passaggio per lo 0 espresso in tempo virtuale LOOP_Clock
    //                               LOOP_zero_time()    LOOP_Clock()
    // 0-------------------------------------*---------------X----------------------------> LOOP_Clock()
    // 0------------------0------------------0---------------X-0-----------------0--------> LOOP_normalized_time()
    //
    return LOOP_Clock() - LOOP_normalized_time();
}

int LOOP_normalized_time(void)
{
    // Calcola tempo attuale normalizzato
    //                                                   LOOP_Clock()
    // 0-----------------------------------------------------X----------------------------> LOOP_Clock()
    // 0------------------0------------------0---------------X-0-----------------0--------> LOOP_normalized_time()
    //
    return LOOP_Clock() % LOOP_time;
}

// Converti un tempo normalizzato in tempo virtuale LOOP_Clock, a partire dal tempo virtuale attuale
unsigned long LOOP_Clock_time_from_virtual_time(int T_evento)
{
    // Convert an event's loop-relative time to its next absolute virtual time.
    if (T_evento < LOOP_normalized_time())
    {
        //                     T_evento                 LOOP_time
        //          0-------------*-------------------------|
        //
        //  LOOP_zero_time()      LOOP_normalized_time()
        //          |------------------------X--------------|-------------*-----------------------|--->
        //                                                             return
        return LOOP_zero_time() + LOOP_time + T_evento;
    }

    else
    {
        //                                               T_evento                    L_t
        //          0----------------------------------------*------------------------|
        //
        //  LOOP_zero_time()  LOOP_normalized_time()
        //          |------------------X---------------------*------------------------|----------------------------------------------------------|--->
        //                                                 return
        return LOOP_zero_time() + T_evento;
    }
}

FLASHMEM bool LOOP_Print_midi_loop_complete_data(int loop_id)
{
    // Read and print all data from a stored MIDI Loop file.
    if (false)
    {
        return false;
    }

    Serial.print("****  MIDI_LOOP complete data for loop: ");
    Serial.println(loop_id);
    Serial.println();

    // uint32_t LOOP_time;
    Serial.print("uint32_t LOOP_time: ");
    Serial.println(LOOP_time);

    // uint32_t LOOP_events[TRACKS]
    Serial.println("uint32_t LOOP_events[TRACKS]");
    for (auto i = 0; i < TRACKS; ++i)
    {
        Serial.println(LOOP_events[i]);
    }

    // int LOOP_slide[TRACKS]
    Serial.println("int LOOP_slide[TRACKS]");
    for (auto i = 0; i < TRACKS; ++i)
    {
        Serial.println(LOOP_slide[i]);
    }

    // int LOOP_pitch_int[TRACKS]
    Serial.println("int LOOP_pitch_int[TRACKS]");
    for (auto i = 0; i < TRACKS; ++i)
    {
        Serial.println(LOOP_pitch_int[i]);
    }

    // float LOOP_stretch
    Serial.print("int LOOP_stretch : ");
    Serial.println(LOOP_stretch_int);

    for (int track = 0; track < TRACKS; ++track)
    {
        for (int layer = 0; layer < LOOP_LAYERS; ++layer)
        {
            Serial.print("Track: ");
            Serial.print(track);
            Serial.print(" layer: ");
            Serial.print(layer);
            Serial.print(" events: ");
            Serial.println(LOOP_layer_events[track][layer]);
            for (uint32_t event = 0; event < LOOP_layer_events[track][layer]; ++event)
            {
                const LOOP_struct &item = LOOP_element[track][layer][event];
                Serial.print(item.time);
                Serial.print(" ");
                Serial.print(item.midi_channel);
                Serial.print(" ");
                Serial.print(item.note_number);
                Serial.print(" ");
                Serial.print(item.velocity);
                Serial.print(" ");
                Serial.println(item.note_on);
            }
        }
    }
    return true;
}

void LOOP_Filename_midi_loop(int loop_id, char (&filename)[LOOP_FILENAME_SIZE])
{
    // Build the numeric filename used to store this MIDI loop.
    snprintf(filename, sizeof(filename), "%d.loop", loop_id);
}

void LOOP_Path_midi_loop(int loop_id, char (&path)[LOOP_PATH_SIZE])
{
    // Resolve the loop filename within the private MIDI loop directory.
    char filename[LOOP_FILENAME_SIZE];
    LOOP_Filename_midi_loop(loop_id, filename);
    snprintf(path, sizeof(path), "/LILLA_PRIVATE/MIDI_LOOPS/%s", filename);
}

// Loop SD v4: magic, track/layer counts, original duration, per-layer event counts,
// track slides/pitches, then 8-byte events in track/layer order.
// Little-endian bytes are stored as one decimal byte per line.
static constexpr char LOOP_SD_MAGIC[] = "LILLALOOP 4\r\n"; // Layered MIDI Loop SD format without playback tempo; previous formats are not accepted.
static_assert(sizeof(int) == 4 && sizeof(LOOP_struct) == 8 && offsetof(LOOP_struct, note_on) == 7, "Loop SD event layout changed");

FLASHMEM bool LOOP_Read_bytes(FsFile &file, void *destination, size_t size)
{
    // Decode decimal byte lines into a binary value or buffer.
    auto *bytes = static_cast<uint8_t *>(destination);
    for (size_t i = 0; i < size; ++i)
    {
        unsigned int value = 0;
        unsigned int digits = 0;
        int c = file.read();
        while (c >= '0' && c <= '9' && digits < 3)
        {
            value = value * 10 + c - '0';
            ++digits;
            c = file.read();
        }
        if (c == '\r')
        {
            c = file.read();
        }
        if (digits == 0 || value > 255 || c != '\n')
        {
            return false;
        }
        bytes[i] = static_cast<uint8_t>(value);
    }

    return true;
}

FLASHMEM bool LOOP_Write_bytes(FsFile &file, const void *source, size_t size)
{
    // Encode a binary value or buffer as decimal byte lines.
    const auto *bytes = static_cast<const uint8_t *>(source);
    for (size_t i = 0; i < size; ++i)
    {
        const size_t expected = (bytes[i] >= 100 ? 3 : (bytes[i] >= 10 ? 2 : 1)) + 2;
        if (file.println(bytes[i]) != expected)
        {
            return false;
        }
    }

    return true;
}

FLASHMEM bool LOOP_Read_midi_loop_file(FsFile &file, bool load)
{
    // Validate a MIDI Loop file and optionally load its data into RAM.
    for (size_t i = 0; i < sizeof(LOOP_SD_MAGIC) - 1; ++i)
    {
        if (file.read() != LOOP_SD_MAGIC[i])
        {
            return false;
        }
    }

    // Read the loop dimensions and duration before interpreting track data.
    uint32_t tracks = 0, layers = 0, duration = 0;
    uint32_t counts[TRACKS][LOOP_LAYERS] = {};
    int slides[TRACKS], pitches[TRACKS];
    if (!LOOP_Read_bytes(file, &tracks, sizeof(tracks)) || tracks != TRACKS || !LOOP_Read_bytes(file, &layers, sizeof(layers)) || layers != LOOP_LAYERS || !LOOP_Read_bytes(file, &duration, sizeof(duration)))
    {
        return false;
    }

    // Read bounded event counts for every track and layer.
    for (int track = 0; track < TRACKS; ++track)
    {
        for (int layer = 0; layer < LOOP_LAYERS; ++layer)
        {
            // Validate counts in both passes before using them as array bounds.
            if (!LOOP_Read_bytes(file, &counts[track][layer], sizeof(uint32_t)) || counts[track][layer] > LOOP_EVENTS)
            {
                return false;
            }
        }
    }

    if (!LOOP_Read_bytes(file, slides, sizeof(slides)) || !LOOP_Read_bytes(file, pitches, sizeof(pitches)))
    {
        return false;
    }

    // Validate duration, offsets and pitches during the verification pass.
    if (!load)
    {
        if (duration == 0 || duration > LOOP_MAX_DURATION_MS || counts[MASTER_TRACK][0] == 0)
        {
            return false;
        }
        for (int track = 0; track < TRACKS; ++track)
        {
            if (slides[track] < 0 || static_cast<uint32_t>(slides[track]) >= duration || pitches[track] < -24 || pitches[track] > 24)
            {
                return false;
            }
        }
    }

    // Decode each stored event, validating it before the loading pass publishes it.
    for (int track = 0; track < TRACKS; ++track)
    {
        for (int layer = 0; layer < LOOP_LAYERS; ++layer)
        {
            for (uint32_t event = 0; event < counts[track][layer]; ++event)
            {
                uint8_t bytes[8];
                if (!LOOP_Read_bytes(file, bytes, sizeof(bytes)))
                {
                    return false;
                }
                int time;
                memcpy(&time, bytes, sizeof(time));
                if (!load && (time < 0 || static_cast<uint32_t>(time) > duration || bytes[4] > 15 || bytes[5] > 127 || bytes[6] > 127 || bytes[7] > 1))
                {
                    return false;
                }
                if (load)
                {
                    LOOP_element[track][layer][event] = {time, bytes[4], bytes[5], bytes[6], bytes[7] != 0};
                }
            }
        }
    }

    // Reject trailing data and incomplete reads before accepting the loop file.
    if (file.getError() || file.curPosition() != file.fileSize())
    {
        return false;
    }

    // Publish the loaded duration, track counts and timing parameters.
    if (load)
    {
        LOOP_time = duration;
        memcpy(LOOP_layer_events, counts, sizeof(counts));
        for (int track = 0; track < TRACKS; ++track)
        {
            LOOP_events[track] = 0;
            for (int layer = 0; layer < LOOP_LAYERS; ++layer)
            {
                LOOP_events[track] += counts[track][layer];
            }
        }
        memcpy(LOOP_slide, slides, sizeof(slides));
        memcpy(LOOP_pitch_int, pitches, sizeof(pitches));

        // Restore the original duration whenever a stored loop is loaded.
        LOOP_stretch_int = 100;
        LOOP_stretch = 1.0f;
    }

    return true;
}

FLASHMEM bool LOOP_Compile_midi_loop_file(FsFile &file)
{
    // Serialize the current MIDI Loop data into the supplied file.
    const uint32_t tracks = TRACKS;
    const uint32_t layers = LOOP_LAYERS;
    if (file.write(LOOP_SD_MAGIC, sizeof(LOOP_SD_MAGIC) - 1) != sizeof(LOOP_SD_MAGIC) - 1 || !LOOP_Write_bytes(file, &tracks, sizeof(tracks)) || !LOOP_Write_bytes(file, &layers, sizeof(layers)))
    {
        return false;
    }

    // Write the original loop duration and track metadata; playback tempo remains temporary.
    if (!LOOP_Write_bytes(file, &LOOP_time, sizeof(LOOP_time)) || !LOOP_Write_bytes(file, LOOP_layer_events, sizeof(LOOP_layer_events)) || !LOOP_Write_bytes(file, LOOP_slide, sizeof(LOOP_slide)) || !LOOP_Write_bytes(file, LOOP_pitch_int, sizeof(LOOP_pitch_int)))
    {
        return false;
    }

    // Serialize all recorded events in track and layer order.
    for (int track = 0; track < TRACKS; ++track)
    {
        for (int layer = 0; layer < LOOP_LAYERS; ++layer)
        {
            for (uint32_t event = 0; event < LOOP_layer_events[track][layer]; ++event)
            {
                if (!LOOP_Write_bytes(file, &LOOP_element[track][layer][event], sizeof(LOOP_struct)))
                {
                    return false;
                }
            }
        }
    }

    return true;
}

FLASHMEM bool LOOP_Recover_SD_file(const char *path)
{
    // Recover the backup when the primary loop file is missing; otherwise preserve the existing files.
    char backup[LOOP_SIDECAR_PATH_SIZE];
    snprintf(backup, sizeof(backup), "%s.bak", path);
    return SD.exists(path) || !SD.exists(backup) || SD.rename(backup, path);
}

FLASHMEM bool LOOP_Copy_midi_loop_from_RAM_to_SD(int loop_id)
{
    // Save the current MIDI Loop to SD using the requested ID.
    if (loop_id < 0 || loop_id >= MIDI_LOOP_FILES || !SdStorage::Begin())
    {
        return false;
    }

    if (!SdStorage::Ensure() || (!SD.exists("/LILLA_PRIVATE/MIDI_LOOPS") && !SD.mkdir("/LILLA_PRIVATE/MIDI_LOOPS")))
    {
        return false;
    }

    // Prepare the replacement paths and recover any previous interrupted rename.
    char path[LOOP_PATH_SIZE];
    LOOP_Path_midi_loop(loop_id, path);
    char temporary[LOOP_SIDECAR_PATH_SIZE];
    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    char backup[LOOP_SIDECAR_PATH_SIZE];
    snprintf(backup, sizeof(backup), "%s.bak", path);
    if (!LOOP_Recover_SD_file(path))
    {
        return false;
    }

    // Write and close the temporary loop file before verifying its contents.
    FsFile file = SD.sdfs.open(temporary, O_WRONLY | O_CREAT | O_TRUNC);
    if (!file)
    {
        return false;
    }

    const bool written = LOOP_Compile_midi_loop_file(file) && file.sync();
    const bool closed = file.close();
    if (!written || !closed)
    {
        return false;
    }

    // Read the temporary file back without changing the active loop.
    file = SD.sdfs.open(temporary, O_RDONLY);
    const bool verified = file && LOOP_Read_midi_loop_file(file, false);
    file.close();
    if (!verified)
    {
        return false;
    }

    // Retain the previous loop as a backup before publishing the replacement.
    const bool had_previous = SD.exists(path);
    if (had_previous)
    {
        if (SD.exists(backup) && !SD.remove(backup))
        {
            return false;
        }
        if (!SD.rename(path, backup))
        {
            return false;
        }
    }

    // Publish the verified file and recover the previous name if the rename fails.
    if (!SD.rename(temporary, path))
    {
        if (had_previous && !SD.rename(backup, path))
        {
            Serial.println(F("Loop replacement failed; previous loop retained in .loop.bak."));
        }
        return false;
    }

    return true; // Keep .bak until the next successful replacement or explicit deletion.
}

FLASHMEM bool LOOP_Copy_midi_loop_from_SD_to_RAM(int loop_id)
{
    // Load the selected MIDI Loop from SD.
    if (loop_id < 0 || loop_id >= MIDI_LOOP_FILES || !SdStorage::Begin())
    {
        return false;
    }

    char path[LOOP_PATH_SIZE];
    LOOP_Path_midi_loop(loop_id, path);
    if (!LOOP_Recover_SD_file(path))
    {
        return false;
    }

    // Validate the complete stored loop before changing active playback data.
    FsFile file = SD.sdfs.open(path, O_RDONLY);
    if (!file || !LOOP_Read_midi_loop_file(file, false) || !file.seekSet(0))
    {
        return false; // No active-loop data has been changed.
    }

    LOOP_stop_and_reset_runnig_loop_data();

    // Same reader, no second semantic validation and no full-loop staging buffer.
    const bool loaded = LOOP_Read_midi_loop_file(file, true);
    file.close();

    // Reset partial data if the second read fails during loop loading.
    if (!loaded)
    {
        LOOP_reset_all_data(); // A read failure must never expose partially loaded events to playback.
        LOOP_id = NEW_LOOP;
        LOOP_original = false;
        return false;
    }

    LOOP_original = true;
    return true;
}

FLASHMEM bool LOOP_Delete_midi_loop_from_SD(int loop_id)
{
    // Delete the selected MIDI Loop file from SD.
    if (loop_id < 0 || loop_id >= MIDI_LOOP_FILES || !SdStorage::Begin())
    {
        return false;
    }

    char path[LOOP_PATH_SIZE];
    LOOP_Path_midi_loop(loop_id, path);

    // Remove sidecars first so a deleted loop cannot be rediscovered through its backup.
    for (const char *suffix : {".tmp", ".bak", ""})
    {
        char target[LOOP_SIDECAR_PATH_SIZE];
        snprintf(target, sizeof(target), "%s%s", path, suffix);
        if (SD.exists(target) && !SD.remove(target))
        {
            return false;
        }
    }

    return true;
}

bool LOOP_Look_for_midi_loop_in_SD(int loop_id)
{
    // Initialize SD and check for the loop file or its backup copy.
    if (SdStorage::Begin())
    {
        if (!SD.exists("/LILLA_PRIVATE/MIDI_LOOPS"))
        {
            Serial.println(F("LOOP_Look_for_midi_loop_in_SD(int loop_id) - file doesn't exist."));
            return false;
        }

        char full_path[LOOP_PATH_SIZE];
        LOOP_Path_midi_loop(loop_id, full_path);
        char backup[LOOP_SIDECAR_PATH_SIZE];
        snprintf(backup, sizeof(backup), "%s.bak", full_path);

        if (SD.exists(full_path) || SD.exists(backup))
        {
            return true;
        }
        else
        {
            Serial.println(F("LOOP_Look_for_midi_loop_in_SD(int loop_id) - file doesn't exist."));
            return false;
        }
    }
    Serial.println(F("LOOP_Look_for_midi_loop_in_SD(int loop_id) - ERROR - SD not present!"));
    return false;
}

FLASHMEM int LOOP_Get_first_loop_id_free(void)
{
    // Find the first unused MIDI Loop file ID on SD.
    if (!SdStorage::Begin())
    {
        Serial.println(F("LOOP_Get_first_loop_id_free(void) - ERROR - SD not present!"));
        return -1;
    }
    else if (!SD.exists("/LILLA_PRIVATE/MIDI_LOOPS"))
    {
        Serial.println(F("LOOP_Get_first_loop_id_free(void) - no .loop file in SD."));
        return 0; // The export procedure creates the directory on the first save.
    }

    for (auto loop_id = 0; loop_id < MIDI_LOOP_FILES; ++loop_id)
    {
        char full_path[LOOP_PATH_SIZE];
        LOOP_Path_midi_loop(loop_id, full_path);
        char backup[LOOP_SIDECAR_PATH_SIZE];
        snprintf(backup, sizeof(backup), "%s.bak", full_path);
        if (!SD.exists(full_path) && !SD.exists(backup))
        {
            Serial.print(F("LOOP_Get_first_loop_id_free(void) - loop_id: "));
            Serial.println(loop_id);
            return loop_id;
        }
    }
    Serial.println(F("LOOP_Get_first_loop_id_free(void) - Please delete one .loop file in SD."));
    return -3;
}

FLASHMEM int LOOP_Get_next_loop_id_in_SD(int loop_id)
{
    // Find the next stored MIDI Loop ID after the supplied selection.
    if (!SdStorage::Begin())
    {
        Serial.println(F("LOOP_Get_next_loop_id_in_SD(int loop_id) - ERROR - SD not present!"));
        return loop_id;
    }
    else if (!SD.exists("/LILLA_PRIVATE/MIDI_LOOPS"))
    {
        Serial.println(F("LOOP_Get_next_loop_id_in_SD(int loop_id) - no .loop file in SD."));
        return loop_id;
    }

    for (auto next_loop = loop_id + 1; next_loop < MIDI_LOOP_FILES; ++next_loop)
    {
        char full_path[LOOP_PATH_SIZE];
        LOOP_Path_midi_loop(next_loop, full_path);
        char backup[LOOP_SIDECAR_PATH_SIZE];
        snprintf(backup, sizeof(backup), "%s.bak", full_path);
        if (SD.exists(full_path) || SD.exists(backup))
        {
            return next_loop;
        }
    }

    Serial.println(F("LOOP_Get_next_loop_id_in_SD(int loop_id) - loop_id is the last .loop file in SD."));
    return loop_id;
}

FLASHMEM int LOOP_Get_previous_loop_id_in_SD(int loop_id)
{
    // Find the previous stored MIDI Loop ID before the supplied selection.
    if (loop_id <= 0)
    {
        Serial.println(F("LOOP_Get_previous_loop_id_in_SD(int loop_id) - no .loop file before this!"));
        return loop_id;
    }

    if (!SdStorage::Begin())
    {
        Serial.println(F("LOOP_Get_previous_loop_id_in_SD(int loop_id) - ERROR - SD not present!"));
        return loop_id;
    }
    else if (!SD.exists("/LILLA_PRIVATE/MIDI_LOOPS"))
    {
        Serial.println(F("LOOP_Get_previous_loop_id_in_SD(int loop_id) - no .loop file in SD."));
        return loop_id;
    }
    for (auto previous_loop = loop_id - 1; previous_loop >= 0; --previous_loop)
    {
        char full_path[LOOP_PATH_SIZE];
        LOOP_Path_midi_loop(previous_loop, full_path);
        char backup[LOOP_SIDECAR_PATH_SIZE];
        snprintf(backup, sizeof(backup), "%s.bak", full_path);
        if (SD.exists(full_path) || SD.exists(backup))
        {
            return previous_loop;
        }
    }
    Serial.println(F("LOOP_Get_previous_loop_id_in_SD(int loop_id) - loop_id is the first .loop file in SD."));
    return loop_id;
}

// ***************************************************************************************************************
// **********************************            VIRTUAL FILE SYSTEM            **********************************
// ***************************************************************************************************************

FLASHMEM int VFS_Select_packets(void)
{
    // Keep Value/Select and the existing VFS page for the allocation decision.
    Display_Storage.VFS_Make_presentation();

    // Reserve filesystem headroom before offering recording space.
    const uint32_t size = Get_flash_size();
    const uint32_t occupied = Get_flash_occupation();
    VFS_packets_max = size > occupied && size - occupied > FLASH_FREE_SPACE ? (size - occupied - FLASH_FREE_SPACE) / PACKET_DIM : 0;
    VFS_packets_max = constrain(VFS_packets_max, 0, VFS_PACKETS_MAX);

    if (VFS_packets_max > 40)
    {
        Display_Storage.VFS_Make_assignments();
        VFS_packets = VFS_packets_max / 3.0f; // questa proporzione puo' essere modifitata a piacere
        Display_Storage.VFS_show_packets();
        bool confirmation = false;

        Clear_UI_events();
        while (!confirmation)
        {
            Shifters_manager.Update();

            result = Read_encoder_simple(EN_PB_Value);
            if (result != 0)
            {
                if (result == +1)
                {
                    if (VFS_packets <= (VFS_packets_max - 2))
                    {
                        VFS_packets += 2;
                        Display_Storage.VFS_show_packets();
                    }
                }
                else
                {
                    if (VFS_packets >= 2)
                    {
                        VFS_packets -= 2;
                        Display_Storage.VFS_show_packets();
                    }
                }
            }

            if (Read_pushbutton(EN_PB_Select))
            {
                confirmation = true;
            }
        }
        Clear_UI_events();

        return VFS_packets;
    }

    // With no usable recording area, continue with an empty VFS.
    Display_Storage.VFS_Make_not_enough_memory_for_sampler();
    delay(3000);
    VFS_packets = 0;
    return 0;
}

FLASHMEM bool VFS_Create_packets(int packets)
{
    // Reuse complete packet files on retry and verify every newly allocated file.
    char filename[NAME_PACKET_SIZE];
    for (int id = 0; id < packets; ++id)
    {
        Get_packet_name(id, filename);
        if (!SerialFlash.exists(filename) && !SerialFlash.createErasable(filename, PACKET_DIM))
        {
            return false;
        }
        SerialFlashFile file;
        if (!VFS_Open_packet(id, file))
        {
            return false;
        }
    }
    VFS_packets = packets;
    return true;
}

FLASHMEM void VFS_Make_VFS(void)
{
    // Ordinary import keeps the existing selection page and completion notice.
    const int packets = VFS_Select_packets();
    Require_VFS(VFS_Create_packets(packets));
    if (packets > 0)
    {
        Display_Storage.VFS_Make_restart();
        delay(10000);
    }
}

int VFS_Get_packets(void)
{
    // Count the VFS packet files present in Flash.
    char packet_filename[NAME_PACKET_SIZE];
    int value = 0;
    for (auto i = 0; i < VFS_PACKETS_MAX; ++i)
    {
        if (SerialFlash.exists(Get_packet_name(i, packet_filename)))
        {
            ++value;
        }
    }

    return value;
}

FLASHMEM void VFS_Print_allocation(void)
{
    // Print the VFS and Direct Sampler packet allocation to Serial.
    Serial.println();

    Serial.println(F("*** VFS_Print_allocation() *** "));
    Serial.print(F("VFS_packets: "));
    Serial.println(VFS_packets);

    Serial.print(F("DS_VFS_packets: "));
    Serial.println(DS_VFS_packets);

    Serial.print(F("DS_First_packet: "));
    Serial.print(DS_First_packet);
    Serial.print(F(" DS_Last_packet: "));
    Serial.println(DS_Last_packet);

    Serial.println(F("*** Finished *** "));
    Serial.println();
}

inline VFS_Audio_guard::VFS_Audio_guard()
{
    // Suspend audio processing for the lifetime of the guarded Flash operation.
    AudioNoInterrupts();
}

inline bool VFS_Audio_guard::Complete()
{
    // Mark the guarded operation successful so destruction may restore audio processing.
    successful = true;
    return true;
}

inline VFS_Audio_guard::~VFS_Audio_guard()
{
    // Restore audio only after a successful operation with ready Flash and a previously enabled audio IRQ.
    if (successful && enabled && SerialFlash.ready())
    {
        AudioInterrupts();
    }
}

FLASHMEM void Require_VFS(bool result)
{
    // Stop further processing and report a failed VFS operation.
    if (result)
    {
        return;
    }

    Serial.println(F("VFS operation failed; restart required. Incomplete recordings remain marked in FRAM."));

    AudioNoInterrupts();
    Trigger.Stop();
    Midi_reader.Stop();
    while (true)
    {
        delay(10);
    }
}

FLASHMEM bool VFS_Valid_span(const VFS_Recording &entry)
{
    // Validate the recording packet range, accounting for both channels of a stereo recording.
    const int channels = entry.stereo ? 2 : 1;
    return entry.packets >= 0 && entry.packets <= DS_VFS_packets / channels && (entry.packets == 0 || (entry.first_packet >= DS_First_packet && entry.first_packet <= DS_VFS_packets - entry.packets * channels));
}

FLASHMEM bool VFS_Compile_FAT_table(void)
{
    // Build the packet ownership table from recording metadata and validate it.
    if (DS_First_packet < 0 || DS_VFS_packets < DS_First_packet || DS_VFS_packets > VFS_PACKETS_DS)
    {
        return false;
    }

    // Rebuild packet ownership from validated, non-overlapping recordings.
    VFS_Reset_FAT_table();
    for (int id = 0; id < RECORDINGS; ++id)
    {
        const auto &entry = Recording[id];
        if (!VFS_Valid_span(entry))
        {
            return false;
        }
        if (entry.consistent)
        {
            const int end = entry.first_packet + entry.packets * (entry.stereo ? 2 : 1);
            for (int packet = entry.first_packet; packet < end; ++packet)
            {
                if (VFS_FAT_table[packet] != -1)
                {
                    return false; // Never erase or move recordings with overlapping ownership.
                }
                VFS_FAT_table[packet] = id;
            }
        }
    }

    return true;
}

void VFS_Reset_FAT_table(void)
{
    // Mark every recording packet free before rebuilding the allocation map.
    Serial.println(F("*** VFS_Reset_FAT_table() *** "));
    for (auto i = DS_First_packet; i < DS_VFS_packets; ++i)
    {
        VFS_FAT_table[i] = -1;
    }
}

int VFS_Get_first_packet_free(void)
{
    // Find the first available recording packet.
    for (auto i = DS_First_packet; i < DS_VFS_packets; ++i)
    {
        if (VFS_FAT_table[i] == -1)
        {
            Serial.print(F("First packet free is: "));
            Serial.println(i);
            return i;
        }
    }

    return -1;
}

FLASHMEM void VFS_Erase_all_packets(void)
{
    // Erase all VFS packet files.
    char packet_filename[NAME_PACKET_SIZE];
    Serial.println("*** Erase ALL Packets and VFS_FAT ***");
    for (auto i = 0; i < VFS_PACKETS_MAX; ++i) // for(auto i = 0; i < VFS_packets; ++i)
    {
        if (SerialFlash.exists(Get_packet_name(i, packet_filename)))
        {
            Require_VFS(VFS_Erase_packet(i));
        }
    }

    Serial.println(F("*** Finished *** "));
    Serial.println();
}

FLASHMEM void VFS_Erase_all_packets_for_DS(void)
{
    // Erase packets reserved for Direct Sampling.
    Serial.println("*** Erase ALL Packets for Direct Sampling and VFS_FAT ***");
    for (auto i = DS_First_packet; i <= DS_Last_packet; ++i)
    {
        Require_VFS(VFS_Erase_packet(i));
    }

    Serial.println(F("*** Finished *** "));
    Serial.println();
}

static constexpr uint32_t VFS_FLASH_TIMEOUT_MS = 10000;
static constexpr uint32_t VFS_COPY_BYTES = 256; // Chunk size used for VFS packet copies and verification.

FLASHMEM bool VFS_Wait_flash(void)
{
    // Wait for Flash readiness with a bounded timeout.
    const uint32_t start = millis();
    while (!SerialFlash.ready())
    {
        if (static_cast<uint32_t>(millis() - start) >= VFS_FLASH_TIMEOUT_MS)
        {
            return false;
        }
        delay(1);
    }

    return true;
}

FLASHMEM bool VFS_Open_packet(int id, SerialFlashFile &file)
{
    // Open a packet and validate its size and erase-block alignment.
    char packet_filename[NAME_PACKET_SIZE];
    if (id < 0 || id >= VFS_PACKETS_MAX || !VFS_Wait_flash())
    {
        return false;
    }

    file = SerialFlash.open(Get_packet_name(id, packet_filename));
    const uint32_t block = SerialFlash.blockSize();
    return file && file.size() == PACKET_DIM && block > 0 && PACKET_DIM % block == 0 && file.getFlashAddress() % block == 0;
}

FLASHMEM bool VFS_Packet_is_blank(SerialFlashFile &file, bool &blank)
{
    // Scan a packet for erased bytes and report whether it is blank.
    uint8_t buffer[VFS_COPY_BYTES];
    blank = false;
    file.seek(0);
    for (uint32_t offset = 0; offset < PACKET_DIM; offset += sizeof(buffer))
    {
        if (!VFS_Wait_flash() || file.read(buffer, sizeof(buffer)) != sizeof(buffer))
        {
            return false;
        }
        for (uint8_t value : buffer)
        {
            if (value != 0xFF)
            {
                return true;
            }
        }
    }

    blank = true;
    return true;
}

FLASHMEM bool VFS_Erase_packet(int value)
{
    // Erase one packet and report whether the operation succeeded.
    VFS_Audio_guard audio_guard;
    SerialFlashFile file;
    if (!VFS_Open_packet(value, file))
    {
        return false;
    }

    // Issue one physical erase at a time so the driver's internal wait cannot hide a timeout.
    const uint32_t block = SerialFlash.blockSize();
    for (uint32_t offset = 0; offset < PACKET_DIM; offset += block)
    {
        SerialFlash.eraseBlock(file.getFlashAddress() + offset);
        if (!VFS_Wait_flash())
        {
            return false;
        }
    }

    // Verify the erased packet before marking it free in the allocation table.
    bool blank = false;
    if (!VFS_Packet_is_blank(file, blank) || !blank)
    {
        return false;
    }

    if (value >= DS_First_packet && value < DS_VFS_packets)
    {
        VFS_FAT_table[value] = -1;
    }
    return audio_guard.Complete();
}

FLASHMEM bool VFS_Save_recording_verified(int id)
{
    // Save recording metadata and verify it by reading it back.
    const VFS_Recording expected = Recording[id];
    if (Archive.Save_DS_Recording(id) != LillaFRAM_2x512::ERROR_0)
    {
        return false;
    }

    // Read the saved recording back and compare its persistent fields.
    const byte result = Archive.Read_DS_Recording(id); // Uses the public CRC-checked reader.
    const auto &stored = Recording[id];
    const bool verified = result == LillaFRAM_2x512::ERROR_0 && stored.first_packet == expected.first_packet && stored.packets == expected.packets && stored.stereo == expected.stereo && stored.consistent == expected.consistent;
    Recording[id] = expected;
    return verified;
}

FLASHMEM bool VFS_Clean_up_orphan_packets(void)
{
    // Erase packets that are no longer referenced by valid recordings.
    VFS_Audio_guard audio_guard;
    if (!VFS_Compile_FAT_table())
    {
        return false;
    }

    // Erase only unowned packets that still contain data.
    for (int packet = DS_First_packet; packet < DS_VFS_packets; ++packet)
    {
        if (VFS_FAT_table[packet] == -1)
        {
            SerialFlashFile file;
            bool blank = false;
            if (!VFS_Open_packet(packet, file) || !VFS_Packet_is_blank(file, blank))
            {
                return false;
            }
            if (!blank && !VFS_Erase_packet(packet))
            {
                return false;
            }
        }
    }

    return audio_guard.Complete();
}

FLASHMEM bool VFS_Clean_up_VFS(void)
{
    // Clean invalid recording data and reclaim unused VFS storage.
    VFS_Audio_guard audio_guard;
    if (!VFS_Compile_FAT_table())
    {
        return false;
    }

    // Persist deletion intent for every inconsistent recording before erasing audio.
    bool pending = false;
    for (int id = 0; id < RECORDINGS; ++id)
    {
        if (!Recording[id].consistent)
        {
            // Also covers runtime Delete: persist intent before the first Flash change.
            if (!VFS_Save_recording_verified(id))
            {
                return false;
            }

            pending = true;
        }
    }

    if (!pending)
    {
        return audio_guard.Complete();
    }

    // Keep every pending marker until originals AND orphaned destinations are erased.
    // A second power loss during cleanup will therefore cause cleanup to run again.
    if (!VFS_Clean_up_orphan_packets())
    {
        return false;
    }

    // Clear pending recording metadata only after orphan cleanup succeeds.
    for (int id = 0; id < RECORDINGS; ++id)
    {
        if (!Recording[id].consistent)
        {
            const VFS_Recording previous = Recording[id];
            Recording[id] = {};
            Recording[id].consistent = true;
            if (!VFS_Save_recording_verified(id))
            {
                Recording[id] = previous;
                return false;
            }
        }
    }

    return audio_guard.Complete();
}

FLASHMEM bool VFS_Packet_used_bytes(SerialFlashFile &file, uint32_t &used)
{
    // Find the used packet length by scanning backward past erased audio samples.
    uint8_t buffer[VFS_COPY_BYTES];
    for (uint32_t end = PACKET_DIM; end > 0; end -= sizeof(buffer))
    {
        file.seek(end - sizeof(buffer));
        if (!VFS_Wait_flash() || file.read(buffer, sizeof(buffer)) != sizeof(buffer))
        {
            return false;
        }
        for (int i = sizeof(buffer) - 1; i >= 0; --i)
        {
            if (buffer[i] != 0xFF)
            {
                used = (end - sizeof(buffer) + i + 2) & ~1U; // Preserve the complete final 16-bit sample.
                return true;
            }
        }
    }

    used = 0;
    return true;
}

FLASHMEM bool VFS_Shift_file(int to_packet, int recording_id)
{
    // Move a recording to the requested packet position and update its metadata.
    VFS_Audio_guard audio_guard;
    if (recording_id < 0 || recording_id >= RECORDINGS)
    {
        return false;
    }

    const auto &entry = Recording[recording_id];
    if (!VFS_Valid_span(entry) || entry.consistent || entry.packets == 0 || to_packet < DS_First_packet || to_packet >= entry.first_packet)
    {
        return false;
    }

    // Copy the recording's channel packets into the earlier destination span.
    const int from_packet = entry.first_packet;
    const int channels = entry.stereo ? 2 : 1;
    const int packets = entry.packets * channels;
    uint8_t source[VFS_COPY_BYTES], actual[VFS_COPY_BYTES];
    for (int i = 0; i < packets; ++i)
    {
        SerialFlashFile from, to;
        if (!VFS_Open_packet(from_packet + i, from) || !VFS_Open_packet(to_packet + i, to))
        {
            return false;
        }
        uint32_t used = PACKET_DIM;

        // Runtime byte counts are inferred, not stored. Inspect each channel's actual tail independently.
        if (i / channels == entry.packets - 1 && !VFS_Packet_used_bytes(from, used))
        {
            return false;
        }

        if (!VFS_Erase_packet(to_packet + i))
        {
            return false;
        }

        // Copy and verify each used audio chunk before advancing to the next packet.
        from.seek(0);
        to.seek(0);
        for (uint32_t offset = 0; offset < used; offset += VFS_COPY_BYTES)
        {
            const uint32_t count = used - offset < VFS_COPY_BYTES ? used - offset : VFS_COPY_BYTES;
            if (!VFS_Wait_flash() || from.read(source, count) != count || to.write(source, count) != count || !VFS_Wait_flash())
            {
                return false;
            }
            to.seek(offset);
            if (to.read(actual, count) != count || memcmp(source, actual, count) != 0)
            {
                return false;
            }
        }
    }

    // Overlapping source packets are already destinations: erase only the abandoned source tail.
    const int tail = from_packet > to_packet + packets ? from_packet : to_packet + packets;
    for (int packet = tail; packet < from_packet + packets; ++packet)
    {
        if (!VFS_Erase_packet(packet))
        {
            return false;
        }
    }

    return audio_guard.Complete();
}

FLASHMEM bool VFS_Defragment(void)
{
    // Compact recording packets to consolidate free VFS storage.
    VFS_Audio_guard audio_guard;
    if (!VFS_Compile_FAT_table())
    {
        return false;
    }

    for (int id = 0; id < RECORDINGS; ++id)
    {
        if (!Recording[id].consistent)
        {
            return false; // Cleanup must precede compaction.
        }
    }
    int destination = DS_First_packet;
    int source = DS_First_packet;
    while (source < DS_VFS_packets)
    {
        const int id = VFS_FAT_table[source];
        if (id < 0)
        {
            ++source;
            continue;
        }
        auto &entry = Recording[id];
        const int packets = entry.packets * (entry.stereo ? 2 : 1);
        if (destination < source)
        {
            // Check file geometry before changing the persistent validity marker.
            for (int i = 0; i < packets; ++i)
            {
                SerialFlashFile from, to;
                if (!VFS_Open_packet(source + i, from) || !VFS_Open_packet(destination + i, to))
                {
                    return false;
                }
            }

            entry.consistent = false;
            if (!VFS_Save_recording_verified(id) || !VFS_Shift_file(destination, id))
            {
                return false;
            }
            entry.first_packet = destination;
            entry.consistent = true;
            if (!VFS_Save_recording_verified(id))
            {
                entry.first_packet = source;
                entry.consistent = false;
                return false;
            }
            for (int i = source; i < source + packets; ++i)
            {
                VFS_FAT_table[i] = -1;
            }
            for (int i = destination; i < destination + packets; ++i)
            {
                VFS_FAT_table[i] = id;
            }
        }
        destination += packets;
        source += packets;
    }
    return audio_guard.Complete();
}

FLASHMEM void VFS_Print_FAT(void)
{
    // Print the packet ownership table to Serial.
    Serial.println();
    for (auto i = DS_First_packet; i < DS_VFS_packets; ++i)
    {
        Serial.print("VFS_FAT_table[");
        Serial.print(i);
        Serial.print("] = ");
        Serial.println(VFS_FAT_table[i]);
    }

    Serial.println();
}

// ***************************************************************************************************************
// **********************************            STANDARD RAW FILES             **********************************
// ***************************************************************************************************************

// Complete SD backups: metadata v3 binds every audio channel by length and CRC.
// RAW files preserve full allocated packets, including erased tails, without trusting inferred runtime lengths.
static constexpr char BACKUP_ROOT[] = "/DATA_BACKUPS";         // SD directory containing the published full backup.
static constexpr char RESTORE_ROOT[] = "/RESTORE_FROM_BACKUP"; // User-selected backup contents to restore.
static constexpr char BACKUP_CONFIG[] = "LILLA_CONFIG.fram";   // Configuration filename within a full SD backup.

FLASHMEM uint32_t BACKUP_Update_crc(uint32_t crc, const uint8_t *data, size_t size)
{
    // Extend a running CRC-32 with the supplied bytes.
    for (size_t i = 0; i < size; ++i)
    {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; ++bit)
        {
            crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320UL : 0UL);
        }
    }

    return crc;
}

FLASHMEM void BACKUP_Audio_path(char *path, size_t size, const char *directory, int id, int channel)
{
    // Build the backup RAW filename for the selected recording and channel.
    snprintf(path, size, "%s/REC_%02d_%c.raw", directory, id, channel == 0 ? 'L' : 'R');
}

FLASHMEM bool BACKUP_Verify_audio(const char *path, uint32_t bytes, uint32_t expected_crc)
{
    // Check a backup audio file against its expected length and CRC-32.
    FsFile file = SD.sdfs.open(path, O_RDONLY);
    if (!file || file.fileSize() != bytes)
    {
        return false;
    }

    // Stream the backup audio through CRC-32 verification without loading it all into RAM.
    uint8_t buffer[VFS_COPY_BYTES];
    uint32_t crc = 0xFFFFFFFFUL;
    for (uint32_t offset = 0; offset < bytes; offset += sizeof(buffer))
    {
        const uint32_t count = bytes - offset < sizeof(buffer) ? bytes - offset : sizeof(buffer);
        if (file.read(buffer, count) != static_cast<int>(count))
        {
            return false;
        }
        crc = BACKUP_Update_crc(crc, buffer, count);
    }

    return !file.getError() && (crc ^ 0xFFFFFFFFUL) == expected_crc;
}

FLASHMEM bool BACKUP_Copy_audio(FsFile &file, const VFS_Recording &entry, int channel, bool restore, uint32_t &crc)
{
    // Copy one channel between Flash packets and SD, calculating its CRC-32.
    uint8_t buffer[VFS_COPY_BYTES], actual[VFS_COPY_BYTES];
    crc = 0xFFFFFFFFUL;
    for (int packet = 0; packet < entry.packets; ++packet)
    {
        SerialFlashFile flash;
        const int id = entry.first_packet + packet * (entry.stereo ? 2 : 1) + channel;
        if (!VFS_Open_packet(id, flash))
        {
            return false;
        }
        for (uint32_t offset = 0; offset < PACKET_DIM; offset += sizeof(buffer))
        {
            if (!VFS_Wait_flash())
            {
                return false;
            }

            // Restore each audio chunk and verify the Flash write before continuing.
            if (restore)
            {
                if (file.read(buffer, sizeof(buffer)) != sizeof(buffer) || flash.write(buffer, sizeof(buffer)) != sizeof(buffer) || !VFS_Wait_flash())
                {
                    return false;
                }
                flash.seek(offset);
                if (flash.read(actual, sizeof(actual)) != sizeof(actual) || memcmp(buffer, actual, sizeof(buffer)) != 0)
                {
                    return false;
                }
            }
            else
            {
                if (flash.read(buffer, sizeof(buffer)) != sizeof(buffer) || file.write(buffer, sizeof(buffer)) != sizeof(buffer))
                {
                    return false;
                }
            }

            crc = BACKUP_Update_crc(crc, buffer, sizeof(buffer));
        }
    }
    crc ^= 0xFFFFFFFFUL;
    return !file.getError();
}

FLASHMEM bool BACKUP_Verify_directory(const char *directory, ArchivingManager::Recording_backup_audio *audio, VFS_Recording *entries, int &capacity, bool discard_invalid_audio, bool *config_error)
{
    // Validate backup metadata, audio files and capacity; optionally discard invalid audio.
    char packet_filename[NAME_PACKET_SIZE];
    char path[64];
    snprintf(path, sizeof(path), "%s/%s", directory, BACKUP_CONFIG);
    File config = SD.open(path);
    if (!config || !Archive.Read_backup_audio(config, audio, entries))
    {
        if (config_error != nullptr)
        {
            *config_error = true;
        }
        return false;
    }

    config.close();

    // Recovery runs before runtime loading: probe physical packets, not the old FRAM addresses.
    capacity = 0;
    bool gap = false;
    for (int packet = 0; packet < VFS_PACKETS_MAX; ++packet)
    {
        if (!SerialFlash.exists(Get_packet_name(packet, packet_filename)))
        {
            gap = true;
            continue;
        }
        SerialFlashFile flash;
        if (gap || !VFS_Open_packet(packet, flash))
        {
            return false;
        }
        ++capacity;
    }

    // Validate every referenced audio file and total the required recording capacity.
    uint32_t required = 0;
    for (int id = 0; id < RECORDINGS; ++id)
    {
        for (int channel = 0; channel < 2; ++channel)
        {
            if (audio[id].bytes[channel] > 0)
            {
                BACKUP_Audio_path(path, sizeof(path), directory, id, channel);
                if (!BACKUP_Verify_audio(path, audio[id].bytes[channel], audio[id].crc32[channel]))
                {
                    if (!discard_invalid_audio)
                    {
                        return false;
                    }

                    // Discard the whole Recording, including both stereo channels; never retry its audio.
                    entries[id] = {};
                    entries[id].consistent = true;
                    audio[id] = {};
                    Serial.print(F("Restore: cleared Recording with missing or invalid audio: "));
                    Serial.println(id);
                    break;
                }
            }
        }
        required += entries[id].packets * (entries[id].stereo ? 2U : 1U);
    }

    return required <= static_cast<uint32_t>(capacity);
}

FLASHMEM bool BACKUP_Export_files(void)
{
    // Write and verify a staged SD backup before publishing it.
    if (!SD.begin(BUILTIN_SDCARD) || Archive.Check_FRAM_archive() != LillaFRAM_2x512::ERROR_0)
    {
        return false;
    }

    if (!SD.exists(BACKUP_ROOT) && !SD.mkdir(BACKUP_ROOT))
    {
        return false;
    }

    // Find the highest existing backup number, including incomplete staged exports.
    uint32_t highest = 0;
    File directory = SD.open(BACKUP_ROOT);
    if (!directory || !directory.isDirectory())
    {
        return false;
    }

    while (true)
    {
        File entry = directory.openNextFile();
        if (!entry)
        {
            break;
        }
        const char *name = entry.name();
        const char *slash = strrchr(name, '/');
        name = slash ? slash + 1 : name;
        const size_t length = strlen(name);
        if (length == 6 || (length == 10 && strcmp(name + 6, ".tmp") == 0))
        {
            uint32_t number = 0;
            bool numeric = true;
            for (int i = 0; i < 6; ++i)
            {
                numeric &= name[i] >= '0' && name[i] <= '9';
                number = number * 10 + (numeric ? name[i] - '0' : 0);
            }
            if (numeric && number > highest)
            {
                highest = number;
            }
        }
        entry.close();
    }
    directory.close();

    if (highest >= 999999)
    {
        return false;
    }

    // Create unique staging and final paths for the next numbered backup.
    char temporary[40], destination[40], path[64];
    snprintf(temporary, sizeof(temporary), "%s/%06lu.tmp", BACKUP_ROOT, static_cast<unsigned long>(highest + 1));
    snprintf(destination, sizeof(destination), "%s/%06lu", BACKUP_ROOT, static_cast<unsigned long>(highest + 1));

    if (SD.exists(temporary) || SD.exists(destination) || !SD.mkdir(temporary))
    {
        return false;
    }
    ArchivingManager::Recording_backup_audio audio[RECORDINGS]{};
    VFS_Recording entries[RECORDINGS]{};

    // Validate stored recording metadata and export each allocated audio channel.
    for (int id = 0; id < RECORDINGS; ++id)
    {
        const VFS_Recording runtime = Recording[id];
        const byte result = Archive.Read_DS_Recording(id);
        entries[id] = Recording[id];
        Recording[id] = runtime;
        if (result != LillaFRAM_2x512::ERROR_0 || !entries[id].consistent || !VFS_Valid_span(entries[id]))
        {
            return false;
        }
        const auto &entry = entries[id];
        if (entry.packets == 0)
        {
            continue;
        }
        for (int earlier = 0; earlier < id; ++earlier)
        {
            const auto &other = entries[earlier];
            if (other.packets > 0 && entry.first_packet < other.first_packet + other.packets * (other.stereo ? 2 : 1) && other.first_packet < entry.first_packet + entry.packets * (entry.stereo ? 2 : 1))
            {
                return false;
            }
        }
        for (int channel = 0; channel < (entry.stereo ? 2 : 1); ++channel)
        {
            BACKUP_Audio_path(path, sizeof(path), temporary, id, channel);
            FsFile file = SD.sdfs.open(path, O_WRONLY | O_CREAT | O_EXCL);
            if (!file)
            {
                return false;
            }
            audio[id].bytes[channel] = static_cast<uint32_t>(entry.packets) * PACKET_DIM;
            const bool written = BACKUP_Copy_audio(file, entry, channel, false, audio[id].crc32[channel]) && file.sync();
            const bool closed = file.close();
            if (!written || !closed)
            {
                return false;
            }
        }
    }

    // Written last: an interrupted audio export never acquires a complete configuration file.
    snprintf(path, sizeof(path), "%s/%s", temporary, BACKUP_CONFIG);
    File config = SD.open(path, FILE_WRITE);
    const bool saved = config && Archive.Save_FRAM_backup(config, audio);
    config.close();
    int capacity = 0;

    // Publish the staged directory only after the configuration and audio verify successfully.
    if (!saved || !BACKUP_Verify_directory(temporary, audio, entries, capacity) || !SD.rename(temporary, destination))
    {
        return false;
    }

    Serial.print(F("Complete backup saved: "));
    Serial.println(destination);

    return true;
}

FLASHMEM bool BACKUP_Export(void)
{
    // Export with audio suspended and allow audio to resume even when the SD export fails.
    VFS_Audio_guard guard;
    const bool saved = BACKUP_Export_files();
    guard.Complete(); // An SD export failure has not changed the live archive.
    return saved;
}

FLASHMEM bool BACKUP_Restore_files(bool &changed, bool &config_error)
{
    // Restore verified backup files and report changes or configuration errors.
    if (!SD.begin(BUILTIN_SDCARD))
    {
        config_error = true;
        return false;
    }

    if (!VFS_Wait_flash())
    {
        return false;
    }

    // Read backup metadata and determine the available physical recording capacity.
    ArchivingManager::Recording_backup_audio audio[RECORDINGS]{};
    VFS_Recording entries[RECORDINGS]{};
    int capacity = 0;

    if (!BACKUP_Verify_directory(RESTORE_ROOT, audio, entries, capacity, true, &config_error))
    {
        return false;
    }

    // Reopen and verify configuration before modifying the persistent archive.
    char path[64];
    snprintf(path, sizeof(path), "%s/%s", RESTORE_ROOT, BACKUP_CONFIG);
    File config = SD.open(path);

    if (!config || !Archive.Verify_FRAM_backup(config))
    {
        config_error = true;
        return false;
    }

    // Begin persistent restoration and mark the runtime state as changed.
    changed = true; // Even a torn state-marker write requires recovery rather than resuming playback.
    if (!Archive.Restore_FRAM_backup(config, false))
    {
        return false;
    }

    // Replace runtime packet boundaries with the verified physical capacity.
    config.close();
    DS_First_packet = 0;
    DS_VFS_packets = capacity;
    DS_Last_packet = capacity - 1;
    VFS_packets = capacity;

    // Existing RAW library files are untouched; only the VFS packet area is replaced.
    for (int packet = 0; packet < capacity; ++packet)
    {
        if (!VFS_Erase_packet(packet))
        {
            return false;
        }
    }

    // Restore recordings into contiguous packets and verify each audio channel.
    int destination = 0;
    for (int id = 0; id < RECORDINGS; ++id)
    {
        auto &entry = entries[id];
        entry.first_packet = entry.packets > 0 ? destination : 0;
        for (int channel = 0; channel < (entry.stereo ? 2 : 1) && entry.packets > 0; ++channel)
        {
            BACKUP_Audio_path(path, sizeof(path), RESTORE_ROOT, id, channel);
            FsFile file = SD.sdfs.open(path, O_RDONLY);
            uint32_t crc = 0;
            if (!file || file.fileSize() != audio[id].bytes[channel] || !BACKUP_Copy_audio(file, entry, channel, true, crc) || crc != audio[id].crc32[channel])
            {
                return false;
            }
        }
        Recording[id] = entry;
        if (!VFS_Save_recording_verified(id))
        {
            return false;
        }
        destination += entry.packets * (entry.stereo ? 2 : 1);
    }

    // Mark the archive ready only after all recording metadata and audio are restored.
    return Archive.Set_FRAM_archive_state(ArchivingManager::ARCHIVE_READY) == LillaFRAM_2x512::ERROR_0;
}

FLASHMEM bool BACKUP_Restore(bool *config_error)
{
    // Restore an SD backup and optionally distinguish configuration errors from other failures.
    VFS_Audio_guard guard;
    bool changed = false;
    bool invalid_config = false;
    const bool restored = BACKUP_Restore_files(changed, invalid_config);
    if (config_error != nullptr)
    {
        *config_error = invalid_config;
    }

    if (restored || !changed)
    {
        guard.Complete();
    }
    return restored;
}

// End complete SD backups.

FLASHMEM int Get_next_raw_file_in_flash(int file)
{
    // Find the next available RAW audio source after the supplied file ID.
    int selected = -1;
    for (int candidate = 0; candidate < FIRST_LIVE_SAMPLING_FILE; ++candidate)
    {
        if ((candidate == 0 && FlashFileRegisterParser::Zero_from_firmware()) || Get_samples_in_raw_file(candidate) == 0)
        {
            continue;
        }
        if ((file < 0 || SdSoundSource::Is_sd(file) || Compare_audio_file_names(candidate, file) > 0) && (selected < 0 || Compare_audio_file_names(candidate, selected) < 0))
        {
            selected = candidate;
        }
    }

    return selected < 0 ? file : selected;
}

FLASHMEM int Get_previous_raw_file_in_flash(int file)
{
    // Find the previous available RAW audio source before the supplied file ID.
    int selected = -1;
    for (int candidate = 0; candidate < FIRST_LIVE_SAMPLING_FILE; ++candidate)
    {
        if ((candidate == 0 && FlashFileRegisterParser::Zero_from_firmware()) || Get_samples_in_raw_file(candidate) == 0)
        {
            continue;
        }
        if (Compare_audio_file_names(candidate, file) < 0 && (selected < 0 || Compare_audio_file_names(candidate, selected) > 0))
        {
            selected = candidate;
        }
    }

    return selected < 0 ? file : selected;
}

int Get_samples_in_raw_file(int file_id)
{
    // Resolve the sample count from the SD source, Flash file or sampler source represented by the file identifier.
    if (SdSoundSource::Is_sd(file_id))
    {
        return SdSoundSource::Samples(file_id);
    }
    if (file_id < FIRST_RECORDING_FILE)
        return Info.Raw_file_samples(file_id);

    else if (file_id < FIRST_LIVE_SAMPLING_FILE)
    {
        int recording = (file_id - FIRST_RECORDING_FILE) / 2;
        bool file_L_flag = ((file_id - FIRST_RECORDING_FILE) % 2 == 0);
        if (!Recording[recording].stereo && !file_L_flag)
            return 0;
        else
            return Info.DS_recording_samples(recording); // DS_recording_samples(int first_packet, int packets)
    }

    else
        return 0;
}

FLASHMEM void Print_flash_file_list(void)
{
    // Print Flash filenames, file sizes and storage totals to Serial.
    uint32_t filesize = 0;
    int occupation = 0;
    Serial.println(F("All Files on SPI Flash chip:")); // Questo puo' esser fatto solo per i "Serial.print" che contengono stringhe di testo COSTANTI e non per i "Serial.print" che contengono variabili.
    SerialFlash.opendir();
    while (1)
    {
        char filename[64];

        // SerialFlash.readdir compila
        // - filename
        // - sizeof(filename)
        // - filesize
        // e restituisce "true" se il file esiste
        if (SerialFlash.readdir(filename, sizeof(filename), filesize))
        {
            occupation += filesize;
            Serial.print(F("filename:"));
            Serial.print(filename);
            Serial.print(F("  filesize:"));
            Serial.print(filesize);
            Serial.print(F(" bytes"));
            Serial.println();
        }
        else
            break; // no more files
    }

    Serial.println(F("---------------"));
    Serial.print(F("Total space occupied (kB): "));
    Serial.println(occupation >> 10);
    Serial.print(F("Total space free (kB): "));
    Serial.println((Get_flash_size() - occupation) >> 10);
    Serial.println(F("---------------"));
}

FLASHMEM int Get_raw_files(void)
{
    // Count stored RAW files in the ordinary audio-file ID range.
    char audio_filename[NAME_FILE_SIZE];
    int value = 0;
    for (auto i = 0; i < FIRST_RECORDING_FILE; ++i)
    {
        if (FileNameRegistry::Assigned(i) && SerialFlash.exists(Get_file_name(i, audio_filename)))
        {
            ++value;
        }
    }

    return value; // nessun file .RAW
}

FLASHMEM int Get_raw_files_volume(void)
{
    // Sum the sizes of stored ordinary RAW files, in bytes.
    char audio_filename[NAME_FILE_SIZE];
    unsigned long value = 0;
    for (auto i = 0; i < FIRST_RECORDING_FILE; ++i)
    {
        if (FileNameRegistry::Assigned(i) && SerialFlash.exists(Get_file_name(i, audio_filename)))
        {
            SerialFlashFile raw_file = SerialFlash.open(Get_file_name(i, audio_filename));
            value += raw_file.size();
            raw_file.close();
        }
    }

    return value;
}

// ***************************************************************************************************************
// **********************************                   NOCLICK                 **********************************
// ***************************************************************************************************************

uint16_t S_Calc_Noclick_max(bool use_Wavetable)
{
    // Return the maximum click-suppression setting for the current source type.
    if (use_Wavetable)
    {
        return 42;
    }
    else
    {
        return NOCLICK_DIM;
    }
}

// ***************************************************************************************************************
// **********************************               FACTORY SETUP               **********************************
// ***************************************************************************************************************
FLASHMEM int Startup_audio_folder(const char *path)
{
    // Missing cards or folders are optional inputs; an unreadable present folder is an error.
    if (!SdStorage::Begin())
    {
        return SD.mediaPresent() ? -1 : 0;
    }
    if (!SD.exists(path))
    {
        return 0;
    }
    File directory = SD.open(path);
    if (!directory || !directory.isDirectory())
    {
        return -1;
    }

    // Ignore subdirectories and non-audio files when deciding whether preparation is needed.
    while (File entry = directory.openNextFile())
    {
        const char *extension = strrchr(entry.name(), '.');
        if (!entry.isDirectory() && extension != nullptr && (strcasecmp(extension, ".raw") == 0 || strcasecmp(extension, ".wav") == 0 || strcasecmp(extension, ".aif") == 0 || strcasecmp(extension, ".aiff") == 0 || strcasecmp(extension, ".mp3") == 0))
        {
            return 1;
        }
    }
    return SD.mediaPresent() ? 0 : -1;
}

FLASHMEM bool Startup_erase_flash(void)
{
    // Establish an erased Flash filesystem even when no SD upload library is supplied.
    Show_popup_text("INITIALIZING FLASH", ILI9341_WHITE, ILI9341_RED);
    unsigned char id[3];
    SerialFlash.readID(id);
    const uint32_t timeout = static_cast<uint32_t>(Get_flash_size() / SET_eraseBytesPerSecond(id) * 2000.0f) + 10000u;
    const uint32_t started = millis();
    SerialFlash.eraseAll();
    while (!SerialFlash.ready())
    {
        if (static_cast<uint32_t>(millis() - started) >= timeout)
        {
            return false;
        }
        delay(1);
    }
    return true;
}

FLASHMEM bool Startup_initial_step(InitialSetup::State &state)
{
    // Persist transitions before starting the next phase; a failed write retains the old checkpoint.
    const auto advance = [&](InitialSetup::Phase phase)
    {
        state.phase = phase;
        return InitialSetup::Save(state);
    };
    if (state.phase != InitialSetup::InitializeFram && state.phase != InitialSetup::Complete && Archive.Check_FRAM_archive() != LillaFRAM_2x512::ERROR_0)
    {
        return false;
    }

    // Only the first phase clears FRAM; later retries preserve the completed factory configuration.
    switch (state.phase)
    {
    case InitialSetup::InitializeFram:
        Show_popup_text("INITIALIZING FRAM", ILI9341_WHITE, ILI9341_RED);
        if (!InitialSetup::Save(state) || !Factory_setup_FRAM(true, true))
        {
            return false;
        }
        return advance(InitialSetup::PrepareFlash);
    case InitialSetup::PrepareFlash:
    {
        const int audio = Startup_audio_folder("/UPLOAD_AUDIO_FILES");
        if (audio < 0)
        {
            return false;
        }
        if (audio > 0)
        {
            return advance(InitialSetup::ImportFlash);
        }
        return Startup_erase_flash() && advance(InitialSetup::ChooseVfs);
    }
    case InitialSetup::ImportFlash:
    {
        bool changed = false;
        return SET_Copy_audio_files_from_SD_to_Flash(changed, false) && advance(InitialSetup::ChooseVfs);
    }
    case InitialSetup::ChooseVfs:
        File_scanner.Read_all_file_data();
        state.packets = VFS_Select_packets();
        return advance(InitialSetup::CreateVfs);
    case InitialSetup::CreateVfs:
        Show_popup_text("CREATING RECORDING SPACE", ILI9341_WHITE, ILI9341_RED);
        return VFS_Create_packets(state.packets) && advance(InitialSetup::PrepareSd);
    case InitialSetup::PrepareSd:
    {
        const int audio = Startup_audio_folder("/AUDIO_FILES");
        if (audio < 0)
        {
            return false;
        }
        return advance(audio > 0 ? InitialSetup::ConvertSd : InitialSetup::Complete);
    }
    case InitialSetup::ConvertSd:
    {
        if (!SdStorage::Begin() || !SD.exists("/AUDIO_FILES"))
        {
            return false;
        }
        DisplaySetup::SETUP_show_read_progress(nullptr);
        const auto report = UserAudioImport::Run(SET_WAV_raw_data, SET_AIFF_raw_data, DisplaySetup::SETUP_show_read_progress);
        return report.errors == 0 && report.index_ready && advance(InitialSetup::Complete);
    }
    case InitialSetup::Complete:
        return true;
    }
    return false;
}

FLASHMEM void Startup_initial_setup(void)
{
    // A recognized archive follows normal startup; a new one runs or resumes its persisted setup.
    bool announced = false;
    while (true)
    {
        InitialSetup::State state;
        const bool readable = InitialSetup::Read(state);
        if (readable && state.phase == InitialSetup::Complete)
        {
            return;
        }

        // Show the normal cover before first-start work, then allow time to read the setup notice.
        if (readable && !announced)
        {
            verified_flash_memory_MB = Get_flash_size() / 1048576;
            Display_Startup.Lilla_cover_slow();
            Startup_initial_cover_shown = true;
            Display_Startup.Initial_setup();
            delay(2000);
            announced = true;
        }

        // Continue from the saved phase without repeating the introduction on retry.
        if (readable && Startup_initial_step(state))
        {
            continue;
        }

        // Keep the controls available for retry instead of entering the fatal VFS error handler.
        Serial.print(F("Initial setup failed at phase "));
        Serial.println(static_cast<int>(state.phase));
        Show_popup_text(readable ? "SETUP FAILED" : "FRAM READ FAILED", "SELECT TO RETRY", ILI9341_WHITE, ILI9341_RED);
        Clear_UI_events();
        while (!Read_pushbutton(EN_PB_Select))
        {
            Shifters_manager.Update();
            delay(10);
        }
        Clear_UI_events();
    }
}

FLASHMEM bool Factory_setup_FRAM(bool first_startup, bool preserve_setup)
{
    // Prepare empty persistent records before writing the only initial patch and Sound.
    if (Archive.Factory_reset_FRAM(false, first_startup, preserve_setup) != LillaFRAM_2x512::ERROR_0)
    {
        return false;
    }

    // Clear the runtime patch and Sound arrays before defining Patch 0.
    P_Delete_all_Patches_and_Sounds();

    // Assign the built-in source to the first instrument across the full keyboard.
    Patch[0].used = true;
    Patch[0].instruments = 1; // number of instruments in the patch_id
    Patch[0].Instrument[0].used = 1;
    Patch[0].Instrument[0].sound_id = 0;
    Patch[0].Instrument[0].root_key = 60;
    Patch[0].Instrument[0].from_note = 0;
    Patch[0].Instrument[0].to_note = 127;
    Patch[0].Instrument[0].precedence = 0;
    Patch[0].Instrument[0].lock = 0;

    // Initialize the factory instrument filter parameters.
    Patch[0].Instrument[0].Filter.use = 0;            // yes/no
    Patch[0].Instrument[0].Filter.type = 1;           // lowpass, highpass, bandpass, notch
    Patch[0].Instrument[0].Filter.pivot = 20;         // 0 --> 100 filter frequency/note frequency
    Patch[0].Instrument[0].Filter.resonance = 7;      // 0 --> 40
    Patch[0].Instrument[0].Filter.modulation = 3;     // 0 --> 4 bit 1,2,3:modulation
    Patch[0].Instrument[0].Filter.index = 20;         // 1 --> 20 modulation_index
    Patch[0].Instrument[0].Filter.frequency_time = 5; // 0 --> 20

    // Persist the initial patch and select it as the active configuration.
    Patch_id = 0;
    if (Archive.Save_Patch(Patch_id) != LillaFRAM_2x512::ERROR_0)
    {
        return false;
    }

    Serial.println(F("Patch[0] Saved"));

    // Mirror the empty recording records already written by the archive reset.
    for (auto &entry : Recording)
    {
        entry = {};
        entry.consistent = true;
    }

    // Define Sound 0 using the local 0.raw source and the factory playback settings.
    Sound[0].used = true;
    Sound[0].file = 0;
    Sound[0].mode = 0;
    Sound[0].pitch = 0;
    Sound[0].A = 0;
    Sound[0].B = 40000;
    Sound[0].Noclick = 0;
    Sound[0].slide = 0;
    Sound[0].pan = 0;
    Sound[0].data = 0; // bit4-3-2-1: midi_channel bit0: Attack ramp ("0" Slow, "1" Fast)
    Sound[0].attack = 0;
    Sound[0].decay = 50;
    Sound[0].sustain = 50;
    Sound[0].release = 10;
    Sound[0].gain = 12; // 20 means gain = 1.0
    Serial.println(F("Saving Sound[0]"));
    Sound_id = 0;
    if (Archive.Save_Sound(Sound_id) != LillaFRAM_2x512::ERROR_0)
    {
        return false;
    }

    // Store the initial octave label with the other factory system settings.
    if (Archive.Save_first_octave(-2) != LillaFRAM_2x512::ERROR_0)
    {
        return false;
    }

    // Set the delay defaults belonging to Patch 0.
    Delay_data.samples = 24;                  // 35 ms.
    Delay_data.samples_LR = 0;                // value L/R ; -10 --> 10
    Delay_data.instrument_route = 0b00000000; // all Instruments are NOT routed to Delay
    Delay_data.modulation_source = 0;         // 0: none 1:LFO(sinus) 2:input_1
    Delay_data.modulation_depth = 30;         // 0 --> 40 modulation depth
    Delay_data.modulation_frequency = 12;     // 0 --> 40 only for waveform
    Delay_data.modulation_phase_LR = 0;       // 0 --> 359 only for waveform
    Delay_data.loop_gain = 65;
    Delay_data.compressor = false;
    Delay_data.compressor_threshold = -6;
    Delay_data.lpf_cutoff = LPF_MAX;
    if (Archive.Save_Delay(0, Delay_data) != LillaFRAM_2x512::ERROR_0)
    {
        return false;
    }

    // Ordinary resets also update the SD patch copy and clear existing recording packets.
    if (!first_startup)
    {
        Archive.Copy_Patch_from_RAM_to_SD(Patch_id);
        VFS_Erase_all_packets();
    }

    // Mark the archive ready only after the factory configuration is complete.
    return Archive.Set_FRAM_archive_state(ArchivingManager::ARCHIVE_READY) == LillaFRAM_2x512::ERROR_0;
}

FLASHMEM void Print_Patch(int patch_id)
{
    // Print the selected patch's metadata to Serial.
    Serial.print("Patch:");
    Serial.print(patch_id);
    if (true)
    {
        Serial.print(" used:");
        Serial.print(Patch[patch_id].used);
        Serial.print(" instruments:");
        Serial.println(Patch[patch_id].instruments);
        for (auto instrument_id = 0; instrument_id < INSTRUMENTS; ++instrument_id)
        {
            if (!Patch[patch_id].Instrument[instrument_id].used)
            {
                Serial.print("* ");
                Serial.println(instrument_id);
            }
            else
            {
                Serial.print("* ");
                Serial.print(instrument_id);
                Print_Instrument(patch_id, instrument_id);
                Serial.println();
            }
        }
    }

    Serial.println();
}

FLASHMEM void Print_Instrument(int patch_id, int instrument_id)
{
    // Print one patch instrument's metadata to Serial.
    Serial.print(" sound_id:");
    Serial.print(Get_sound_id(patch_id, instrument_id));
    Serial.print(" file:");
    char audio_filename[NAME_FILE_SIZE];
    Serial.print(Get_file_name(Sound[Get_sound_id(patch_id, instrument_id)].file, audio_filename));
    Serial.print(" root_key:");
    Serial.print(Patch[patch_id].Instrument[instrument_id].root_key);
    Serial.print(" from_note:");
    Serial.print(Patch[patch_id].Instrument[instrument_id].from_note);
    Serial.print(" to_note:");
    Serial.print(Patch[patch_id].Instrument[instrument_id].to_note);
    Serial.print(" precedence:");
    Serial.print(Patch[patch_id].Instrument[instrument_id].precedence);
    Serial.print(" qlpf:");
    Serial.println(Patch[patch_id].Instrument[instrument_id].lock);

    Serial.print("Filter  use:");
    Serial.print(Patch[patch_id].Instrument[instrument_id].Filter.use);
    Serial.print(" type:");
    Serial.print(Patch[patch_id].Instrument[instrument_id].Filter.type);
    Serial.print(" pivot:");
    Serial.print(Patch[patch_id].Instrument[instrument_id].Filter.pivot);
    Serial.print(" resonance:");
    Serial.print(Patch[patch_id].Instrument[instrument_id].Filter.resonance);
    Serial.print(" modulation:");
    Serial.print(Patch[patch_id].Instrument[instrument_id].Filter.modulation);
    Serial.print(" index:");
    Serial.print(Patch[patch_id].Instrument[instrument_id].Filter.index);
    Serial.print(" frequency_time:");
    Serial.println(Patch[patch_id].Instrument[instrument_id].Filter.frequency_time);
}

FLASHMEM void Print_Sound(int sound_id)
{
    // Print the selected Sound's metadata to Serial.
    char audio_filename[NAME_FILE_SIZE];
    Serial.println();
    Serial.print("sound_id:");
    Serial.print(sound_id);
    Serial.print(" used:");
    Serial.println((Sound[sound_id].used ? "yes" : "no"));

    Serial.print("file_id:");
    Serial.print(Sound[sound_id].file);
    Serial.print(" file name: ");
    Serial.print(Get_file_name(Sound[sound_id].file, audio_filename));
    Serial.print(" samples:");

    // xxx.raw file (standard files coming from micro SD)
    if (sound_id < SOUNDS_MAX)
    {
        Serial.print(Get_samples_in_raw_file(Sound[sound_id].file));
    }

    // Rxxx.raw file (Recording)
    else if (sound_id >= SOUNDS_MAX)
    {
        if (Sound[sound_id].file >= FIRST_RECORDING_FILE)
        {
            int recording = ((Sound[sound_id].file - FIRST_RECORDING_FILE) / 2);
            Serial.print(DS_get_samples_in_Recording(recording));
        }
        else
        {
            Serial.print(Get_samples_in_raw_file(Sound[sound_id].file));
        }
    }

    Serial.print(" mode:");
    Serial.print(Sound[sound_id].mode);
    Serial.print(" pitch:");
    Serial.print(Sound[sound_id].pitch);
    Serial.print(" A:");
    Serial.print(Sound[sound_id].A);
    Serial.print(" B:");
    Serial.print(Sound[sound_id].B);
    Serial.print(" Noclick:");
    Serial.print(Sound[sound_id].Noclick);
    Serial.print(" Attack:");
    Serial.print(Sound[sound_id].attack);
    Serial.print(" attack_ramp:");
    Serial.print((Sound[sound_id].data & 1) ? "fast" : "slow"); // bit4-3-2-1: midi_channel bit0: Attack ramp ("0" Slow, "1" Fast)
    Serial.print(" Decay:");
    Serial.print(Sound[sound_id].decay);
    Serial.print(" Sustain:");
    Serial.print(Sound[sound_id].sustain);
    Serial.print(" Release:");
    Serial.print(Sound[sound_id].release);
    Serial.print(" volume:");
    Serial.print(Sound[sound_id].gain);
    Serial.print(" MIDI channel:");
    Serial.println(S_Get_midi_channel_from_Sound(sound_id) + 1);
    Serial.println();
}

FLASHMEM void Print_Lilla_state(void)
{
    // Print the current operating mode to Serial.
    Serial.print("Displayed page is: ");
    switch (Lilla_state)
    {
    case 0:
        Serial.println("Performance");
        break;

    case 1:
        Serial.println("Sound edit");
        break;

    case 2:
        Serial.println("Setup");
        break;

    case 3:
        Serial.println("Midi monitor");
        break;

    case 4:
        Serial.println("Control Change Settings");
        break;

    case 5:
        Serial.println("Delay");
        break;

    case 6:
        Serial.println("Instrument Filter");
        break;

    case 7:
        Serial.println("Direct Sampling");
        break;

    case 8:
        Serial.println("Live Sampling");
        break;

    case 9:
        Serial.println("MIDI Loop");
        break;

    default:
        PRINT_ERROR(F("Switch MISSING! "));
        break;
    }
}

// ***************************************************************************************************************
// **********************************                LIVE_SAMPLING              **********************************
// ***************************************************************************************************************

// Live capture creates ordinary patch/Sound metadata; RAW storage is deferred until Save.
FLASHMEM void LS_Capture_notice(const char *message, const char *second_line)
{
    // Show a centered notice for two seconds and discard pending UI events.
    Show_popup_text(message, second_line, ILI9341_WHITE, ILI9341_RED, 0);
    const uint32_t started = millis();
    while (static_cast<uint32_t>(millis() - started) < 2000u)
    {
        Shifters_manager.Update();
    }

    Clear_UI_events();
}

FLASHMEM bool LS_Capture_confirm(void)
{
    // Ask whether to replace an existing capture; return true if confirmed.
    int choice = 0;

    //                                  "REPLACE CAPTURE?"
    Show_popup_text("REPLACE CAPTURE?", "    NO  YES", ILI9341_WHITE, ILI9341_RED);
    Clear_UI_events();

    // Track the capture-replacement choice until the user confirms it.
    Display_LiveSampler.LS_Display_Confirm_capture_frame(0);
    do
    {
        Shifters_manager.Update();
        if (Read_encoder(EN_PB_Select, choice, 1, 0, 1))
        {
            Display_LiveSampler.LS_Display_Confirm_capture_frame(choice);
        }
    } while (!Read_pushbutton(EN_PB_Select));

    Clear_UI_events();
    return choice == 1;
}

FLASHMEM bool LS_Capture_root(uint8_t &root)
{
    // Learn the capture root note from a key press; return false if cancelled.
    LS_refresh_LS_page();
    Show_popup_text("PRESS A KEY TO INSERT ROOT KEY", "CANCEL", ILI9341_WHITE, ILI9341_RED);
    Confirm_frame_on_RED(Centered_element_left(6 * 6), Centered_element_top(display_coordinate_y(2)) + 20, 6, true);

    // Clear stale input and begin MIDI root-note learning.
    Clear_UI_events();

    AudioNoInterrupts();
    Capture_learn_note = -1;
    Capture_learn_key = true;
    AudioInterrupts();

    int note = -1;
    while (note < 0)
    {
        Shifters_manager.Update();
        if (Read_pushbutton(EN_PB_Select))
        {
            Capture_learn_key = false;
            Clear_UI_events();
            return false;
        }

        AudioNoInterrupts();
        note = Capture_learn_note;
        Capture_learn_note = -1;
        AudioInterrupts();
    }

    Capture_learn_key = false;
    root = note;
    Clear_UI_events();
    return true;
}

FLASHMEM bool LS_Capture_drain(void)
{
    // Stop MIDI input and wait up to 100 ms for players to stop; leave MIDI stopped on success.
    Midi_reader.Stop();

    // Stop MIDI input and request all players to release their audio sources.
    AudioNoInterrupts();
    Players_Manager.Stop_all_players();
    AudioInterrupts();

    const uint32_t started = millis();
    bool playing;

    // Wait for playing voices to drain within the capture timeout.
    do
    {
        playing = false;

        AudioNoInterrupts();
        for (int i = 0; i < PLAYERS; ++i)
        {
            playing |= Player[i].isPlaying();
        }
        AudioInterrupts();
    } while (playing && static_cast<uint32_t>(millis() - started) < 100u);

    if (playing)
    {
        Midi_reader.Start();
    }
    return !playing;
}

FLASHMEM bool LS_Capture_referenced(int file, int except_sound)
{
    // Check current Sounds and saved snapshots for file references, excluding only the specified current Sound.
    for (int id = 0; id < SOUNDS_MAX; ++id)
    {
        if ((id != except_sound && Sound[id].used && Sound[id].file == file) || (S_Sound_cache_P[id].used && S_Sound_cache_P[id].file == file))
        {
            return true;
        }
    }

    return false;
}

FLASHMEM void LS_Capture_collect(void)
{
    // Snapshots protect Discard; retiring players retain their cache until their release ends.
    AudioNoInterrupts();
    for (auto &source : Capture_sources)
    {
        if (source.audio.psram_ptr != nullptr && !LS_Capture_referenced(source.audio.file_id))
        {
            const int file = source.audio.file_id;
            source = {};
            PatchCache_Manager.Invalidate_file(file);
        }
    }

    PatchCache_Manager.Release_unreferenced_caches(Players_Manager.Get_cache_reference_mask());
    AudioInterrupts();
}

FLASHMEM void LS_Capture_sound(int selected)
{
    // Capture the selected live loop into PSRAM and assign it to the target instrument or stereo pair.
    char audio_filename[NAME_FILE_SIZE];

    AudioNoInterrupts();
    const bool empty = LS_state == EMPTY || (LiveSampler.first_write_flag && LiveSampler.Q_sample < 0);
    AudioInterrupts();

    // Reject capture when the live buffer contains no recorded audio.
    if (empty)
    {
        Display_LiveSampler.Update_no_recorded_audio(true);
        return;
    }

    if (LS_state == REC || LiveSampler.Is_writing() || LS_state != PLAYONLY || LS_mode < LOOP_FWD)
    {
        LS_Capture_notice("STOP REC AND SELECT LOOP MODE");
        LS_refresh_LS_page();
        return;
    }
    const uint32_t samples = LS_XY_delta + 1;
    if (samples == 0 || samples > PATCH_CACHE_ARRAY_SAMPLES || LS_buffer_dim <= 0)
    {
        LS_Capture_notice("LOOP TOO LONG FOR CACHE");
        LS_refresh_LS_page();
        return;
    }
    const bool creating = Capture_target < 0 || Capture_target != Patch_id_old || !Patch[Capture_target].used;
    const int target = creating ? S_Get_Patch_id_free() : Capture_target;

    // Require a valid capture target and saved source patch before creating a new patch.
    if (target < 0 || (creating && !P_Verify_is_Patch_original(Patch_id_old)))
    {
        LS_Capture_notice(target < 0 ? "NO FREE PATCH" : "OPEN PERFORMANCE", target < 0 ? "" : "AND SAVE THE PREVIOUS PATCH");
        LS_refresh_LS_page();
        return;
    }

    // Resolve the destination instrument and any existing stereo partner.
    int first = selected;
    int second = -1;
    const int partner = creating ? -1 : Capture_pair[selected];

    if (LS_stereo)
    {
        if (partner >= 0 && Patch[target].Instrument[partner].used && Patch[target].Instrument[selected].used)
        {
            first = selected < partner ? selected : partner;
            second = selected < partner ? partner : selected;
        }
        else if (selected + 1 < INSTRUMENTS && (creating || !Patch[target].Instrument[selected + 1].used))
        {
            second = selected + 1;
        }
    }

    // Confirm replacement before overwriting an occupied capture destination.
    if (!creating && Patch[target].Instrument[selected].used && !LS_Capture_confirm())
    {
        LS_refresh_LS_page();
        return;
    }

    uint8_t root = 60;

    // Learn the root note and drain playback before copying live audio.
    if (!LS_Capture_root(root) || !LS_Capture_drain())
    {
        LS_refresh_LS_page();
        return;
    }

    // Collect unused captures and prepare per-channel destination resources.
    LS_Capture_collect();
    const int channels = second < 0 ? 1 : 2;
    int sounds[2] = {-1, -1};
    int slots[2] = {-1, -1};
    int files[2] = {-1, -1};
    int16_t *destinations[2] = {};

    // Find reusable Sound, capture and file slots for each requested channel.
    for (int channel = 0; channel < channels; ++channel)
    {
        const int instrument = channel == 0 ? first : second;

        if (!creating && Patch[target].Instrument[instrument].used)
        {
            sounds[channel] = Patch[target].Instrument[instrument].sound_id;
        }
        else
        {
            for (int id = 0; id < SOUNDS_MAX; ++id)
            {
                if (!Sound[id].used && id != sounds[0])
                {
                    sounds[channel] = id;
                    break;
                }
            }
        }

        for (int slot = 0; slot < CAPTURE_SOURCES; ++slot)
        {
            const auto &source = Capture_sources[slot];
            const bool reusable = !source.written && !LS_Capture_referenced(source.audio.file_id, sounds[channel]);
            if (slot != slots[0] && (source.audio.psram_ptr == nullptr || reusable))
            {
                slots[channel] = slot;
                break;
            }
        }

        if (slots[channel] >= 0 && Capture_sources[slots[channel]].audio.psram_ptr != nullptr)
        {
            files[channel] = Capture_sources[slots[channel]].audio.file_id;
        }
        else
        {
            for (int file = 1; file < FIRST_RECORDING_FILE; ++file)
            {
                if (file != files[0] && FileNameRegistry::Numeric_available(file) && Capture_find(file) == nullptr && !SerialFlash.exists(Get_file_name(file, audio_filename)))
                {
                    files[channel] = file;
                    break;
                }
            }
        }

        // Abort before copying if any destination resource is unavailable.
        if (sounds[channel] < 0 || slots[channel] < 0 || files[channel] < 0)
        {
            Midi_reader.Start();
            LS_Capture_notice("NO FREE SOUND / CACHE / FILE");
            LS_refresh_LS_page();
            return;
        }
    }

    // Allocate destination PSRAM before modifying the target patch.
    for (int channel = 0; channel < channels; ++channel)
    {
        destinations[channel] = PatchCache_Manager.Reserve_capture(slots[channel], files[channel], samples);

        if (destinations[channel] == nullptr)
        {
            Midi_reader.Start();
            LS_Capture_notice("CAPTURE CACHE UNAVAILABLE");
            LS_refresh_LS_page();
            return;
        }
    }

    // Initialize a new target patch while preserving the original return destination.
    if (creating)
    {
        Capture_return_patch = Patch_id_old;
        Capture_target = target;
        Capture_new_patch = target;
        Capture_patch_delay = Delay_data;
        Patch_cache_P = Patch[target];
        S_Copy_all_Sound_to_Sound_cache_P();
        Patch[target] = {};
        for (auto &pair : Capture_pair)
        {
            pair = -1;
        }
    }

    // Normalize the live start point into the circular recording buffer.
    int position = LS_X_sample % LS_buffer_dim;
    if (position < 0)
    {
        position += LS_buffer_dim;
    }

    // Copy the selected live window and initialize each destination instrument.
    for (int channel = 0; channel < channels; ++channel)
    {
        const int instrument_id = channel == 0 ? first : second;
        int16_t *destination = destinations[channel];

        for (uint32_t i = 0; i < samples; ++i)
        {
            const int index = (position + i) % LS_buffer_dim;
            destination[i] = !LS_stereo ? LS_buffer_mono_ptr[index] : (second < 0 ? static_cast<int16_t>((static_cast<int32_t>(LS_buffer_L_ptr[index]) + LS_buffer_R_ptr[index]) / 2) : (channel == 0 ? LS_buffer_L_ptr[index] : LS_buffer_R_ptr[index]));
        }

        // Publish the captured source and bind it to the destination Sound and instrument.
        Capture_sources[slots[channel]] = {{static_cast<int16_t>(files[channel]), Psram, destination, samples, static_cast<int8_t>(slots[channel])}, false};
        auto &instrument = Patch[target].Instrument[instrument_id];
        instrument = {};
        instrument.used = true;
        instrument.sound_id = sounds[channel];
        instrument.from_note = instrument.root_key = instrument.to_note = root;
        instrument.Filter = Patch[PATCHES_MAX].Instrument[0].Filter;
        auto &sound = Sound[sounds[channel]];
        sound = Sound[SOUNDS_MAX + channel];
        sound.used = true;
        sound.file = files[channel];
        sound.A = 0;
        sound.B = samples - 1;
        sound.Noclick = LS_mode == LOOP_FWD ? 128 : 0;
        sound.pan = second < 0 ? 0 : (channel == 0 ? -16 : 16);
        const int previous_partner = Capture_pair[instrument_id];

        if (previous_partner >= 0)
        {
            Capture_pair[previous_partner] = -1;
        }

        Capture_pair[instrument_id] = -1;
    }

    // Record the stereo partnership for the captured instrument pair.
    if (second >= 0)
    {
        Capture_pair[first] = second;
        Capture_pair[second] = first;
    }

    Patch[target].used = true;
    Patch[target].instruments = 0;

    for (const auto &instrument : Patch[target].Instrument)
    {
        Patch[target].instruments += instrument.used;
    }

    // Select the completed capture target and resume MIDI input.
    Patch_id_old = target;
    P_Update_Patches_number();
    Midi_reader.Start();

    LS_refresh_LS_page();
}

FLASHMEM bool LS_Capture_write(CaptureSource &source)
{
    // Write and verify one capture as a RAW file in Flash; return false on failure.
    char audio_filename[NAME_FILE_SIZE];
    if (source.written)
    {
        return true; // A retry after another channel failed must not allocate again.
    }

    // Persist the capture filename binding before creating its Flash file.
    if (!FileNameRegistry::Bind_numeric(source.audio.file_id) || !FileNameRegistry::Save())
    {
        return false;
    }

    const char *name = Get_file_name(source.audio.file_id, audio_filename);
    const uint32_t bytes = source.audio.samples * sizeof(int16_t);

    if (SerialFlash.exists(name) || !SerialFlash.create(name, bytes))
    {
        return false;
    }

    // Open the destination and prepare to copy the captured PSRAM samples.
    SerialFlashFile file = SerialFlash.open(name);
    bool complete = static_cast<bool>(file);
    const auto *data = reinterpret_cast<const uint8_t *>(source.audio.psram_ptr);

    // Write the captured audio to Flash in bounded chunks.
    for (uint32_t offset = 0; complete && offset < bytes; offset += 256u)
    {
        const uint32_t count = bytes - offset < 256u ? bytes - offset : 256u;
        complete = file.write(data + offset, count) == count;
        Shifters_manager.Update();
    }

    // Rewind the completed file and prepare the read-back verification buffer.
    SerialFlash.wait();
    file.seek(0);
    uint8_t verify[256];

    // Verify every written audio chunk against the original captured samples.
    for (uint32_t offset = 0; complete && offset < bytes; offset += sizeof(verify))
    {
        const uint32_t count = bytes - offset < sizeof(verify) ? bytes - offset : sizeof(verify);
        complete = file.read(verify, count) == count && memcmp(verify, data + offset, count) == 0;
    }

    file.close();

    // Hide incomplete capture files so later playback cannot open partial audio.
    if (!complete)
    {
        SerialFlash.remove(name); // Hide incomplete data; SerialFlash cannot reclaim its allocation.
        return false;
    }

    source.written = true;
    return true;
}

FLASHMEM bool LS_Capture_materialize(void)
{
    // Write pending captures referenced by used Sounds to RAW files before saving the patch.
    bool needed = false;

    // Find unwritten captures still referenced by used Sounds.
    for (int id = 0; id < SOUNDS_MAX; ++id)
    {
        needed |= Sound[id].used && Capture_pending(Sound[id].file);
    }

    if (!needed)
    {
        return true;
    }

    // Drain players before materializing pending captures in Flash.
    if (!LS_Capture_drain())
    {
        LS_Capture_notice("SAVE BUSY - TRY AGAIN");
        return false;
    }

    Show_popup_text("SAVING RAW FILES...", ILI9341_WHITE, ILI9341_RED, 0);
    const uint32_t popup_started = millis();

    // Write every required capture and stop at the first failure.
    bool complete = true;
    for (int id = 0; complete && id < SOUNDS_MAX; ++id)
    {
        auto *source = Sound[id].used ? Capture_find(Sound[id].file) : nullptr;
        if (source != nullptr)
        {
            complete = LS_Capture_write(*source);
        }
    }

    File_scanner.Read_all_file_data();

    // Keep the save notice visible long enough to be read.
    while (static_cast<uint32_t>(millis() - popup_started) < 2000u)
    {
        Shifters_manager.Update();
    }

    Midi_reader.Start();

    Clear_UI_events();
    if (!complete)
    {
        LS_Capture_notice("RAW SAVE FAILED - RETRY");
    }
    return complete;
}

FLASHMEM void LS_Capture_finish_save(void)
{
    // Clear successfully saved capture sources and release caches no longer needed after saving.
    AudioNoInterrupts();
    for (auto &source : Capture_sources)
    {
        if (source.written)
        {
            source = {}; // Its ordinary cache remains valid and may now be reclaimed normally.
        }
    }

    PatchCache_Manager.Set_required_files(Preset);
    AudioInterrupts();
}

void LS_refresh_LS_page(void)
{
    // Discard notices from the previous page before entering Live Sampler.

    AudioNoInterrupts();
    AudioPlayer::Take_live_unrecorded_notice();
    AudioInterrupts();

    Lilla_state = LIVE_SAMPLING;

    Display_LiveSampler.Page();

    // restore LEDs
    Performance_led_set.Restore_all_LED();

    LS_update_menu_elements();
    Display_LiveSampler.Menu();

    // Update unlocked playback boundaries before redrawing the live waveform.
    if (!LS_XY_lock)
    {
        LS_update_both_X_Y_samples();
    }
    else // altrimenti e' gia' stato calcolato
    {
        LS_update_Q_sample(); // Usato da LS_wave_color
    }

    Display_LiveSampler.Show_wave(LS_sound_id);

    Clear_UI_events();
}

bool LS_ask_if_exit_from_LS(void)
{
    // Ask whether to stop Live Sampler recording and leave the page.
    confirmation = false;
    int action = 0;
    Display_LiveSampler.Confirm_EXIT_from_LS();
    Display_Common.Confirm_no_yes_popup_frame(0);
    delay(200);

    // Wait for explicit confirmation before leaving Live Sampler recording.
    Clear_UI_events();
    while (!confirmation)
    {
        Shifters_manager.Update();

        if (Read_encoder(EN_PB_Select, action, 1, 0, 1))
        {
            Display_Common.Confirm_no_yes_popup_frame(action);
        }
        if (Read_pushbutton(EN_PB_Select))
        {
            confirmation = true;
        }
    }
    Clear_UI_events();

    return (action == 0 ? false : true);
}

void LS_complete_stop_reverse(void)
{
    // Apply the final recorded position and reverse mode without blocking the UI.
    if (!LS_stop_reverse_pending || LiveSampler.Is_writing())
    {
        return;
    }

    // Snapshot the final write position and apply the pending reverse transition.
    AudioNoInterrupts();
    LS_stop_reverse_pending = false;
    LS_Q_sample = LiveSampler.Q_sample;
    LS_X_sample = LS_Q_sample;
    LS_X_delta = 0;
    LS_Y_sample = LS_X_sample + LS_XY_delta;
    LS_XY_lock = true;
    LS_mode = ONCE_REV;
    for (int instrument = 0; instrument < (LS_stereo ? 2 : 1); ++instrument)
    {
        Sound[SOUNDS_MAX + instrument].mode = LS_mode;
        if (Patch_id == PATCHES_MAX)
        {
            Players_Manager.Update_Preset_mode(Patch_id, instrument);
            Players_Manager.Multicast_main_settings_editing(Patch_id, instrument);
        }
    }
    AudioInterrupts();

    // Refresh Live Sampler controls after the deferred recording transition completes.
    if (Lilla_state == LIVE_SAMPLING)
    {
        Pointer_LiveSampler.Show_pointer(false);
        Display_LiveSampler.Play_mode();
        Display_LiveSampler.Start_point();
        Display_LiveSampler.Loop_time();
        Display_LiveSampler.Show_wave(LS_sound_id);
        Pointer_LiveSampler.Show_pointer(true);
    }
}

void LS_update_menu_elements(void)
{
    // Enable Live Sampler menu entries for the empty, recording or playback state.
    Menu_LS[value_LS_Recording] = LS_state != REC;
    Menu_LS[value_LS_Stop] = LS_state == REC;
    Menu_LS[value_LS_StopReverse] = LS_state == REC;
    Menu_LS[value_LS_MonoStereo] = LS_state == EMPTY;
    Menu_LS[value_LS_Erase] = LS_state == PLAYONLY;

    // Count the enabled Live Sampler actions for pointer navigation.
    LS_menu_max = -1;
    for (int element = 0; element < LS_menu_elements; ++element)
    {
        LS_menu_max += Menu_LS[element];
    }
}

void LS_lock_X_sample(void)
{
    // Capture the current play point from the write position and lock it.
    AudioNoInterrupts();
    LS_Q_sample = LiveSampler.Q_sample;
    LS_X_sample = LS_constrain_position(LS_Q_sample + LS_X_delta);
    LS_Y_sample = LS_X_sample + LS_XY_delta;
    LS_XY_lock = true;
    AudioInterrupts();

    // Serial.print(F("LS_Q_sample: "));
    // Serial.println(LS_Q_sample);
    // Serial.print(F("LS_X_sample: "));
    // Serial.println(LS_X_sample);
}

void LS_update_both_X_Y_samples(void)
{
    // Update the write position and both playback boundaries with audio interrupts disabled.
    AudioNoInterrupts();
    LS_Q_sample = LiveSampler.Q_sample;
    LS_X_sample = LS_constrain_position(LS_Q_sample + LS_X_delta);
    LS_Y_sample = LS_X_sample + LS_XY_delta;
    AudioInterrupts();

    // Serial.print(F("LS_Q_sample: "));
    // Serial.println(LS_Q_sample);
    // Serial.print(F("LS_X_sample: "));
    // Serial.println(LS_X_sample);
}

void LS_update_Q_sample(void)
{
    // Snapshot the live write position while the audio callback cannot change it.
    AudioNoInterrupts();
    LS_Q_sample = LiveSampler.Q_sample;
    AudioInterrupts();
}

FLASHMEM void LS_Reset_buffer(void)
{
    // Clear the Live Sampler storage, reconnect its views and reset recording positions.
    LS_stop_reverse_pending = false;
    memset(LS_buffer_storage, 0, sizeof(LS_buffer_storage));

    // Reconnect the recorder to the mono and stereo views of the shared buffer.
    LiveSampler.LS_buffer_mono_ptr = LS_buffer_mono_ptr;
    LiveSampler.LS_buffer_L_ptr = LS_buffer_L_ptr;
    LiveSampler.LS_buffer_R_ptr = LS_buffer_R_ptr;

    // Reconnect waveform analysis to the same shared recording storage.
    Info.LS_buffer_mono_ptr = LS_buffer_mono_ptr;
    Info.LS_buffer_L_ptr = LS_buffer_L_ptr;
    Info.LS_buffer_R_ptr = LS_buffer_R_ptr;

    Players_Manager.Broadcast_FIFO_mono(LS_buffer_mono_ptr);
    Players_Manager.Broadcast_FIFO_stereo(LS_buffer_L_ptr, LS_buffer_R_ptr);

    LiveSampler.Reset();
    LS_Q_sample = -1;
}

FLASHMEM void LS_setup_LS_Patch(bool stereo)
{
    // set Sampler Patch and Sounds
    Patch[PATCHES_MAX].used = true;
    if (stereo)
    {
        // Patch
        Patch[PATCHES_MAX].instruments = 2;

        // Left channel recording
        Patch[PATCHES_MAX].Instrument[0].used = true;
        Patch[PATCHES_MAX].Instrument[0].sound_id = SOUNDS_MAX;
        Patch[PATCHES_MAX].Instrument[0].root_key = 60;
        Patch[PATCHES_MAX].Instrument[0].from_note = 0;
        Patch[PATCHES_MAX].Instrument[0].to_note = 127;
        Patch[PATCHES_MAX].Instrument[0].precedence = false;
        Patch[PATCHES_MAX].Instrument[0].lock = 0;

        // Initialize the left live instrument's filter parameters.
        Patch[PATCHES_MAX].Instrument[0].Filter.use = false;        // yes/no
        Patch[PATCHES_MAX].Instrument[0].Filter.type = 0;           // lowpass, highpass, bandpass, notch
        Patch[PATCHES_MAX].Instrument[0].Filter.pivot = 10;         // 0 --> 30 filter frequency/note frequency
        Patch[PATCHES_MAX].Instrument[0].Filter.resonance = 7;      // 0 --> 40
        Patch[PATCHES_MAX].Instrument[0].Filter.modulation = 3;     // 0 --> 4 bit 1,2,3:modulation
        Patch[PATCHES_MAX].Instrument[0].Filter.index = 10;         // 1 --> 20 modulation_index
        Patch[PATCHES_MAX].Instrument[0].Filter.frequency_time = 5; // 0 --> 20

        // Right channel recording
        Patch[PATCHES_MAX].Instrument[1].used = true;
        Patch[PATCHES_MAX].Instrument[1].sound_id = SOUNDS_MAX + 1;
        Patch[PATCHES_MAX].Instrument[1].root_key = 60;
        Patch[PATCHES_MAX].Instrument[1].from_note = 0;
        Patch[PATCHES_MAX].Instrument[1].to_note = 127;
        Patch[PATCHES_MAX].Instrument[1].precedence = false;
        Patch[PATCHES_MAX].Instrument[1].lock = 0;

        // Initialize the right live instrument's filter parameters.
        Patch[PATCHES_MAX].Instrument[1].Filter.use = false;        // yes/no
        Patch[PATCHES_MAX].Instrument[1].Filter.type = 0;           // lowpass, highpass, bandpass, notch
        Patch[PATCHES_MAX].Instrument[1].Filter.pivot = 10;         // 0 --> 30 filter frequency/note frequency
        Patch[PATCHES_MAX].Instrument[1].Filter.resonance = 7;      // 0 --> 40
        Patch[PATCHES_MAX].Instrument[1].Filter.modulation = 3;     // 0 --> 4 bit 1,2,3:modulation
        Patch[PATCHES_MAX].Instrument[1].Filter.index = 10;         // 1 --> 20 modulation_index
        Patch[PATCHES_MAX].Instrument[1].Filter.frequency_time = 5; // 0 --> 20

        // Other instruments
        Patch[PATCHES_MAX].Instrument[2].used = false;
        Patch[PATCHES_MAX].Instrument[3].used = false;
        Patch[PATCHES_MAX].Instrument[4].used = false;
        Patch[PATCHES_MAX].Instrument[5].used = false;
        Patch[PATCHES_MAX].Instrument[6].used = false;
        Patch[PATCHES_MAX].Instrument[7].used = false;

        // Left Sound
        Sound[SOUNDS_MAX].used = true;
        Sound[SOUNDS_MAX].mode = LS_mode;
        Sound[SOUNDS_MAX].file = FIRST_LIVE_SAMPLING_FILE + 1;
        Sound[SOUNDS_MAX].pitch = 0;                           // -128 + 127
        Sound[SOUNDS_MAX].A = LS_X_sample;                     // non utilizzato;
        Sound[SOUNDS_MAX].B = LS_X_sample + LS_buffer_dim - 1; // non utilizzato;
        Sound[SOUNDS_MAX].Noclick = 0;
        Sound[SOUNDS_MAX].slide = 0;
        Sound[SOUNDS_MAX].pan = -16; // full Left
        Sound[SOUNDS_MAX].data = 0;  // bit4-3-2-1: midi_channel bit0: Attack ramp ("0" Slow, "1" Fast)
        Sound[SOUNDS_MAX].attack = 0;
        Sound[SOUNDS_MAX].decay = 50;
        Sound[SOUNDS_MAX].sustain = 50;
        Sound[SOUNDS_MAX].release = 10;
        Sound[SOUNDS_MAX].gain = 20;

        // Right Sound
        Sound[SOUNDS_MAX + 1].used = true;
        Sound[SOUNDS_MAX + 1].mode = LS_mode;
        Sound[SOUNDS_MAX + 1].file = FIRST_LIVE_SAMPLING_FILE + 2;
        Sound[SOUNDS_MAX + 1].pitch = 0;                           // -128 + 127
        Sound[SOUNDS_MAX + 1].A = LS_X_sample;                     // non utilizzato;
        Sound[SOUNDS_MAX + 1].B = LS_X_sample + LS_buffer_dim - 1; // non utilizzato;
        Sound[SOUNDS_MAX + 1].Noclick = 0;
        Sound[SOUNDS_MAX + 1].slide = 0;
        Sound[SOUNDS_MAX + 1].pan = 16; // full Right
        Sound[SOUNDS_MAX + 1].data = 0; // bit4-3-2-1: midi_channel bit0: Attack ramp ("0" Slow, "1" Fast)
        Sound[SOUNDS_MAX + 1].attack = 0;
        Sound[SOUNDS_MAX + 1].decay = 50;
        Sound[SOUNDS_MAX + 1].sustain = 50;
        Sound[SOUNDS_MAX + 1].release = 10;
        Sound[SOUNDS_MAX + 1].gain = 20;
    }

    else // mono
    {
        // Patch
        Patch[PATCHES_MAX].instruments = 1;
        Patch[PATCHES_MAX].Instrument[0].used = true;
        Patch[PATCHES_MAX].Instrument[0].sound_id = SOUNDS_MAX;
        Patch[PATCHES_MAX].Instrument[0].root_key = 60;
        Patch[PATCHES_MAX].Instrument[0].from_note = 0;
        Patch[PATCHES_MAX].Instrument[0].to_note = 127;
        Patch[PATCHES_MAX].Instrument[0].precedence = false;
        Patch[PATCHES_MAX].Instrument[0].lock = 0;

        // Initialize the mono live instrument's filter parameters.
        Patch[PATCHES_MAX].Instrument[0].Filter.use = false;        // yes/no
        Patch[PATCHES_MAX].Instrument[0].Filter.type = 0;           // lowpass, highpass, bandpass, notch
        Patch[PATCHES_MAX].Instrument[0].Filter.pivot = 10;         // 0 --> 30 filter frequency/note frequency
        Patch[PATCHES_MAX].Instrument[0].Filter.resonance = 7;      // 0 --> 40
        Patch[PATCHES_MAX].Instrument[0].Filter.modulation = 3;     // 0 --> 4 bit 1,2,3:modulation
        Patch[PATCHES_MAX].Instrument[0].Filter.index = 20;         // 1 --> 20 modulation_index
        Patch[PATCHES_MAX].Instrument[0].Filter.frequency_time = 5; // 0 --> 20

        // Disable the unused channels in the mono Live Sampler patch.
        Patch[PATCHES_MAX].Instrument[1].used = false;
        Patch[PATCHES_MAX].Instrument[2].used = false;
        Patch[PATCHES_MAX].Instrument[3].used = false;
        Patch[PATCHES_MAX].Instrument[4].used = false;
        Patch[PATCHES_MAX].Instrument[5].used = false;
        Patch[PATCHES_MAX].Instrument[6].used = false;
        Patch[PATCHES_MAX].Instrument[7].used = false;

        // Mono Sound
        Sound[SOUNDS_MAX].used = true;
        Sound[SOUNDS_MAX].mode = LS_mode;
        Sound[SOUNDS_MAX].file = FIRST_LIVE_SAMPLING_FILE;
        Sound[SOUNDS_MAX].pitch = 0;                           // -128 + 127
        Sound[SOUNDS_MAX].A = LS_X_sample;                     // non utilizzato;
        Sound[SOUNDS_MAX].B = LS_X_sample + LS_buffer_dim - 1; // non utilizzato;
        Sound[SOUNDS_MAX].Noclick = 0;
        Sound[SOUNDS_MAX].slide = 0;
        Sound[SOUNDS_MAX].pan = 0;  // full Left
        Sound[SOUNDS_MAX].data = 0; // bit4-3-2-1: midi_channel bit0 (ch.1 in questo caso) : Attack ramp ("0" Slow, "1" Fast)
        Sound[SOUNDS_MAX].attack = 0;
        Sound[SOUNDS_MAX].decay = 50;
        Sound[SOUNDS_MAX].sustain = 50;
        Sound[SOUNDS_MAX].release = 10;
        Sound[SOUNDS_MAX].gain = 28;

        Sound[SOUNDS_MAX + 1].used = false;
    }
}

// ***************************************************************************************************************
// **********************************                   MIXER                   **********************************
// ***************************************************************************************************************

void Switch_to_MIXER()
{
    // Se non si sta editando, si parte dal primo Instrument esistente
    if (Lilla_state_0 != PERFORMANCE && Lilla_state_0 != SOUND_EDIT && Lilla_state_0 != INSTRUMENT_VCF && Lilla_state_0 != LIVE_SAMPLING)
    {
        for (auto instrument_id = 0; instrument_id < INSTRUMENTS; ++instrument_id)
        {
            if (Patch[Patch_id].Instrument[instrument_id].used)
            {
                Instrument_id = instrument_id;
                break;
            }
        }
        Sound_id = Get_sound_id(Patch_id, Instrument_id);
    }

    else if (Lilla_state == LIVE_SAMPLING)
    {
        Instrument_id = LS_instrument;
        Sound_id = Get_sound_id(Patch_id, Instrument_id);
    }

    Golive_MIXER();
}

void Golive_MIXER(void)
{
    // Display the Mixer page and initialize its controls.
    Lilla_state = MIXER;

    // Refresh temporary Direct Sampler playback before showing its mixer.
    if (Patch_id == PATCHES_MAX && Lilla_state_0 == DIRECT_SAMPLING)
    {
        // Publish the edited gain to the instrument preset and its active players.
        AudioNoInterrupts();
        for (int instrument = 0; instrument < INSTRUMENTS; ++instrument)
        {
            if (Patch[Patch_id].Instrument[instrument].used)
            {
                MX_mute[instrument] = false;
                Players_Manager.Update_Preset_volume(Patch_id, instrument, Patch_volume_gain(volume_patch));
                Players_Manager.Multicast_volume_for_instrument_edit(instrument);
            }
        }
        AudioInterrupts();
    }

    Display_Mixer.MX_page();

    Clear_UI_events();

    // Draw the current values for every mixer source.
    for (auto source = 0; source < MX_sources; ++source)
    {
        Display_Mixer.MX_source_values(source, (source == 0 ? true : false));
    }

    Pointer_Mixer.Set_pointer_to_source(0);
    MX_local_pointer = Pointer_Mixer.Get_pointer();

    // Select the first instrument and clear stale input before accepting mixer edits.
    Instrument_id = 0;
    Sound_id = Get_sound_id(Patch_id, Instrument_id);
}

// ***************************************************************************************************************
// ****************************                         SETTINGS                        **************************
// ***************************************************************************************************************

FLASHMEM byte CC_Save_settings(void)
{
    // Pause MIDI handling while saving the current Control Change assignments to FRAM.
    Midi_reader.Stop();
    const byte result = Archive.Save_CC_settings(CC_Sound_gain, CC_lowpass_filter_value, CC_line_out_volume);

    // Stop active players and resume MIDI processing after saving CC assignments.
    Players_Manager.Stop_all_players();
    Midi_reader.Start();
    return result;
}

FLASHMEM void SET_Ask_if_IMPORT_EXPORT_setup(bool exporting)
{
    // Present the setup import/export choices and handle the selected operation.
    confirmation = false;
    result = 0;

    // Wait for the selected import or export choice to be confirmed.
    Clear_UI_events();
    while (!confirmation)
    {
        Shifters_manager.Update();

        if (Read_encoder(EN_PB_Select, result, 1, 0, 1))
        {
            if (exporting)
            {
                Display_Storage.Confirm_config_export_frame(result);
            }
            else
            {
                Display_Storage.Confirm_config_restore_frame(result);
            }
        }
        if (Read_pushbutton(EN_PB_Select))
        {
            confirmation = true;
        }
    }

    Clear_UI_events();
}

FLASHMEM void SET_Ask_if_FACTORY_RESET(void)
{
    // Request confirmation before restoring factory settings.
    confirmation = false;
    result = 0;

    // Wait for an explicit factory-reset decision.
    Clear_UI_events();
    while (!confirmation)
    {
        Shifters_manager.Update();

        if (Read_encoder(EN_PB_Select, result, 1, 0, 1))
        {
            Display_Storage.Confirm_factory_reset_frame(result);
        }
        if (Read_pushbutton(EN_PB_Select))
        {
            confirmation = true;
        }
    }
    Clear_UI_events();
}

// ***************************************************************************************************************
// ****************************                 CONTROL CHANGE ASSIGNENT                **************************
// ***************************************************************************************************************

FLASHMEM byte CC_Read_all_Sound_gain()
{
    // Read the persisted Sound gains for the Control Change page and return the storage status.
    return Archive.Read_CC_settings(CC_Sound_gain, CC_lowpass_filter_value, CC_line_out_volume);
}

// ***************************************************************************************************************
// ****************************   COPY RAW FILES FROM SD/UPLOAD_AUDIO_FILES TO FLASH MEMORY CHIP  **************************
// ***************************************************************************************************************

enum class SET_Audio_format : uint8_t
{
    Raw,
    Wav,
    Aiff,
    Mp3
};

FLASHMEM static bool SET_WAV_raw_data(File &file, uint32_t &data_offset, uint32_t &data_length, uint16_t &channels)
{
    // Validate WAV input and report its source offset and converted mono output size.
    WavImport::Info info;
    if (!WavImport::Inspect(file, info))
    {
        return false;
    }

    data_offset = info.offset;
    data_length = info.bytes;
    channels = 1;
    return true;
}

FLASHMEM static bool SET_AIFF_raw_data(File &file, uint32_t &data_offset, uint32_t &data_length, uint16_t &channels)
{
    // Locate supported AIFF audio and return its offset, byte length and channel count.

    // Read a complete big-endian AIFF 16-bit field, leaving the output unchanged on a short read.
    const auto read16 = [&file](uint16_t &value) -> bool
    {
        uint8_t bytes[2];
        if (file.read(bytes, sizeof(bytes)) != sizeof(bytes))
        {
            return false;
        }
        value = static_cast<uint16_t>(bytes[0]) << 8 | static_cast<uint16_t>(bytes[1]);
        return true;
    };

    // Read a complete big-endian AIFF 32-bit field, leaving the output unchanged on a short read.
    const auto read32 = [&file](uint32_t &value) -> bool
    {
        uint8_t bytes[4];
        if (file.read(bytes, sizeof(bytes)) != sizeof(bytes))
        {
            return false;
        }
        value = static_cast<uint32_t>(bytes[0]) << 24 | static_cast<uint32_t>(bytes[1]) << 16 | static_cast<uint32_t>(bytes[2]) << 8 | static_cast<uint32_t>(bytes[3]);
        return true;
    };

    // Validate the AIFF container signature and declared file bounds.
    char id[4];
    uint32_t form_length;
    if (!file.seek(0) || file.read(id, sizeof(id)) != sizeof(id) || memcmp(id, "FORM", 4) != 0 || !read32(form_length) || file.read(id, sizeof(id)) != sizeof(id) || memcmp(id, "AIFF", 4) != 0)
    {
        return false;
    }

    if (form_length < 4 || form_length > UINT32_MAX - 8 || static_cast<uint64_t>(form_length) + 8 > file.size())
    {
        return false;
    }

    // Walk the AIFF chunks while tracking the required format and sound-data sections.
    const uint32_t form_end = form_length + 8;
    bool format_found = false;
    bool data_found = false;
    uint32_t frames = 0;
    uint32_t position = 12;
    while (position <= form_end && form_end - position >= 8)
    {
        uint32_t chunk_length;
        if (!file.seek(position) || file.read(id, sizeof(id)) != sizeof(id) || !read32(chunk_length))
        {
            return false;
        }
        const uint32_t chunk_start = position + 8;
        if (chunk_length > form_end - chunk_start || (chunk_length & 1U) > form_end - chunk_start - chunk_length)
        {
            return false;
        }
        if (memcmp(id, "COMM", 4) == 0)
        {
            uint16_t bits;
            uint8_t sample_rate[10];

            // Canonical 80-bit extended representation of 44100 Hz.
            static constexpr uint8_t rate_44100[10] = {0x40, 0x0E, 0xAC, 0x44, 0, 0, 0, 0, 0, 0};
            if (format_found || chunk_length != 18 || !read16(channels) || !read32(frames) || !read16(bits) || file.read(sample_rate, sizeof(sample_rate)) != sizeof(sample_rate) || (channels != 1 && channels != 2) || bits != 16 || frames == 0 || memcmp(sample_rate, rate_44100, sizeof(sample_rate)) != 0)
            {
                return false;
            }

            format_found = true;
        }
        else if (memcmp(id, "SSND", 4) == 0)
        {
            uint32_t offset;
            uint32_t block_size;
            if (data_found || chunk_length < 8 || !read32(offset) || !read32(block_size) || offset > chunk_length - 8)
            {
                return false;
            }

            // Alignment bytes precede the first frame; trailing block padding is not audio.
            data_offset = chunk_start + 8 + offset;
            data_length = chunk_length - 8 - offset;
            data_found = true;
        }
        position = chunk_start + chunk_length + (chunk_length & 1U);
    }

    // Reject incomplete AIFF metadata and audio shorter than the declared frame count.
    if (position != form_end || !format_found || !data_found || static_cast<uint64_t>(frames) * channels * sizeof(int16_t) > data_length)
    {
        return false;
    }

    data_length = frames * sizeof(int16_t);
    return true;
}

FLASHMEM static bool SET_Audio_raw_data(File &file, SET_Audio_format format, uint32_t &data_offset, uint32_t &data_length, uint16_t &channels)
{
    // Resolve the input format and audio bounds for RAW conversion.
    data_offset = 0;
    const uint64_t file_length = file.size();
    if (file_length > UINT32_MAX)
    {
        return false;
    }

    data_length = static_cast<uint32_t>(file_length);
    channels = 1;
    if (format == SET_Audio_format::Mp3)
    {
        Mp3Import mp3;
        return mp3.Open(file, data_length, channels);
    }
    if (format == SET_Audio_format::Wav && !SET_WAV_raw_data(file, data_offset, data_length, channels))
    {
        return false;
    }
    if (format == SET_Audio_format::Aiff && !SET_AIFF_raw_data(file, data_offset, data_length, channels))
    {
        return false;
    }

    return true;
}

FLASHMEM bool SET_Copy_audio_files_from_SD_to_Flash(bool &flash_changed, bool confirm_import)
{
    // Import audio files from SD and report whether Flash contents changed.
    LS_Capture_collect();
    for (const auto &source : Capture_sources)
    {
        if (source.audio.psram_ptr != nullptr)
        {
            LS_Capture_notice("SAVE OR DISCARD CAPTURES FIRST");
            flash_changed = false;
            return false;
        }
    }

    flash_changed = false;
    int row;

    Display_Storage.Copy_audio_files_SD_to_Flash_chip_titolo();

    // Initialize SD and migrate legacy directory names without keeping the UI in a retry loop.
    if (!SdStorage::Begin())
    {
        Show_popup_text("SD UNAVAILABLE - CHECK CARD", ILI9341_WHITE, ILI9341_RED);
        delay(4500);
        return false;
    }

    Delete_text_row(2);

    // Check the visible Flash-upload source directory.
    if (!SD.exists("/UPLOAD_AUDIO_FILES"))
    {
        Display_Storage.Copy_raw_files_SD_to_Flash_chip_flash_audio_missing();
        delay(4000);
        return false;
    }

    // Preserve the basename and normalize the audio extension for Flash.
    const auto raw_filename = [](const char *source, char *destination, size_t capacity, SET_Audio_format &format) -> bool
    {
        const char *extension = strrchr(source, '.');
        if (extension == nullptr || extension == source)
        {
            return false;
        }
        const size_t basename_length = extension - source;
        if (basename_length + 5 > capacity)
        {
            return false;
        }
        if (strcasecmp(extension, ".raw") == 0)
        {
            format = SET_Audio_format::Raw;
        }
        else if (strcasecmp(extension, ".wav") == 0)
        {
            format = SET_Audio_format::Wav;
        }
        else if (strcasecmp(extension, ".aif") == 0 || strcasecmp(extension, ".aiff") == 0)
        {
            format = SET_Audio_format::Aiff;
        }
        else if (strcasecmp(extension, ".mp3") == 0)
        {
            format = SET_Audio_format::Mp3;
        }
        else
        {
            return false;
        }
        memcpy(destination, source, basename_length);
        memcpy(destination + basename_length, ".raw", 5);
        return true;
    };

    // SD card info
    unsigned long SD_raw_volume = 0;
    int SD_raw_files = 0;
    File rootdir = SD.open("/UPLOAD_AUDIO_FILES");
    if (!rootdir || !rootdir.isDirectory())
    {
        rootdir.close();
        Display_Storage.Copy_raw_files_SD_to_Flash_chip_flash_audio_missing();
        delay(4000);
        return false;
    }

    while (1)
    {
        // open a file from the SD card
        File f = rootdir.openNextFile();
        if (!f)
        {
            break;
        }

        // Identify supported source files and their converted Flash filenames.
        char filename[256];
        SET_Audio_format format;
        if (!f.isDirectory() && raw_filename(f.name(), filename, sizeof(filename), format))
        {
            uint32_t offset = 0;
            uint32_t length = f.size();
            uint16_t channels = 1;
            if (SET_Audio_raw_data(f, format, offset, length, channels))
            {
                if (length > Get_flash_size() || SD_raw_volume > Get_flash_size() - length)
                {
                    f.close();
                    rootdir.close();
                    Show_popup_text("AUDIO EXCEEDS FLASH CAPACITY", ILI9341_WHITE, ILI9341_RED, 75);
                    return false;
                }
                SD_raw_volume += length;
                ++SD_raw_files;
            }
        }

        f.close();
    }
    rootdir.close();

    Display_Storage.Copy_raw_files_SD_to_Flash_chip_files_report(SD_raw_volume, SD_raw_files, Get_raw_files_volume(), Get_raw_files());

    // Read the Flash chip identity before estimating erase duration.
    unsigned char id[3];
    SerialFlash.readID(id);
    Serial.println();
    Serial.printf("Flash chip Identity: %02X %02X %02X\n", id[0], id[1], id[2]);

    /*
    Chip      Uniform Sector Erase
              20/21   52    D8/DC
              -----   --    -----
    W25Q64CV      4   32    64
    W25Q128FV     4   32    64
    S25FL127S               64
    N25Q512A      4         64
    N25Q00AA      4         64
    S25FL512S               256
    SST26VF032    4
    AT25SF128A   32         64
    */

    //                      size  sector         busy pgm/erase chip
    // Part                 Mbyte kbyte ID bytes  cmd suspend   erase
    // ----                 ----  ----- --------  --- -------   -----
    // Winbond W25Q64CV     8     64    EF 40 17
    // Winbond W25Q128FV    16    64    EF 40 18  05  single    60 & C7
    // Winbond W25Q256FV    32    64    EF 40 19
    // Winbond W25Q512FV    64    64    EF 40 20
    // Spansion S25FL064A   8 ?         01 02 16
    // Spansion S25FL127S   16    64    01 20 18  05
    // Spansion S25FL128P   16    64    01 20 18
    // Spansion S25FL256S   32    64    01 02 19  05            60 & C7
    // Spansion S25FL512S   64   256    01 02 20
    // Macronix MX25L12805D 16     ?    C2 20 18
    // Macronix MX66L51235F 64          C2 20 1A
    // Numonyx M25P128      16     ?    20 20 18
    // Micron M25P80         1     ?    20 20 14
    // Micron N25Q128A      16    64    20 BA 18
    // Micron N25Q512A      64     ?    20 BA 20  70  single    C4 x2
    // Micron N25Q00AA     128    64    20 BA 21      single    C4 x4
    // Micron MT25QL02GC   256    64    20 BA 22  70            C4 x2
    // SST SST25WF010      1/8     ?    BF 25 02
    // SST SST25WF020      1/4     ?    BF 25 03
    // SST SST25WF040      1/2     ?    BF 25 04
    // SST SST25VF016B       1     ?    BF 25 41
    // SST26VF016            ?          BF 26 01
    // SST26VF032            ?          BF 26 02
    // SST25VF032            4    64    BF 25 4A
    // SST26VF064            8     ?    BF 26 43
    // LE25U40CMC          1/2    64    62 06 13
    // Adesto AT25SF128A    16          1F 89 01

    // Estimate erase progress and present the final import warning.
    float erasing_time_ms = Get_flash_size() / SET_eraseBytesPerSecond(id) * 1000;
    const uint32_t erasing_time_ms_step = static_cast<uint32_t>(erasing_time_ms / 100.0f);
    if (confirm_import)
    {
        Display_Storage.Copy_audio_files_SD_to_Flash_chip_last_warning();

        // Confirmation
        bool confirm = false;
        uint8_t action = 0;
        Display_Storage.Import_raw_files_frame(action);

        // Wait for the final destructive-import choice to be confirmed.
        Clear_UI_events();
        while (!confirm)
        {
            Shifters_manager.Update();

            result = Read_encoder_simple(EN_PB_Select);
            if (result == +1)
            {
                if (action == 0)
                {
                    action = 1;
                    Display_Storage.Import_raw_files_frame(action);
                }
            }
            else if (result == -1)
            {
                if (action == 1)
                {
                    action = 0;
                    Display_Storage.Import_raw_files_frame(action);
                }
            }

            if (Read_pushbutton(EN_PB_Select))
            {
                confirm = true;
            }
        }
        Clear_UI_events();

        if (action == 0)
        {
            return false;
        }
    }

    Display_Storage.Copy_audio_files_SD_to_Flash_chip_titolo();
    Display_Storage.Copy_raw_files_SD_to_Flash_chip_files_report(SD_raw_volume, SD_raw_files, Get_raw_files_volume(), Get_raw_files());

    // Stage and commit every accepted name before erasing audio. Missing names retain their IDs.
    rootdir = SD.open("/UPLOAD_AUDIO_FILES");
    bool registry_ok = rootdir && rootdir.isDirectory();
    const char *registry_error = "CANNOT READ AUDIO DIRECTORY";
    while (registry_ok)
    {
        File source = rootdir.openNextFile();
        if (!source)
        {
            break;
        }
        char filename[256];
        SET_Audio_format format;
        if (!source.isDirectory() && raw_filename(source.name(), filename, sizeof(filename), format))
        {
            uint32_t offset = 0;
            uint32_t length = source.size();
            uint16_t channels = 1;
            if (SET_Audio_raw_data(source, format, offset, length, channels))
            {
                registry_error = FileNameRegistry::Valid_name(filename) ? "FILE NAME TABLE FULL" : "NAME TOO LONG OR RESERVED";
                registry_ok = FileNameRegistry::Add(filename) >= 0;
            }
        }
        source.close();
    }

    rootdir.close();
    if (!registry_ok)
    {
        FileNameRegistry::Load();
        Show_popup_text(registry_error, ILI9341_WHITE, ILI9341_RED, 75);
        return false;
    }
    if (!FileNameRegistry::Save())
    {
        Show_popup_text("CANNOT SAVE FILE NAMES", ILI9341_WHITE, ILI9341_RED, 75);
        return false;
    }

    // Start erasing flash chip
    Display_Storage.Copy_raw_files_SD_to_Flash_chip_job_start(erasing_time_ms);

    // Mark Flash as changed before starting the full-chip erase.
    flash_changed = true;
    SerialFlash.eraseAll(); // uint32_t size = Get_flash_size(); // SerialFlash.capacity(id);
    elapsedMillis dotMillis = 0;
    int percentage = 0;

    Display_Storage.Update_raw_copy_progress(percentage);

    // Update erase progress while waiting for the Flash chip to become ready.
    while (SerialFlash.ready() == false)
    {
        if (dotMillis > erasing_time_ms_step)
        {
            dotMillis = 0;
            ++percentage;
            Display_Storage.Update_raw_copy_progress(percentage);
        }
    }

    // The built-in 0.raw is read from firmware when absent; do not allocate an external copy.
    Display_Storage.Copy_raw_files_SD_to_Flash_chip_popup_landscape();
    row = 1;

    // Import audio as mono RAW files from SD to Flash chip.
    rootdir = SD.open("/UPLOAD_AUDIO_FILES");
    if (!rootdir || !rootdir.isDirectory())
    {
        rootdir.close();
        Display_Storage.Copy_raw_files_SD_to_Flash_chip_flash_audio_missing();
        delay(4000);
        return false;
    }

    while (1)
    {
        File f = rootdir.openNextFile();
        if (!f)
        {
            break;
        }
        char filename[256];
        SET_Audio_format format;
        if (f.isDirectory() || !raw_filename(f.name(), filename, sizeof(filename), format))
        {
            f.close();
            continue;
        }

        // Open the matching audio decoder and determine the converted output size.
        const bool is_zero_raw = strcmp(filename, "0.raw") == 0;
        Mp3Import mp3;
        WavImport wav;
        uint32_t offset = 0;
        uint32_t length = f.size();
        uint16_t channels = 1;
        if (!(format == SET_Audio_format::Mp3 ? mp3.Open(f, length, channels) : format == SET_Audio_format::Wav ? wav.Open(f, length, channels)
                                                                                                                : SET_Audio_raw_data(f, format, offset, length, channels)))
        {
            ++row;
            if (row > 14)
            {
                Display_Storage.Copy_raw_files_SD_to_Flash_chip_popup_landscape();
                row = 2;
            }
            Display_Storage.Copy_audio_files_SD_to_Flash_chip_invalid_audio(row, f.name());
            f.close();
            continue;
        }

        if (is_zero_raw && (length < sizeof(int16_t) || length % sizeof(int16_t) != 0))
        {
            f.close();
            continue; // An empty or truncated PCM sample cannot replace the fallback.
        }

        // Skip files whose names were not included in the committed registry.
        if (FileNameRegistry::Find(filename) < 0)
        {
            f.close();
            rootdir.close();
            Show_popup_text("AUDIO DIRECTORY CHANGED", ILI9341_WHITE, ILI9341_RED, 75);
            return false;
        }

        // Skip destination files that already exist in Flash.
        if (SerialFlash.exists(filename))
        {
            ++row;
            if (row > 14)
            {
                Display_Storage.Copy_raw_files_SD_to_Flash_chip_popup_landscape();
                row = 2;
            }
            Display_Storage.Copy_raw_files_SD_to_Flash_chip_duplicate(row, f.name());
            f.close();
            continue;
        }

        if (format != SET_Audio_format::Raw && format != SET_Audio_format::Mp3 && format != SET_Audio_format::Wav && !f.seek(offset))
        {
            f.close();
            rootdir.close();
            Display_Storage.Copy_raw_files_SD_to_Flash_chip_flash_error();
            return false;
        }
        ++row;
        if (row > 14)
        {
            Display_Storage.Copy_raw_files_SD_to_Flash_chip_popup_landscape();
            row = 2;
        }
        Display_Storage.Copy_raw_files_SD_to_Flash_chip_files_to_copy(row, filename, length);

        // Allocate the complete destination file before copying converted audio.
        if (!SerialFlash.create(filename, length))
        {
            f.close();
            rootdir.close();
            Display_Storage.Copy_raw_files_SD_to_Flash_chip_flash_full_error();
            delay(4000);
            return false;
        }

        // Stream source audio into the allocated Flash file and track copy failures.
        SerialFlashFile ff = SerialFlash.open(filename);
        bool copied = static_cast<bool>(ff);
        unsigned long count = 0;
        while (copied && count < length)
        {
            int16_t buf[128];
            const unsigned long remaining = length - count;
            const unsigned int capacity = sizeof(buf) / channels;
            const unsigned int bytes = remaining < capacity ? remaining : capacity;
            const unsigned int input_bytes = bytes * channels;
            if (!(format == SET_Audio_format::Mp3 ? mp3.Read(buf, bytes / sizeof(int16_t)) : format == SET_Audio_format::Wav ? wav.Read(buf, bytes / sizeof(int16_t))
                                                                                                                             : f.read(buf, input_bytes) == input_bytes))
            {
                copied = false;
                break;
            }
            if (format == SET_Audio_format::Aiff)
            {
                // AIFF PCM is big endian; Flash RAW and the Teensy use little endian.
                uint8_t *pcm = reinterpret_cast<uint8_t *>(buf);
                for (unsigned int index = 0; index < input_bytes; index += 2)
                {
                    const uint8_t first = pcm[index];
                    pcm[index] = pcm[index + 1];
                    pcm[index + 1] = first;
                }
            }
            if (channels == 2)
            {
                // Average stereo pairs in place, using 32 bits to avoid overflow.
                for (unsigned int sample = 0; sample < bytes / sizeof(int16_t); ++sample)
                {
                    buf[sample] = static_cast<int16_t>((static_cast<int32_t>(buf[2 * sample]) + static_cast<int32_t>(buf[2 * sample + 1])) / 2);
                }
            }
            if (ff.write(buf, bytes) != bytes)
            {
                copied = false;
                break;
            }
            count += bytes;
        }

        SerialFlash.wait();
        ff.close();
        if (!copied)
        {
            SerialFlash.remove(filename);
            f.close();
            rootdir.close();
            Serial.println(F("RAW import failed while reading SD or writing Flash."));
            Display_Storage.Copy_raw_files_SD_to_Flash_chip_flash_error();
            delay(4000);
            return false;
        }
        f.close();
    }
    rootdir.close();

    delay(10);

    // Display RAW files list
    Display_Storage.Copy_raw_files_SD_to_Flash_chip_job_done();
    row = 2;
    SerialFlash.opendir();

    // Enumerate the resulting Flash files for the import report.
    char filename[64];
    uint32_t filesize;
    while (SerialFlash.readdir(filename, sizeof(filename), filesize))
    {
        ++row;
        if (row > 14)
        {
            delay(4000);
            Display_Storage.Copy_raw_files_SD_to_Flash_chip_list_landscape();
            row = 3;
        }

        Display_Storage.Copy_raw_files_SD_to_Flash_chip_file_copied(row, filename, filesize);
    }
    delay(6000);
    return true;
}

FLASHMEM float SET_eraseBytesPerSecond(const unsigned char *id)
{
    // Estimate the Flash erase rate from the chip identification bytes.
    if (id[0] == 0x20) // Micron
    {
        return 152000.0;
    }

    if (id[0] == 0x01) // Spansion
    {
        return 500000.0;
    }
    if (id[0] == 0xEF) // 419430.0 Winbond
    {
        return 512281.4;
    }
    if (id[0] == 0xC2) // Macronix
    {
        return 279620.0;
    }
    return 320000.0; // guess?
}

// ***************************************************************************************************************
// **********************************                 SOUND_EDIT                 *********************************
// ***************************************************************************************************************

FLASHMEM void S_Select_menu_elements(void)
{
    // Enable Sound menu entries according to the selected Sound and editing state.
    S_Menu[value_S_BrowseFlash] = Lilla_state_0 != DIRECT_SAMPLING && S_flash_first >= 0 && SdSoundSource::Is_sd(Sound[Sound_id].file);
    S_Menu[value_S_BrowseSd] = Lilla_state_0 != DIRECT_SAMPLING && !SdSoundSource::Is_sd(Sound[Sound_id].file);
    S_Menu[value_S_Solo] = !solo_flag;
    S_Menu[value_S_ResetSolo] = solo_flag;
    S_Menu[value_S_OnlyPrelisten] = false;
    S_Menu[value_S_SendToLineOut] = false;
    if (Lilla_state_0 == DIRECT_SAMPLING)
    {
        S_Menu[value_S_Return] = true;
        S_Menu[value_S_Clone] = false;
        S_Menu[value_S_Drop] = false;
        S_menu_max = 1;
        return;
    }

    // voices of instrument_edit_menu that can be displayed
    S_Menu[value_S_Return] = true; // RETURN
    S_Menu[value_S_Clone] = true;  // CLONE
    S_Menu[value_S_Drop] = true;   // DELETE

    // Hide cloning when all instrument slots are occupied.
    if (Patch[Patch_id].instruments == INSTRUMENTS)
    {
        S_Menu[value_S_Clone] = false; // CLONE
    }

    // Hide cloning when no Sound slot can be allocated.
    if (S_Get_sounds_free() < 1)
    {
        S_Menu[value_S_Clone] = false; // CLONE
    }

    // Keep the final instrument from being removed through the Sound menu.
    if (Patch[Patch_id].instruments == 1)
    {
        S_Menu[value_S_Drop] = false; // DELETE
    }

    // Restrict Sound-menu actions while editing from MIDI Loop.
    if (Lilla_state_0 == MIDI_LOOP)
    {
        S_Menu[value_S_Clone] = false;
        S_Menu[value_S_Drop] = false;
    }

    // Derive pre-listen and line-output actions from the current routing.
    S_Menu[value_S_OnlyPrelisten] = MX_routing_source[Instrument_id] != 1;
    S_Menu[value_S_SendToLineOut] = (MX_routing_source[Instrument_id] & 2u) == 0;

    S_menu_max = -1;
    for (bool enabled : S_Menu)
    {
        S_menu_max += enabled;
    }
}

bool S_Fill_tables(uint8_t instrument_id)
{
    // Prepare a Sound edit from the model and publish matching presets with audio interrupts disabled.
    if (Lilla_state == SOUND_EDIT && Lilla_state_0 == DIRECT_SAMPLING && Recording[recording].stereo)
    {
        const int other_instrument = instrument_id ^ 1;
        const int other_sound = SOUNDS_MAX + other_instrument;
        const Sound_struct previous_other = Sound[other_sound];
        DS_copy_edited_parameters(DS_sound_before_edit[instrument_id], Sound[SOUNDS_MAX + instrument_id], Sound[other_sound]);
        if (!S_Rebuild_audio_tables(instrument_id))
        {
            Sound[other_sound] = previous_other;
            return false;
        }
        Players_Manager.Multicast_main_settings_editing(Patch_id, other_instrument);
        return true;
    }

    return S_Rebuild_audio_tables(instrument_id);
}

bool S_Fill_all_tables(void)
{
    // Rebuild the audio tables required by the current patch.
    return S_Rebuild_audio_tables();
}

bool S_Rebuild_audio_tables(uint8_t)
{
    // Publish a complete table bank while preserving previous presets if preparation fails.
    Preset_struct next_presets[INSTRUMENTS] = {};
    uint16_t tables_mask = 0;
    if (!P_Prepare_audio_tables(Patch_id, Patch_volume_gain(volume_patch), next_presets, tables_mask, true))
    {
        audio_tables_error_pending = true;
        return false;
    }

    if (!Players_Manager.Activate_prepared_presets(next_presets))
    {
        Audio_tables.Cancel_prepare();
        audio_tables_error_pending = true;
        return false;
    }
    return true;
}

// ***************************************************************************************************************
// **********************************        INSTRUMENT_VCF FUNCTIONS           **********************************
// ***************************************************************************************************************

void Macro_VCF_filter_on_none(void)
{
    // Toggle the selected instrument's filter, updating both Live Sampler channels when needed.
    if (!Patch[Patch_id].Instrument[Instrument_id].Filter.use)
    {
        Patch[Patch_id].Instrument[Instrument_id].Filter.use = true;
    }
    else
    {
        Patch[Patch_id].Instrument[Instrument_id].Filter.use = false;
    }

    AudioNoInterrupts();
    Players_Manager.Update_Preset_IF(Patch_id, Instrument_id);
    Players_Manager.Multicast_IF_update_filter_type(Instrument_id);

    // Mirror the filter-enable change to the second live channel.
    if (Lilla_state_0 == LIVE_SAMPLING)
    {
        Patch[Patch_id].Instrument[1].Filter.use = Patch[Patch_id].Instrument[0].Filter.use;
        Instrument_id = 1;

        Players_Manager.Update_Preset_IF(Patch_id, Instrument_id);
        Players_Manager.Multicast_IF_update_filter_type(Instrument_id);

        Instrument_id = 0;
    }
    AudioInterrupts();
}

void Macro_VCF_modulation_none(void)
{
    // Disable filter modulation, updating both Live Sampler channels when needed.
    Patch[Patch_id].Instrument[Instrument_id].Filter.modulation = 0;

    AudioNoInterrupts();
    Players_Manager.Update_Preset_IF(Patch_id, Instrument_id);

    // Mirror disabled modulation to the second live channel.
    if (Lilla_state_0 == LIVE_SAMPLING)
    {
        Patch[Patch_id].Instrument[1].Filter.modulation = Patch[Patch_id].Instrument[0].Filter.modulation;
        Instrument_id = 1;

        Players_Manager.Update_Preset_IF(Patch_id, Instrument_id);

        Instrument_id = 0;
    }
    AudioInterrupts();
}

// ***************************************************************************************************************
// ******************************          ENCODERS PUSHBUTTONS FUNCTIONS           ******************************
// ***************************************************************************************************************

bool Read_pushbutton(int element)
{
    // Consume the pending press event for the selected pushbutton.
    return (Pushbuttons_manager.Get_change(element));
}

bool Read_pushbutton_fast(int element)
{
    // Read the current pressed state without consuming the pushbutton event.
    return (Pushbuttons_manager.Get_value(element));
}

int Read_encoder_simple(int element)
{
    // Consume encoder rotation and return -1, 0 or 1 for its direction.
    auto R = Encoders_manager.Get_rotation(element);
    if (R == 0)
    {
        return 0;
    }
    else if (R == 1)
    {
        return 1;
    }
    else
    {
        return -1;
    }
}

template <class T>
bool Read_encoder(const int encoder, T &value, const int highest, const int lowest, const int increment)
{
    // Apply an encoder increment within bounds; report whether the value changed.
    auto R = Encoders_manager.Get_rotation(encoder);
    if (R == 0)
    {
        return false;
    }

    if constexpr (std::is_enum_v<T>)
    {
        auto v = static_cast<int>(value);
        if (R == -1)
        {
            if (v > lowest)
            {
                value = static_cast<T>(v - increment);
                return true;
            }
            return false;
        }
        else
        {
            if (v < highest)
            {
                value = static_cast<T>(v + increment);
                return true;
            }
            return false;
        }
    }
    else
    {
        if (R == -1)
        {
            if (value > lowest)
            {
                value = value - increment;
                return true;
            }
            return false;
        }
        else
        {
            if (value < highest)
            {
                value = value + increment;
                return true;
            }
            return false;
        }
    }
}

template <class T>
bool Read_encoder_inverse(const int encoder, T &value, const int highest, const int lowest, const int increment)
{
    // Apply an encoder increment with reversed direction within bounds.
    auto R = Encoders_manager.Get_rotation(encoder);
    if (R == 0)
    {
        return false;
    }

    if constexpr (std::is_enum_v<T>)
    {
        auto v = static_cast<int>(value);
        if (R == 1)
        {
            if (v > lowest)
            {
                value = static_cast<T>(v - increment);
                return true;
            }
            return false;
        }
        else
        {
            if (v < highest)
            {
                value = static_cast<T>(v + increment);
                return true;
            }
            return false;
        }
    }
    else
    {
        if (R == 1)
        {
            if (value > lowest)
            {
                value = value - increment;
                return true;
            }
            return false;
        }
        else
        {
            if (value < highest)
            {
                value = value + increment;
                return true;
            }
            return false;
        }
    }
}

void Clear_UI_events(void)
{
    // Discard pending encoder and button events so they cannot leak into the next interaction.
    Encoders_manager.Clear_rotation_all_encoders();
    Pushbuttons_manager.Clear_change_all_pushbuttons();
}

// **************************************************************************************************************
// *************************************            BOOTSTRAP             ***************************************
// **************************************************************************************************************

FLASHMEM bool P_Prepare_audio_tables(int patch_id, float patch_volume, Preset_struct (&presets)[INSTRUMENTS], uint16_t &tables_mask, bool allow_retiring_fade)
{
    // Load required SD sources before reserving and preparing the replacement audio tables.
    if (!PatchCache_Manager.Sd_sources_ready(patch_id))
    {
        const bool midi_running = Midi_reader.Is_running();
        const bool control_running = Trigger.Is_running();
        const bool enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;
        if (!P_Quiesce_audio_players())
        {
            if (midi_running)
            {
                Midi_reader.Start();
            }
            if (control_running)
            {
                Trigger.Start();
            }
            return false;
        }
        AudioInterrupts();

        // SD loading is synchronous: draw now, before the main loop can observe completion.
        Display_Performance.P_update_upload_popup(true, P_pointer);
        PatchCache_Manager.Load_sd_sources(patch_id);

        // Restore the previously running control services after synchronous SD loading.
        AudioNoInterrupts();
        if (midi_running)
        {
            Midi_reader.Start();
        }

        if (control_running)
        {
            Trigger.Start();
        }
        if (enabled)
        {
            AudioInterrupts();
        }
    }

    // Preserve the audio IRQ state and suspend control updates during table preparation.
    const bool audio_interrupts_enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

    AudioNoInterrupts();
    const bool trigger_running = Trigger.Is_running();
    Trigger.Stop();

    // Players and the finalizer may run while the model is being prepared; MIDI, filter and delay control callbacks must see only committed state.
    const bool snapshot_ready = Players_Manager.Build_presets_snapshot(patch_id, patch_volume, presets, tables_mask);
    Audio_tables.Release_unreferenced_banks(Players_Manager.Refresh_audio_table_references());
    bool preparation_started = snapshot_ready && Audio_tables.Begin_prepare(tables_mask);
    const uint32_t wait_started_us = micros();
    uint8_t reclaimed_banks = 0;
    uint16_t stopped_players = 0;

    // Allow pending edits and restarts to finish before fading any remaining old-bank voices.
    while (snapshot_ready && !preparation_started && __get_primask() == 0 && static_cast<uint32_t>(micros() - wait_started_us) < 20000u)
    {
        const uint8_t retiring_banks = Audio_tables.Get_retiring_banks_mask();
        if (retiring_banks == 0)
        {
            break;
        }
        if (allow_retiring_fade && static_cast<uint32_t>(micros() - wait_started_us) >= 6000u)
        {
            reclaimed_banks |= retiring_banks;
            stopped_players |= Players_Manager.Fast_stop_players_using_tables(retiring_banks);
        }
        AudioInterrupts();

        delayMicroseconds(50);

        AudioNoInterrupts();
        Audio_tables.Release_unreferenced_banks(Players_Manager.Refresh_audio_table_references());
        preparation_started = Audio_tables.Begin_prepare(tables_mask);
    }

    // Prepare the replacement bank only after reserving the required table storage.
    bool prepared = false;
    if (preparation_started)
    {
        // Protect the shared SPI-use counter, then leave audio processing enabled during Flash reads.
        AudioStartUsingSPI();
        AudioInterrupts();

        prepared = Audio_tables.Prepare_all(presets);

        AudioNoInterrupts();
        AudioStopUsingSPI();
    }

    // Restore control scheduling and the caller's audio IRQ state after preparation.
    if (trigger_running)
    {
        Trigger.Start();
    }

    if (audio_interrupts_enabled)
    {
        AudioInterrupts();

        if (reclaimed_banks != 0)
        {
            Serial.print(F("AudioTables bank reclaim, banks: 0x"));
            Serial.print(reclaimed_banks, HEX);
            Serial.print(F(", stopped players: 0x"));
            Serial.print(stopped_players, HEX);
            Serial.print(F(", ready: "));
            Serial.println(prepared);
        }
    }
    return prepared;
}

bool P_Quiesce_audio_players(void)
{
    // Stop control callbacks and drain players before replacing file or patch metadata.
    const bool audio_interrupts_enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

    AudioNoInterrupts();
    Trigger.Stop();
    Midi_reader.Stop();
    const uint32_t wait_started_us = micros();

    // At first startup all players are idle and delay buffers are not connected yet: do not enable audio just to discover that nothing needs draining.
    bool playing = false;
    for (uint8_t player_id = 0; player_id < PLAYERS; ++player_id)
    {
        playing |= Player[player_id].isPlaying();
    }

    while (playing && __get_primask() == 0 && static_cast<uint32_t>(micros() - wait_started_us) < 20000u)
    {
        Players_Manager.Stop_all_players();
        AudioInterrupts();

        delayMicroseconds(50);

        AudioNoInterrupts();
        playing = false;
        for (uint8_t player_id = 0; player_id < PLAYERS; ++player_id)
        {
            playing |= Player[player_id].isPlaying();
        }
    }

    // Release unreferenced table banks and reset the cache only after voices have drained.
    const uint8_t referenced_banks = Players_Manager.Refresh_audio_table_references();
    const bool ready = !playing && Audio_tables.Reset(referenced_banks);
    if (ready)
    {
        PatchCache_Manager.Begin();
    }

    if (audio_interrupts_enabled)
    {
        AudioInterrupts();
    }
    return ready;
}

FLASHMEM bool Startup_mode(void)
{
    // Prepare tables for the selected startup mode before enabling MIDI callbacks.
    const bool enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

    AudioNoInterrupts();
    Lilla_state = PERFORMANCE;
    Lilla_state_0 = Lilla_state;
    Patch_id_old = Patch_id;
    Patch_cache_P = Patch[Patch_id];
    const auto startup_mode = Switches_manager.Get_value(SwitchModes);
    bool ready = false;

    // Build the playback model required by the selected startup mode.
    if (startup_mode == SwModesSampler)
    {
        ready = DS_setup_DIRECT_SAMPLING_Patch_and_Preset();
    }
    else
    {
        if (startup_mode == SwModesLiveSampler)
        {
            Patch_id = PATCHES_MAX;
            LS_setup_LS_Patch(LS_stereo);
        }
        ready = S_Fill_all_tables();
        if (ready)
        {
            P_Update_all_maps_Instrument_for_notes();
        }
    }

    uint16_t tables_mask = 0;
    if (ready)
    {
        for (uint8_t instrument_id = 0; instrument_id < INSTRUMENTS; ++instrument_id)
        {
            if (Patch[Patch_id].Instrument[instrument_id].used && (Preset[instrument_id].file < FIRST_LIVE_SAMPLING_FILE || SdSoundSource::Is_sd(Preset[instrument_id].file)))
            {
                tables_mask |= static_cast<uint16_t>(1u << instrument_id);
            }
        }
    }
    if (enabled)
    {
        AudioInterrupts();
    }
    if (!ready)
    {
        Serial.println(F("AudioTables startup preparation failed"));
        return false;
    }

    // Enter the requested startup page only after audio preparation has succeeded.
    switch (startup_mode)
    {
    case SwModesSampler:
        Golive_DIRECT_SAMPLING();
        break;

    case SwModesLiveSampler:
        Golive_with_LIVE_SAMPLING();
        break;

    case SwModesMidiLoop:
        Golive_with_MIDI_LOOP(true);
        break;

    default:
        Golive_with_PERFORMANCE(Patch_id);
        break;
    }
    Serial.print(F("AudioTables startup ready, mask: 0x"));
    Serial.println(tables_mask, HEX);
    return true;
}

FLASHMEM void Startup_hardware_and_objects(void)
{
    // Initialize hardware, audio objects, buffers and UI controllers.
    Serial.begin(115200);

    // Value tables
    Compile_tables();

    // audioControlSGTL5000 Audio_shield - Audio Adaptor inizialization
    /*
        lineInLevel(both) adjust the sensitivity of the line-level inputs. Fifteen settings are possible:
        0: 3.12 Volts p-p
        1: 2.63 Volts p-p
        2: 2.22 Volts p-p
        3: 1.87 Volts p-p
        4: 1.58 Volts p-p
        5: 1.33 Volts p-p  (default)
        6: 1.11 Volts p-p
        7: 0.94 Volts p-p
        8: 0.79 Volts p-p
        9: 0.67 Volts p-p
        10: 0.56 Volts p-p
        11: 0.48 Volts p-p
        12: 0.40 Volts p-p
        13: 0.34 Volts p-p
        14: 0.29 Volts p-p
        15: 0.24 Volts p-p
    */
    Audio_shield.lineInLevel(Line_in_gain);

    /*
        lineOutLevel(both) adjust the line level output voltage range. The following settings are possible:
        13: 3.16 Volts p-p
        14: 2.98 Volts p-p
        15: 2.83 Volts p-p
        16: 2.67 Volts p-p
        17: 2.53 Volts p-p
        18: 2.39 Volts p-p
        19: 2.26 Volts p-p
        20: 2.14 Volts p-p
        21: 2.02 Volts p-p
        22: 1.91 Volts p-p
        23: 1.80 Volts p-p
        24: 1.71 Volts p-p
        25: 1.62 Volts p-p
        26: 1.53 Volts p-p
        27: 1.44 Volts p-p
        28: 1.37 Volts p-p
        29: 1.29 Volts p-p  (default)
        30: 1.22 Volts p-p
        31: 1.16 Volts p-p
    */
    Line_out_level = 13;
    Audio_shield.lineOutLevel(Line_out_level);

    // Enable the audio codec and configure its initial output level and input source.
    Audio_shield.enable();
    Audio_shield.volume(0.8); // Set the headphone volume level. Range is 0 to 1.0, but 0.8 corresponds to the maximum undistorted output for a full scale signal. Usually 0.5 is a comfortable listening level. The line level outputs are not changed by this function.
    Audio_shield.inputSelect(myInput);

    // Audio_shield.audioPostProcessorEnable();
    Audio_shield.eqSelect(0);                // 0=NONE, 1=PEQ (7 IIR Biquad filters), 2=TONE (tone), 3=GEQ (5 band EQ)
    Audio_shield.adcHighPassFilterDisable(); // noise reduction: https://openaudio.blogspot.com/2017/03/teensy-audio-board-self-noise.html

    // Start SPI communication with W25Q512 Flash memory chip
    SerialFlash.begin();
    delay(100);

    // Start Gate IN/OUT
    Setup_GATE_pins();

    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
    //   ***********    INIZIALIZZAZIONE OGGETTI    *************
    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!

    // Get Vibrato pointers
    Vibrato_array_pointer = Vibrato.Get_vibrato_array_pointer();
    Vibrato_array_last_element = Vibrato.Get_vibrato_array_last_element();
    Vibrato.Make_vibrato_table();

    // PlayerManager
    Players_Manager.Set_ADSR_ptr(&ADSR[0]);

    // AudioADSR
    for (auto i = 0; i < PLAYERS; ++i)
    {
        ADSR[i].Set_identity(i);
    }

    // Setup players
    AudioPlayer::Live_Sampler = &LiveSampler;
    AudioPlayer::Players_statistics_ptr = &Players_statistics;
    for (auto player = 0; player < PLAYERS; ++player)
    {
        Player[player].Set_identity(player);
        Player[player].Set_vibrato_pointers(Vibrato_array_pointer, Vibrato_array_last_element); // void Set_vibrato_pointers(float *p_vibrato_array_in, uint8_t *p_vibrato_array_last_element_in)
        Player[player].Set_ADSR_ptr(&ADSR[player]);
    }

    // Invalidate the cached Sound-gain values before the first control-page refresh.
    for (auto instrument_id = 0; instrument_id < INSTRUMENTS; ++instrument_id)
    {
        CC_Sound_gain_cache[instrument_id] = -1;
    }

    // Setup Midi_reader
    Midi_reader.Vibrato = &Vibrato;
    Midi_reader.Tone_generator = &Tone_generator;
    Midi_reader.Players_Manager = &Players_Manager;

    // Setup Execute_Commands
    Filter_Biquad_Manager.biquad_L_ptr = &biquad_L;
    Filter_Biquad_Manager.biquad_R_ptr = &biquad_R;

    // Setup Trigger
    Trigger.Players_Manager_ptr = &Players_Manager; // Budget every rendering block, independently of MIDI activity.
    Trigger.Midi_reader_ptr = &Midi_reader;
    Trigger.Filter_Biquad_Manager_ptr = &Filter_Biquad_Manager;
    Trigger.Delay_Manager_ptr = &Delay_manager;

    // Setup Delays
    Delay_manager.Connect_delays(Delay_L, Delay_R);

    // Setup Infotest
    Info.LiveSampler_ptr = &LiveSampler;

    // Setup Wavetable-s

    // Setup stereo Live Sampler feedback and the initial compression threshold.
    LS_Compressor.Recorder_ptr = &LiveSampler;
    LS_Compressor.Set_feedback(0);
    LS_Compressor.Set_threshold(-6);

    // Setup Display (module)
    tft.begin();
    tft.setRotation(3);
    tft.setTextWrap(false);
    tft.fillScreen(ILI9341_BLACK);
    canvas.setTextWrap(false);

    // DelayManager
    Delay_manager.Compressor_ptr = &D_Compressor;
    Delay_manager.D_lpf_L_ptr = &D_lpf_L;
    Delay_manager.D_lpf_R_ptr = &D_lpf_R;
    Delay_manager.D_gain_L_feedback_ptr = &D_gain_L_feedback;
    Delay_manager.D_gain_R_feedback_ptr = &D_gain_R_n;
    Delay_manager.Players_Manager_ptr = &Players_Manager;

    // Setup PlayersStatistics
    Players_statistics.Loop_led_set_ptr = &Loop_led_set;
    Players_statistics.Performance_led_set_ptr = &Performance_led_set;

    // Gate
    Gate_out.Reset();

    // DirectSampler and LiveSampler inputs are not used
    MAIN_mixer_out_L.gain(2, 0.0); // Direct Samp
    MAIN_mixer_out_R.gain(2, 0.0); // Live Sampler

    // mutes LINE_IN to MAIN (Audio Board)
    MAIN_mixer_out_L.gain(1, 0.0);
    MAIN_mixer_out_R.gain(1, 0.0);

    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
    // *******************       PSRAM       *********************
    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!

    // PatchCacheManager
    for (auto i = 0; i < PATCH_CACHE_ARRAY_COUNT; ++i)
    {
        PatchCache_Manager.Set_cache_pointer(i, &patch_cache_array[i][0]);
    }

    // CacheCycleFinalizer
    CacheCycle_finalizer.Begin(&Player[0], &PatchCache_Manager, &Audio_tables);

    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
    // *******************        FRAM       **********************
    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
    // I2C n.2 bus inizialization.
    // Bus I2C n.2 is:
    // SCL2: 24
    // SDA2: 25
    Wire2.begin();
    Wire2.setClock(1000000); // Wire2.setClock(400000);

    const byte result = LillaFram.begin();

    if (result == LillaFRAM_2x512::ERROR_0)
    {
        Serial.println(F("FRAM bank check: OK"));
    }
    else
    {
        Serial.print(F("FRAM bank check failed, error: "));
        Serial.println(result);
    }

    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
    // *******************   SHIFTERS DATA   **********************
    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!

    Shifters_manager.Monitor_all_controllers();
    Shifters_manager.Update();

    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
    // *******************   FILE SCANNER   **********************
    // !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
    // Inventory selects external 0.raw when present, otherwise the built-in firmware source.
    // File inventory is built after validating/loading the persistent name registry.

    // Note-to-pitch conversion array
    key_step = 0;
    Calc_pitch_from_note(key_step);
}

FLASHMEM void Reload_system_state(void)
{
    // Reload persistent settings and model data into the running system.
    if (!P_Quiesce_audio_players())
    {
        Serial.println(F("AudioTables reload stopped: players still active"));
        return;
    }

    // Discard capture-session state before reloading persistent metadata.
    Capture_new_patch = -1;
    Capture_target = -1;
    Capture_learn_key = false;
    Capture_learn_note = -1;
    const bool audio_interrupts_enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

    AudioNoInterrupts();
    for (auto &source : Capture_sources)
    {
        source = {};
    }

    PatchCache_Manager.Begin();
    if (audio_interrupts_enabled)
    {
        AudioInterrupts();
    }

    // Block normal startup if the archive is incomplete or unavailable.
    if (Archive.Check_FRAM_archive() != LillaFRAM_2x512::ERROR_0)
    {
        Serial.println(F("FRAM archive unavailable: interrupted restore, invalid header or I/O error. Automatic repair is blocked."));
        Serial.println(F("Place LILLA_CONFIG.fram and its REC files in /RESTORE_FROM_BACKUP. Press Select to retry the complete restore."));
        Display_Storage.FRAM_recovery_popup();
        bool recovered = false;
        while (!recovered)
        {
            Shifters_manager.Update();
            if (Read_pushbutton(EN_PB_Select))
            {
                bool config_error = false;
                recovered = BACKUP_Restore(&config_error);
                if (!config_error)
                {
                    Serial.println(recovered ? F("Configuration and audio restored.") : F("Restore failed. Check the backup files and press Select to retry."));
                }
            }
            delay(10);
        }
    }

    File_scanner.Read_all_file_data();

    // ***************   DIRECT SAMPLING AND VFS   ******************
    // Flash memory dimension MB
    verified_flash_memory_MB = Get_flash_size() / 1048576;

    // Prints Flash chip file list, occupation and available space.
    Print_flash_file_list();

    VFS_packets = VFS_Get_packets();
    DS_VFS_packets = VFS_packets; // Packets dedicated to Direct Sampling; CAN be an ODD value

    DS_First_packet = 0;
    DS_Last_packet = VFS_packets - 1;

    Serial.print(F("At startup there are: "));
    Serial.print(VFS_packets);
    Serial.println(F(" VFS packets (64KB --> 32K 16bit-samples)."));
    VFS_Print_allocation();

    // Free space on flash chip for new .raw files
    Serial.print(F("Flash occupation (kB): "));
    Serial.println(Get_flash_occupation() / 1024);
    Serial.print(F("Flash available for more .raw files (kB): "));
    Serial.println((Get_flash_size() - Get_flash_occupation() - FLASH_FREE_SPACE) / 1024);
    Serial.println();

    // |||||||||||||||||        TOOLS         |||||||||||||||||||
    // Resets all Recording and erase all DS_VFS_Packets
    if (false)
    {
        Serial.println(F("RESET_all_Recording -> SEED_all_Recording"));
        DS_seed_all_Recordings();

        Serial.println(F("RESET_all_Recording -> VFS_Erase_all_Packet"));
        VFS_Erase_all_packets_for_DS();
        Serial.println();
    }

    // |||||||||||||||||       END TOOLS      ||||||||||||||||||||

    ArchivingManager::FRAM_System_repair_report system_repair_report;
    const byte system_repair_result = Archive.Repair_System_in_FRAM(system_repair_report);

    // Stop startup if system-settings repair cannot produce a verified record.
    if (system_repair_result != LillaFRAM_2x512::ERROR_0)
    {
        Serial.print(F("FRAM System repair failed, error "));
        Serial.println(system_repair_result);
        while (true)
        {
            delay(1000);
        }
    }

    Serial.print(F("FRAM System repair: defaulted="));
    Serial.println(system_repair_report.defaulted ? F("yes") : F("no"));

    ArchivingManager::FRAM_Recording_repair_report recording_repair_report;
    const byte recording_repair_result = Archive.Repair_Recordings_in_FRAM(recording_repair_report);

    // Report recording-repair failures before using the allocation metadata.
    if (recording_repair_result != LillaFRAM_2x512::ERROR_0)
    {
        Serial.print(F("FRAM Recording repair failed: Recording "));
        Serial.print(recording_repair_report.failed_id);
        Serial.print(F(", error "));
        Serial.println(recording_repair_result);
        while (true)
        {
            delay(1000);
        }
    }

    Serial.print(F("FRAM Recording repair: cleared Recordings="));
    Serial.println(recording_repair_report.cleared_recordings);

    // Load repaired recording metadata and stop on the first read failure.
    const byte recording_load_result = DS_read_all_Recordings();
    if (recording_load_result != LillaFRAM_2x512::ERROR_0)
    {
        Serial.print(F("FRAM Recording load failed, error "));
        Serial.println(recording_load_result);
        while (true)
        {
            delay(1000);
        }
    }

    // Reclaim orphaned audio and compact the validated recording storage.
    Require_VFS(VFS_Clean_up_VFS());

    // CRC repair also leaves a durable inconsistent marker; cleanup handles every orphan before clearing it.
    Require_VFS(VFS_Defragment());
    DS_update_recordings();

    // Print VFS FAT table
    VFS_Print_FAT();

    // Setup Input Gain
    LINE_IN_amplifier.Set_gain(1.0f);

    // *******************   CORE ARRAYS  ************************
    ArchivingManager::FRAM_Repair_report repair_report;

    const byte repair_result = Archive.Repair_Patch_Sound_in_FRAM(repair_report);

    // Report the metadata repairs performed during startup.
    Serial.print(F("FRAM repair: cleared Patches="));
    Serial.print(repair_report.cleared_patches);
    Serial.print(F(", cleared Sounds="));
    Serial.print(repair_report.cleared_sounds);
    Serial.print(F(", defaulted Sounds="));
    Serial.println(repair_report.defaulted_sounds);

    // Handle a failed patch and Sound repair before loading the model.
    if (repair_result != LillaFRAM_2x512::ERROR_0)
    {
        Serial.print(F("FRAM repair failed: "));
        Serial.print(repair_report.failed_sound ? F("Sound ") : F("Patch "));
        Serial.print(repair_report.failed_id);
        Serial.print(F(", error "));
        Serial.println(repair_result);
        while (true)
        {
            delay(1000);
        }
    }

    P_Delete_all_Patches_and_Sounds();

    // Load CRC-verified patch and Sound metadata into runtime storage.
    uint16_t failed_metadata_id = 0;
    bool failed_sound = false;
    const byte metadata_result = Archive.Load_Patch_Sound_from_FRAM(failed_metadata_id, failed_sound);
    if (metadata_result != LillaFRAM_2x512::ERROR_0)
    {
        Serial.print(F("FRAM metadata load failed: "));
        Serial.print(failed_sound ? F("Sound ") : F("Patch "));
        Serial.print(failed_metadata_id);
        Serial.print(F(", error "));
        Serial.println(metadata_result);
        while (true)
        {
            delay(1000);
        }
    }

    S_Copy_all_Sound_to_Sound_cache_P();
    Serial.println(F("FRAM -> RAM2: 200 Patches and 800 Sounds loaded, CRC verified"));

    byte system_settings_result = Archive.Read_first_octave(first_octave);

    // Read the persisted keyboard scale before applying it to runtime controls.
    uint8_t stored_key_step = 0;
    if (system_settings_result == LillaFRAM_2x512::ERROR_0)
    {
        system_settings_result = Archive.Read_key_step(stored_key_step);
    }

    if (system_settings_result == LillaFRAM_2x512::ERROR_0)
    {
        system_settings_result = CC_Read_all_Sound_gain();
    }
    if (system_settings_result != LillaFRAM_2x512::ERROR_0)
    {
        Serial.print(F("FRAM System settings load failed, error "));
        Serial.println(system_settings_result);
        while (true)
        {
            delay(1000);
        }
    }

    key_step = stored_key_step;
    Calc_pitch_from_note(key_step);

    P_Update_Patches_number(); // aggiorna patches_number (numero di patchi disponibili)
    Patch_id = P_Get_first_Patch_id_existing();

    // *****************      DELAY AND LFO    ********************
    // Delay arrays (FIFO)
    memset(DELAY_fifo_L, 0, sizeof(DELAY_fifo_L));
    memset(DELAY_fifo_R, 0, sizeof(DELAY_fifo_R));

    Serial.print("indirizzo DELAY_fifo_L: ");
    Serial.println((unsigned long)DELAY_fifo_L, HEX);
    Serial.print("decimale: ");
    Serial.println((unsigned long)DELAY_fifo_L);
    Serial.print("indirizzo DELAY_fifo_R: ");
    Serial.println((unsigned long)DELAY_fifo_R, HEX);
    Serial.print("decimale: ");
    Serial.println((unsigned long)DELAY_fifo_R);

    // Delay objects setup
    Delay_L.DELAY_fifo = DELAY_fifo_L;
    Delay_R.DELAY_fifo = DELAY_fifo_R;

    // |||||||||||||||||        TOOLS         |||||||||||||||||||
    if (false)
    {
        Delay_data.samples = 24;
        Delay_data.samples_LR = 0;
        Delay_data.instrument_route = 0b11111111;
        Delay_data.modulation_source = 0;
        Delay_data.modulation_depth = 30;
        Delay_data.modulation_frequency = 12;
        Delay_data.modulation_phase_LR = 0;
        Delay_data.loop_gain = 65;
        Delay_data.lpf_cutoff = LPF_MAX;

        if (Patch_id < PATCHES_MAX)
        {
            D_Save_current_delay();
        }
    }

    // |||||||||||||||||       END TOOLS      ||||||||||||||||||||

    // Restore the selected patch's delay parameters and compressor state.
    Archive.Read_Delay(Patch_id, Delay_data);
    Calc_Delay_values(Delay_data);
    D_Compressor.Set_threshold(Delay_data.compressor_threshold);
    D_Compressor.Reset();

    // Transmits data to Delay objects
    Delay_L.Setup_delay(Delay_values.samples + (Delay_values.samples_LR > 0 ? Delay_values.samples_LR : 0)); // Restore the same signed left offset used by runtime parameter changes.
    Delay_R.Setup_delay(Delay_values.samples - (Delay_values.samples_LR < 0 ? Delay_values.samples_LR : 0)); // Restore the same signed right offset used by runtime parameter changes.
    Delay_L.Set_delay_modulation_source(Delay_values.modulation_source);                                     // 0:none 1:LFO  2:input_1
    Delay_R.Set_delay_modulation_source(Delay_values.modulation_source);                                     // 0:none 1:LFO  2:input_1
    Delay_L.Set_delay_modulation_gain(Delay_values.modulation_depth);
    Delay_R.Set_delay_modulation_gain(Delay_values.modulation_depth);
    D_lpf_L.setLowpass(0, Delay_values.lpf_cutoff_hz, 0.7071);
    D_lpf_R.setLowpass(0, Delay_values.lpf_cutoff_hz, 0.7071);
    D_gain_L_feedback.Set_gain(Delay_values.loop_gain);
    D_gain_R_n.Set_gain(Delay_values.loop_gain);

    Delay_manager.Initialize_LFO();

    // *******************   LIVE SAMPLING  **********************
    LS_stereo = false;
    LS_buffer_dim = (LS_stereo ? LS_CACHE_STEREO_SAMPLES : LS_CACHE_MONO_SAMPLES);

    // Reset the Live Sampler model and shared recording buffer.
    LS_state = EMPTY;
    LS_sound_id = SOUNDS_MAX;
    LS_instrument = 0;
    LS_X_delta = 0;
    LS_X_sample = 0;
    LS_window_width = LS_buffer_dim;
    LS_window_step = LS_window_width / 8;
    LS_XY_lock = true; // LS_X_sample blocked on FIFO; LS_X_delta is useless
    LS_XY_delta = AUDIO_SAMPLE_RATE;
    LS_Y_sample = LS_X_sample + LS_XY_delta;
    LS_X_step = LS_window_width / LS_COMB;
    LS_feedback = 0;
    LS_Reset_buffer();

    // * LPF final filter Output Butterworth filters, 12 db/octave *
    biquad_L.setLowpass(0, 20000, 0.707);
    biquad_R.setLowpass(0, 20000, 0.707);

    // **************            FLAGS            ****************
    display_instrument_volume_flag = false;
    instrument_volume_changed = 0;

    // **************     MIDI CONTROL CHANGE     ****************
    CC_midi_controller = 0;

    // **************  RESOLUTION  DOWNSAMPLING   ****************
    lowpass_flag = false;
    lowpass_direction = false;
    lowpass = LPF_MAX;
    lowpass_target = LPF_MAX;
    display_lowpass_flag = false;
    resolution = 0;   // [0, RES_MAX] 0: risoluzione 16bit
    downsampling = 1; // n. of repeated samples  1 = 44.1ksps

    // *******************    MIDI LOOP   ************************
    LOOP_id = NEW_LOOP;
    LOOP_initial_selection_pending = true;
    LOOP_reset_all_data();

    // *******************    COVER PAGE    **********************
    if (STARTUP_LILLA_COVER && !Startup_initial_cover_shown)
    {
        Display_Startup.Lilla_cover_slow();
    }
    Startup_initial_cover_shown = false;

    // ****************    DEFINE STARTUP MODE     ************
    if (!Startup_mode())
    {
        return;
    }

    // Publish the rebuilt controls together, including recovery entered with the audio IRQ disabled.
    AudioNoInterrupts();
    Midi_reader.Begin();
    Midi_reader.Start();
    Trigger.Start();
    AudioInterrupts();

    delay(20);
}

FLASHMEM bool TEST_Current_Patch_SD_round_trip(void)
{
    // Check that the current patch survives configuration export and import through SD.
    const int test_patch_id = Patch_id;

    Serial.println();
    Serial.println(F("*** PATCH SD ROUND-TRIP TEST ***"));
    Serial.print(F("Patch id: "));
    Serial.println(test_patch_id);

    // Conserva lo stato originale della Patch in uso.
    const Patch_struct Original_Patch = Patch[test_patch_id];

    // 1. Salvataggio su SD
    if (!Archive.Save_Patch_from_RAM_to_SD(test_patch_id))
    {
        PRINT_ERROR(F("TEST FAILED: unable to save Patch"));
        return false;
    }

    Serial.println(F("Patch successfully saved"));

    // 2. Alterazione intenzionale della Patch in RAM.
    // Serve a dimostrare che Resume non è un semplice no-op.
    Patch[test_patch_id].used = !Original_Patch.used;

    // Verify that the round-trip test actually changed the in-memory patch.
    if (Patch[test_patch_id] == Original_Patch)
    {
        PRINT_ERROR(F("TEST FAILED: RAM Patch was not altered"));
        Patch[test_patch_id] = Original_Patch;
        return false;
    }

    Serial.println(F("RAM Patch intentionally altered"));

    // 3. Recupero dalla SD
    const bool resume_success =
        Archive.Resume_Patch_from_SD_to_RAM(test_patch_id);

    if (!resume_success)
    {
        PRINT_ERROR(F("TEST FAILED: unable to resume Patch"));

        // Mantiene invariato lo stato applicativo anche in caso di errore.
        Patch[test_patch_id] = Original_Patch;
        return false;
    }

    // 4. Confronto campo per campo tramite operator==
    const bool data_match = Patch[test_patch_id] == Original_Patch;

    // Ripristino finale garantito.
    // In caso di successo l'assegnazione è ridondante ma innocua.
    Patch[test_patch_id] = Original_Patch;

    // Report a mismatch after restoring the original runtime state.
    if (!data_match)
    {
        PRINT_ERROR(F("TEST FAILED: restored Patch does not match"));
        return false;
    }

    // Report a successful persistent patch round trip.
    Serial.println(F("TEST PASSED: saved and restored Patch match"));
    Serial.println(F("*** END PATCH SD ROUND-TRIP TEST ***"));
    Serial.println();

    return true;
}

void P_Invalidate_file_cache(int file_id)
{
    // Invalidate replaced audio while retaining buffers still referenced by players.
    const bool enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

    AudioNoInterrupts();
    PatchCache_Manager.Invalidate_file(file_id);
    Players_Manager.Refresh_cache_sources();
    if (enabled)
    {
        AudioInterrupts();
    }
}

void P_Invalidate_recording_cache(int recording_id)
{
    // Retire both cached channels before recording data is deleted or replaced.
    const bool enabled = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;

    AudioNoInterrupts();
    PatchCache_Manager.Invalidate_file(FIRST_RECORDING_FILE + 2 * recording_id);
    PatchCache_Manager.Invalidate_file(FIRST_RECORDING_FILE + 2 * recording_id + 1);
    Players_Manager.Refresh_cache_sources();
    if (enabled)
    {
        AudioInterrupts();
    }
}

void P_Service_patch_cache(void) // Coordinate bounded cache loading and own both audio critical sections from the main loop.
{
    // Paused control callbacks indicate metadata replacement; Direct Sampling owns Flash while recording or converting.
    const bool copying_allowed = Trigger.Is_running() && !(Lilla_state == DIRECT_SAMPLING && DS_state != DS_waiting_state);
    if (!copying_allowed || NVIC_IS_ENABLED(IRQ_SOFTWARE) == 0)
    {
        return;
    }

    // Entry requires IRQ_SOFTWARE to be enabled, so each critical-section exit restores that state.
    static constexpr unsigned int CYCLE_TIME_LIMIT = 1700; // Latest permitted copy start within the audio cycle, in microseconds.
    static uint32_t last_cycle = 0;                        // Last audio cycle in which background loading attempted work.
    static uint32_t blocked_since_ms = 0;                  // Start of the current cache-reclamation grace period.
    static uint16_t blocked_mask = 0;                      // Retiring caches currently blocking a pending load.
    PatchCacheManager::CopyJob job;

    AudioNoInterrupts(); // Take a coherent snapshot while the audio callback cannot change player references.
    const uint32_t cycle = audio_update_cycle;

    // loop() can run many times per audio block: allow at most one attempt per block, and skip late attempts.
    // The CYCLE_TIME_LIMIT threshold leaves a conservative margin for up to 512 samples before the next audio deadline.
    if (cycle == last_cycle || audio_update_time_micros > CYCLE_TIME_LIMIT)
    {
        AudioInterrupts();

        return;
    }

    // Reserve at most one cache-copy chunk after releasing unreferenced buffers.
    last_cycle = cycle;
    PatchCache_Manager.Release_unreferenced_caches(Players_Manager.Get_cache_reference_mask()); // Reuse retired buffers only after every player has released them.
    const bool copying = PatchCache_Manager.Prepare_copy(job);                                  // Reserve the next chunk; incomplete files remain unavailable to players.
    const uint16_t reclaim_mask = copying ? 0 : PatchCache_Manager.Get_reclaim_mask();          // Request space only when pending work cannot obtain a free cache.

    // Request fades only when a new set of referenced buffers blocks cache allocation.
    if (reclaim_mask != blocked_mask)
    {
        blocked_mask = reclaim_mask;
        blocked_since_ms = millis(); // Start a new grace period whenever the blocking cache selection changes.
    }

    if (reclaim_mask != 0 && static_cast<uint32_t>(millis() - blocked_since_ms) >= 20u)
    {
        Players_Manager.Fast_stop_players_using_cache(reclaim_mask); // After 20 ms, fade eligible old readers; their buffers are not freed until references disappear.
    }
    if (copying)
    {
        AudioStartUsingSPI(); // Register Flash bus use before allowing audio callbacks to run again.
    }
    AudioInterrupts(); // Perform the Flash transfer outside the audio critical section.

    // Skip the transfer when no chunk is reserved; otherwise read it outside the audio critical section.
    if (!copying)
    {
        return;
    }

    const bool success = LillaSerialFlashFile::Read_audio_samples_background(job.file_id, job.destination, job.first_sample, job.samples); // Subdivide the reserved copy so pending audio runs between short Flash transactions.

    // Release the SPI reservation and publish the completed cache-copy result atomically.
    AudioNoInterrupts();
    AudioStopUsingSPI();                                               // Balance the SPI reservation even when the Flash read fails.
    const bool ready = PatchCache_Manager.Complete_copy(job, success); // Publish only a fully copied file; failed reads leave playback on Flash.

    // Promote matching voices only after their complete audio source is ready in PSRAM.
    if (ready)
    {
        Players_Manager.Refresh_cache_sources(); // Promote current and queued matching voices atomically to the completed PSRAM source.
    }
    AudioInterrupts(); // Restore audio processing
}

FLASHMEM void SET_Prepare_user_audio(void)
{
    // Suspend playback, import user audio and restore the previous audio/MIDI state.
    const bool resume_trigger = Trigger.Is_running();
    const bool resume_midi = Midi_reader.Is_running();
    const bool resume_audio = NVIC_IS_ENABLED(IRQ_SOFTWARE) != 0;
    Trigger.Stop();
    const bool drained = LS_Capture_drain();
    if (drained)
    {
        DisplaySetup::SETUP_show_read_progress(nullptr);
        Serial.println("USER AUDIO: audio and MIDI suspended");

        // Run audio preparation while playback is suspended, then restore the prior audio state.
        AudioNoInterrupts();
        UserAudioImport::Run(SET_WAV_raw_data, SET_AIFF_raw_data, DisplaySetup::SETUP_show_read_progress);
        if (resume_audio)
        {
            AudioInterrupts();
        }
    }
    else
    {
        Serial.println("USER AUDIO: players still active; import not started");
    }
    if (!resume_audio)
    {
        AudioNoInterrupts();
    }
    if (resume_midi)
    {
        Midi_reader.Start();
    }
    else
    {
        Midi_reader.Stop();
    }
    if (resume_trigger)
    {
        Trigger.Start();
    }
    Serial.println("USER AUDIO: previous audio/MIDI state restored");
    Clear_UI_events();
}

FLASHMEM void SET_Show_system_info(void)
{
    // Count cached Flash identities without competing with the audio callback for the SPI bus.
    int audio_files = 0;
    for (int id = 0; id < FIRST_RECORDING_FILE; ++id)
    {
        if (FlashFileRegisterParser::length(id) > 0 && !(id == 0 && FlashFileRegisterParser::Zero_from_firmware()))
        {
            ++audio_files;
        }
    }
    int patches, sounds, saved_recordings;
    if (!Archive.Count_saved_content(patches, sounds, saved_recordings))
    {
        patches = -1;
        sounds = -1;
        saved_recordings = -1;
    }

    // Count canonical saved loop files, excluding backup and temporary files and the unsaved live loop.
    int sd_audio_files = -1;
    int loops = -1;
    if (SD.begin(BUILTIN_SDCARD))
    {
        // Use the same indexed audio library exposed by the Sound page SD browser.
        sd_audio_files = static_cast<int>(SdSoundSource::Catalog_count());

        loops = 0;
        FsFile directory = SD.sdfs.open("/LILLA_PRIVATE/MIDI_LOOPS", O_RDONLY);
        if (directory)
        {
            FsFile file;
            while (file.openNext(&directory, O_RDONLY))
            {
                char name[64];
                file.getName(name, sizeof(name));
                char *extension;
                const long id = strtol(name, &extension, 10);
                char expected[LOOP_FILENAME_SIZE];
                LOOP_Filename_midi_loop(id, expected);
                if (!file.isDirectory() && extension != name && id >= 0 && id < MIDI_LOOP_FILES && strcmp(name, expected) == 0)
                {
                    ++loops;
                }
                file.close();
            }
            directory.close();
        }
    }

    // Keep the audio interrupt running while the user reads the page, then restore the same menu selection.
    Display_Setup.Show_system_info(audio_files, sd_audio_files, saved_recordings, patches, sounds, loops);
    Clear_UI_events();
    while (!Read_pushbutton(EN_PB_Select))
    {
        Shifters_manager.Update();
    }
    Clear_UI_events();
    Display_Setup.SETUP_show_SETUP_page();
    Display_Setup.SETUP_show_frame(SET_menu);
}
