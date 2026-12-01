/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

// StereoSampler.h registra sul "virtual file system" (VFS) realizato nella Flash memory

#pragma once

#include <Arduino.h>
#include <AudioStream.h>
#include <SerialFlash.h>
#include <spi_interrupt.h>
#include "SharedSampler.h"
#include "LillaSerialFlash.h"
#include "ArchivingManager.h"
#include "config.h"

class StereoSampler : public AudioStream
{
private:
    void stop(void);

    audio_block_t *inputQueueArray[2] = {nullptr};

    volatile bool recording;
    volatile uint32_t missing_blocks_L = 0;
    volatile uint32_t missing_blocks_R = 0;
    int recording_id = 0;          // equivalent to file_id
    LillaSerialFlashFile Packet_L; // SerialFlashFile Packet_L;
    LillaSerialFlashFile Packet_R; // SerialFlashFile Packet_R;

    bool increment_packets_flag = false;
    bool stereo_flag = false;

    byte RAM_buffer_L[256] = {0}; // contains 1 AUDIO_BLOCK_SAMPLES packets
    byte RAM_buffer_R[256] = {0}; // contains 1 AUDIO_BLOCK_SAMPLES packets
    int16_t *RAM_buffer_L_ptr = (int16_t *)RAM_buffer_L;
    int16_t *RAM_buffer_R_ptr = (int16_t *)RAM_buffer_R;

    int packet_open_L = 0;
    int last_packet_L = 0;
    int packet_open_R = 0;
    int last_packet_R = 0;

    bool attack_gain_flag = false;
    bool decay_gain_flag = false;
    volatile bool book_stop_flag = false;
    int samples_counter = 0;
    static constexpr float Slope_blocks = 3.0;
    static constexpr float F_Slope_samples = Slope_blocks * AUDIO_BLOCK_SAMPLES;
    static constexpr int Slope_samples = Slope_blocks * AUDIO_BLOCK_SAMPLES;
    int countdown_blocks = 0;
    bool countdown_flag = false;

    // riferimenti esterni
    ArchivingManager &Archive;

public:
    StereoSampler(ArchivingManager &Archive) : AudioStream(2, inputQueueArray), Archive(Archive) // input: 0 (Left), 1 (Right)
    {
        Begin();
    }

    virtual void update(void);
    void Begin(void);

    // Main only, audio IRQ enabled; verifies the FRAM marker before capture, returns false on failure; records for 20 ms.
    bool Start(int from_packet, int last_packet, int recording_id_in, bool stereo_in);

    // Main only, with audio interrupts enabled; wait until packet writes have stopped.
    void Stop_and_wait(void);
    bool Is_recording(void);

    // Return the number of missing left-channel recording blocks.
    uint32_t Missing_blocks_left(void) const;

    // Return the number of missing right-channel recording blocks.
    uint32_t Missing_blocks_right(void) const;
};
