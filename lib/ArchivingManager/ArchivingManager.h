/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include "SharedDelay.h"
#include "SharedVFS.h"
#include <SD.h>
#include <FS.h>
#include "config.h"
#include "Functions.h"
#include "GlobalFRAM.h"
#include "LillaFRAM_2x512.h"
#include "FileNameRegistry.h"
#include "InitialSetup.h"

class ArchivingManager
{
private:
#define AUDIO_BOARD_SDCARD 10

    static constexpr size_t PATCH_PATH_SIZE = sizeof("/LILLA_PRIVATE/PATCHES/-2147483648.bin.patch");
    static constexpr size_t PATCH_TEXT_SIZE = sizeof("LILLA_PATCH_1\r\n") + 5 * (2 + 15 * INSTRUMENTS); // Each payload byte uses up to three digits and CRLF.
    FLASHMEM static void Patch_SD_path(char (&path)[PATCH_PATH_SIZE], int patch_id, const char *suffix);
    FLASHMEM static bool Recover_patch_SD(const char *path, const char *backup);
    FLASHMEM size_t Encode_patch_SD(int patch_id, char (&text)[PATCH_TEXT_SIZE]);
    FLASHMEM bool Is_SD_inserted(void);
    FLASHMEM bool Copy_Patch_from_SD_to_RAM(const int patch_id, File &file);
    static constexpr uint16_t FILEHEADER_VERSION = 0;

    struct FileHeader
    {
        uint16_t version;
        uint16_t payloadSize;
    };

    struct alignas(4) FRAM_Instrument_filter_struct // 8 byte
    {
        uint8_t use;
        uint8_t type;
        uint8_t pivot;
        uint8_t resonance;
        uint8_t modulation;
        uint8_t index;
        uint8_t frequency_time;
        uint8_t reserved;
    };

    struct alignas(4) FRAM_Instrument_struct // 16 byte
    {
        uint8_t used;
        uint8_t root_key;
        uint16_t sound_id;
        uint8_t from_note;
        uint8_t to_note;
        uint8_t precedence;
        uint8_t lock;

        FRAM_Instrument_filter_struct Filter;
    };

    struct alignas(4) FRAM_Patch_delay_struct // 28 byte
    {
        uint16_t samples;
        int16_t samples_LR;
        uint16_t modulation_phase_LR;
        uint16_t loop_gain;
        uint8_t instrument_route[INSTRUMENTS];
        uint8_t modulation_source;
        uint8_t modulation_depth;
        uint8_t modulation_frequency;
        uint8_t reserved[9];
    };

    struct alignas(4) FRAM_Patch_struct // 192 byte
    {
        uint8_t used;
        uint8_t instruments;

        // Spazio per futuri metadati di Patch.
        uint8_t reserved[30];
        FRAM_Instrument_struct Instrument[INSTRUMENTS];
        FRAM_Patch_delay_struct Delay;

        // CRC-32/ISO-HDLC of bytes 0..187, written after the payload.
        uint32_t crc32;
    };

    struct alignas(4) FRAM_Sound_struct // 32 byte
    {
        uint32_t A;
        uint32_t B;
        uint16_t file;
        uint16_t Noclick;
        uint8_t used;
        uint8_t mode;
        int8_t pitch;
        int8_t pan;
        uint8_t midi_channel;
        uint8_t attack_type;
        uint8_t attack;
        uint8_t decay;
        uint8_t sustain;
        uint8_t release;
        uint8_t gain;

        // Bytes 0..1 store signed little-endian SLIDE; legacy zero means stationary.
        uint8_t reserved[5];

        // CRC-32/ISO-HDLC of bytes 0..27, written after the payload.
        uint32_t crc32;
    };

    struct alignas(4) FRAM_Recording_struct // 12 byte
    {
        uint16_t first_packet;
        uint16_t packets;
        uint8_t stereo;
        uint8_t consistent;
        uint8_t reserved[2];

        // CRC-32/ISO-HDLC of bytes 0..7, written after the payload.
        uint32_t crc32;
    };

    struct alignas(4) FRAM_Recording_edit_struct
    {
        uint32_t version;
        uint32_t first_sample;
        uint32_t last_sample;
        uint32_t crc32;
    };

    struct alignas(4) FRAM_CC_settings_struct // 16 byte
    {
        uint8_t sound_gain[INSTRUMENTS];
        uint8_t lowpass_filter;

        // Former zero-filled reserved byte: unassigned on existing systems.
        uint8_t line_out_volume;
        uint8_t reserved[6];
    };

    struct alignas(4) FRAM_System_struct // 256 byte
    {
        // Preserve the former playback-profile byte and persisted layout.
        uint8_t reserved_playback;
        int8_t first_octave;
        uint8_t key_step;
        uint8_t reserved_alignment;
        FRAM_CC_settings_struct CC_settings;
        uint8_t reserved[232];

        // CRC-32/ISO-HDLC of bytes 0..251, including CC_settings, written after the payload.
        uint32_t crc32;
    };

    /*

    capacità totale: 131.072 byte (128 KiB);

    Intervallo	    Dimensione	Contenuto
    0x00000–0x000FF	256	        Header
    0x00100–0x096FF	38.400	    200 Patch
    0x09700–0x0FAFF	25.600	    800 Sound
    0x0FB00–0x0FC67	360	        30 Recording
    0x0FC68–0x0FCFF	152	        Allineamento riservato
    0x0FD00–0x0FDFF	256	        System
    0x0FE00–0x0FFFF  512         Reserved
    0x10000–0x14117  16.664      RAW filename registry (two CRC-protected banks)
    0x14118–0x142F7  480         Recording trim indices (version and CRC protected)
    0x142F8–0x1FFFF  48.392      Free

    Names are stored once per RAW identity; Sound.file remains a uint16_t.
    */

    static constexpr uint16_t FRAM_PATCHES = 200;
    static constexpr uint16_t FRAM_SOUNDS = 800;

    static constexpr uint32_t FRAM_HEADER_ADDRESS = 0x00000;
    static constexpr uint32_t FRAM_HEADER_BYTES = 0x00100;

    static constexpr uint32_t FRAM_PATCH_ADDRESS = FRAM_HEADER_ADDRESS + FRAM_HEADER_BYTES; // 0x00100
    static constexpr uint32_t FRAM_PATCH_BYTES = FRAM_PATCHES * sizeof(FRAM_Patch_struct);  // 0x09600

    static constexpr uint32_t FRAM_SOUND_ADDRESS = FRAM_PATCH_ADDRESS + FRAM_PATCH_BYTES; // 0x09700
    static constexpr uint32_t FRAM_SOUND_BYTES = FRAM_SOUNDS * sizeof(FRAM_Sound_struct); // 0x06400

    static constexpr uint32_t FRAM_RECORDING_ADDRESS = FRAM_SOUND_ADDRESS + FRAM_SOUND_BYTES;    // 0x0FB00
    static constexpr uint32_t FRAM_RECORDING_BYTES = RECORDINGS * sizeof(FRAM_Recording_struct); // 0x00168

    static constexpr uint32_t FRAM_SYSTEM_ADDRESS = 0x0FD00;
    static constexpr uint32_t FRAM_SYSTEM_BYTES = sizeof(FRAM_System_struct); // 0x00100

    static constexpr uint32_t FRAM_LEGACY_END_ADDRESS = FRAM_SYSTEM_ADDRESS + FRAM_SYSTEM_BYTES; // 0x0FE00
    static constexpr uint32_t FRAM_RECORDING_EDIT_ADDRESS = FileNameRegistry::END_ADDRESS;
    static constexpr uint32_t FRAM_FIRST_FREE_ADDRESS = FRAM_RECORDING_EDIT_ADDRESS + RECORDINGS * sizeof(FRAM_Recording_edit_struct);
    FLASHMEM byte Migrate_file_registry();

    struct alignas(4) FRAM_Backup_header_struct
    {
        uint8_t magic[8];
        uint16_t version;
        uint16_t header_bytes;
        uint32_t payload_bytes;
        uint32_t payload_crc32;
    };

    static constexpr uint16_t FRAM_BACKUP_VERSION = 6;
    static_assert(sizeof(FRAM_Recording_edit_struct) == 16);

    static_assert(sizeof(FRAM_Patch_struct) == 192);
    static_assert(sizeof(FRAM_Sound_struct) == 32);
    static_assert(offsetof(FRAM_Sound_struct, crc32) == 28);

    static_assert(sizeof(FRAM_Instrument_filter_struct) == 8);
    static_assert(sizeof(FRAM_Instrument_struct) == 16);
    static_assert(sizeof(FRAM_Patch_delay_struct) == 28);
    static_assert(sizeof(FRAM_Recording_struct) == 12);
    static_assert(offsetof(FRAM_Recording_struct, crc32) == 8);
    static_assert(sizeof(FRAM_CC_settings_struct) == 16);
    static_assert(sizeof(FRAM_System_struct) == 256);
    static_assert(offsetof(FRAM_System_struct, key_step) == 2);
    static_assert(offsetof(FRAM_System_struct, CC_settings) == 4);
    static_assert(offsetof(FRAM_System_struct, crc32) == 252);
    static_assert(offsetof(FRAM_Patch_struct, Instrument) == 32);
    static_assert(offsetof(FRAM_Patch_struct, Delay) == 160);
    static_assert(offsetof(FRAM_Patch_struct, crc32) == 188);

    static_assert(FRAM_RECORDING_ADDRESS + FRAM_RECORDING_BYTES <= FRAM_SYSTEM_ADDRESS);
    static_assert(FRAM_FIRST_FREE_ADDRESS <= LillaFRAM_2x512::TOTAL_SIZE);

    uint32_t FRAM_Get_patch_address(uint8_t patch_id);
    uint32_t FRAM_Get_instrument_address(uint8_t patch_id, uint8_t instrument_id);
    uint32_t FRAM_Get_sound_address(uint16_t sound_id);
    uint32_t FRAM_Get_recording_address(uint8_t recording_id);

public:
    ArchivingManager(void) {}

    FLASHMEM bool Count_saved_content(int &patches, int &sounds, int &recordings);

    FLASHMEM byte Save_CC_lowpass_filter(const int CC_lowpass_filter);
    FLASHMEM byte Read_CC_lowpass_filter(uint8_t &CC_lowpass_filter);
    FLASHMEM byte Save_CC_settings(const uint8_t sound_gain[INSTRUMENTS], uint8_t lowpass_filter, uint8_t line_out_volume);
    FLASHMEM byte Read_CC_settings(uint8_t sound_gain[INSTRUMENTS], uint8_t &lowpass_filter, uint8_t &line_out_volume);
    FLASHMEM byte Save_key_step(const uint8_t key_step);
    FLASHMEM byte Read_key_step(uint8_t &key_step);
    FLASHMEM byte Save_CC_Sound_gain(const uint8_t instrument_id, const uint8_t CC_Sg_instrument);
    FLASHMEM byte Read_CC_Sound_gain(const uint8_t instrument_id, uint8_t &CC_Sg_instrument);
    byte Read_Delay(uint8_t patch_id, Delay_data_struct &Delay_data);
    FLASHMEM byte Save_Delay(uint8_t patch_id, const Delay_data_struct &Delay_data);
    FLASHMEM byte Read_first_octave(int8_t &first_octave);
    FLASHMEM byte Save_first_octave(const int8_t first_octave);
    byte Save_Sound(const int sound_id);
    bool Validate_Sound_AB_file_raw(uint32_t sound_id);
    byte Read_Sound(const int sound_id);
    FLASHMEM byte Save_Patch(const int patch_id);
    byte Read_Patch(const int patch_id);
    byte Save_DS_Recording(const int recording);
    byte Read_DS_Recording(const int recording);
    FLASHMEM byte Save_DS_edit(int recording, uint32_t first_sample, uint32_t last_sample);

    // Missing or corrupt edits leave the supplied full-length defaults intact.
    FLASHMEM byte Read_DS_edit(int recording, uint32_t &first_sample, uint32_t &last_sample);
    byte Clear_DS_edit(int recording);
    FLASHMEM bool Copy_Patch_from_RAM_to_SD(const int patch_id);
    FLASHMEM bool Copy_Patch_from_SD_to_RAM(const int patch_id);

    FLASHMEM bool Save_Patch_from_RAM_to_SD(const int patch_id);
    FLASHMEM bool Resume_Patch_from_SD_to_RAM(const int patch_id);

    FLASHMEM byte Factory_reset_FRAM(bool publish_ready = true, bool first_startup = false, bool preserve_setup = false); // Automatic first startup retains its progress checkpoints while clearing new chips.
    FLASHMEM byte Check_FRAM_archive();
    FLASHMEM byte Set_FRAM_archive_state(uint32_t state);
    struct Recording_backup_audio
    {
        uint32_t bytes[2];
        uint32_t crc32[2];
    };
    static_assert(sizeof(Recording_backup_audio) == 16);
    FLASHMEM bool Verify_FRAM_backup(File &file);
    FLASHMEM bool Read_backup_audio(File &file, Recording_backup_audio *audio, VFS_Recording *recordings);
    static constexpr uint32_t RESTORE_IN_PROGRESS = 0x52535452;
    static constexpr uint32_t ARCHIVE_READY = 0x52454144;
    FLASHMEM bool Save_FRAM_backup(File &file, const Recording_backup_audio *audio = nullptr);
    FLASHMEM bool Restore_FRAM_backup(File &file, bool publish_ready = true);
    struct FRAM_Repair_report
    {
        uint16_t cleared_patches = 0;
        uint16_t cleared_sounds = 0;
        uint16_t defaulted_sounds = 0;
        uint16_t failed_id = UINT16_MAX;
        bool failed_sound = false;
    };

    // Startup only, before runtime loading. Repairs FRAM without changing the RAM model.
    FLASHMEM byte Repair_Patch_Sound_in_FRAM(FRAM_Repair_report &report);
    struct FRAM_Recording_repair_report
    {
        uint8_t cleared_recordings = 0;
        uint8_t failed_id = UINT8_MAX;
    };

    // Startup only. CRC-corrupt Recording metadata is replaced with an empty, inconsistent cleanup marker.
    FLASHMEM byte Repair_Recordings_in_FRAM(FRAM_Recording_repair_report &report);
    struct FRAM_System_repair_report
    {
        bool defaulted = false;
    };

    // Startup only. A CRC-corrupt System record is replaced with safe defaults.
    FLASHMEM byte Repair_System_in_FRAM(FRAM_System_repair_report &report);

    // Startup only: clears runtime arrays on failure and reports the failing record ID.
    FLASHMEM byte Load_Patch_Sound_from_FRAM(uint16_t &failed_id, bool &failed_sound);
    static constexpr byte FRAM_ERROR_VERIFY = 13;
    static constexpr byte FRAM_ERROR_SOURCE = 14;
    static constexpr byte FRAM_ERROR_CRC = 12; // Stored Patch or Sound checksum does not match its payload.

    // Patch reads validate the CRC before publishing data; writes calculate and store the CRC last.
    byte FRAM_Write_patch(uint8_t patch_id, const FRAM_Patch_struct &source);
    byte FRAM_Read_patch(uint8_t patch_id, FRAM_Patch_struct &destination);

    // Nested accesses validate the containing Patch; nested writes save it again with a new CRC.
    byte FRAM_Write_instrument(uint8_t patch_id, uint8_t instrument_id, const FRAM_Instrument_struct &source);
    byte FRAM_Read_instrument(uint8_t patch_id, uint8_t instrument_id, FRAM_Instrument_struct &destination);

    byte FRAM_Write_filter(uint8_t patch_id, uint8_t instrument_id, const FRAM_Instrument_filter_struct &source);
    byte FRAM_Read_filter(uint8_t patch_id, uint8_t instrument_id, FRAM_Instrument_filter_struct &destination);

    byte FRAM_Write_delay(uint8_t patch_id, const FRAM_Patch_delay_struct &source);
    byte FRAM_Read_delay(uint8_t patch_id, FRAM_Patch_delay_struct &destination);

    // Sound reads validate the CRC before publishing data; writes calculate and store the CRC last.
    byte FRAM_Write_sound(uint16_t sound_id, const FRAM_Sound_struct &source);
    byte FRAM_Read_sound(uint16_t sound_id, FRAM_Sound_struct &destination);

    byte FRAM_Write_recording(uint8_t recording_id, const FRAM_Recording_struct &source);
    byte FRAM_Read_recording(uint8_t recording_id, FRAM_Recording_struct &destination);

    byte FRAM_Write_CC_settings(const FRAM_CC_settings_struct &source);
    byte FRAM_Read_CC_settings(FRAM_CC_settings_struct &destination);

    byte FRAM_Write_system(const FRAM_System_struct &source);
    byte FRAM_Read_system(FRAM_System_struct &destination);
};
