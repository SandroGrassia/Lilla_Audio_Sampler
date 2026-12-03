 /*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include <SerialFlash.h>
#include "SharedElements.h"
#include "SharedVFS.h"
#include "config.h"

class LillaSerialFlashFile : public SerialFlashFile
{
    bool firmware_source = false;

    // Questa classe estende SerialFlashFile includendo un metodo per per l'apertura rapida (fast_open)
    // di un oggetto (rawfile). Utilizzo:
    // Lilla_SerialFlashFile rawfile;
    // rawfile.fast_open(id_file);
    //
    // Per ridefinire l'oggetto come SerialFlashFile:
    // SerialFlashFile rawfile1 = rawfile;

public:
    LillaSerialFlashFile(void) : SerialFlashFile() {} // Costruttore che chiama il costruttore della classe base

    // funzione di apertura da usare al posto di SerialFlash.open(nome_file)
    void fast_open(int id_file);
    void packet_fast_open(int id_packet);

    // Return whether built-in audio or an external Flash file is available.
    operator bool();

    // Read external audio or the built-in 0.raw without creating an external file.
    uint32_t read(void *buffer, uint32_t bytes);

    // Read the requested Flash samples completely; the caller provides buffer capacity and protects shared SPI access.
    static bool Read_audio_samples(int file_id, int16_t *destination, int first_sample, int samples_count);

    // Main-loop reads: reserve SPI before audio can start and release the bus after each block-sized transfer.
    static bool Read_audio_samples_background(int file_id, int16_t *destination, int first_sample, int samples_count);
};

class FlashFileRegisterParser
{
    // questa classe contiene il database utilizzato da Lilla_SerialFlashFile::fast_open
private:
    static uint32_t address_array[RAW_FILES + PACKETS];
    static uint32_t length_array[RAW_FILES + PACKETS];
    static uint16_t dirindex_array[RAW_FILES + PACKETS];
    static bool zero_from_firmware;

public:
    static void Read_all_file_data();
    static uint32_t address(int id_file);
    static uint32_t length(int id_file);
    static uint16_t dirindex(int id_file);

    // Return whether file zero uses the built-in firmware samples.
    static bool Zero_from_firmware(void);
};
