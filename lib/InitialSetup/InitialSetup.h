/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once
#include <Arduino.h>

// Two verified checkpoints in the reserved FRAM header track first-start progress.
class InitialSetup
{
public:
    enum Phase : uint32_t { InitializeFram, PrepareFlash, ImportFlash, ChooseVfs, CreateVfs, PrepareSd, ConvertSd, Complete };
    struct State
    {
        Phase phase = InitializeFram;
        uint32_t packets = 0;
    };
    static constexpr uint32_t ADDRESS = 32;
    static constexpr uint32_t BANK_BYTES = 20;
    static constexpr uint32_t END_ADDRESS = ADDRESS + 2 * BANK_BYTES;
    FLASHMEM static bool Read(State &state);
    FLASHMEM static bool Save(const State &state);

private:
    struct Record
    {
        uint32_t magic, generation, phase, packets, crc;
    };
    static_assert(sizeof(Record) == BANK_BYTES);
    static int active_bank;
    static uint32_t generation;
    FLASHMEM static uint32_t Checksum(const Record &record);
};
