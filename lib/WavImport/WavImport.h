/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <SD.h>

class WavImport
{
public:
    struct Info // Validated source layout and mono 44100 Hz output size.
    {

        // Input offset, frame count, sample rate and converted byte count.
        uint32_t offset = 0, frames = 0, rate = 0, bytes = 0;
        uint16_t encoding = 0, channels = 0, bits = 0, alignment = 0; // Validated input sample representation.
    };

    // Allocate conversion buffers only when opened.
    WavImport() = default;
    FLASHMEM ~WavImport(); // Release offline conversion buffers.

    // Keep ownership of decoder buffers unique.
    WavImport(const WavImport &) = delete;

    // Prevent shared ownership of decoder buffers.
    WavImport &operator=(const WavImport &) = delete;

    // Validate PCM/float WAV chunks, including the known RIFF +4 discrepancy.
    FLASHMEM static bool Inspect(File &file, Info &info);

    // Prepare streaming conversion to mono 16-bit 44100 Hz.
    FLASHMEM bool Open(File &file, uint32_t &bytes, uint16_t &channels);

    // Read the next requested output frames.
    FLASHMEM bool Read(int16_t *samples, uint32_t frames);
private:

    // Heap-backed input history and resampling state.
    struct State;

    // Exclusive conversion state, absent until Open.
    State *state = nullptr;

    // Handle short reads and reject failed or truncated input.
    FLASHMEM static bool Read_exact(File &file, void *destination, uint32_t bytes);

    // Decode up to four little-endian bytes.
    FLASHMEM static uint32_t Little(const uint8_t *bytes, uint32_t count);

    // Build a bounded polyphase antialias filter.
    FLASHMEM bool Prepare_filter();

    // Decode and mix input through the requested frame.
    FLASHMEM bool Fill_history(uint32_t last);
};
