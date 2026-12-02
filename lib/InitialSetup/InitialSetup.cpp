/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "InitialSetup.h"
#include "GlobalFRAM.h"
#include <cstring>

int InitialSetup::active_bank = -1;
uint32_t InitialSetup::generation = 0;

FLASHMEM uint32_t InitialSetup::Checksum(const Record &record)
{

    // Protect the phase and confirmed VFS allocation with CRC-32.
    uint32_t crc = 0xffffffffu;
    const auto *bytes = reinterpret_cast<const uint8_t *>(&record);
    for (uint32_t i = 0; i < BANK_BYTES - 4; ++i)
    {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; ++bit)
        {
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
        }
    }
    return crc ^ 0xffffffffu;

}

FLASHMEM bool InitialSetup::Read(State &state)
{

    // Read both checkpoints before choosing the newest complete write.
    active_bank = -1;
    generation = 0;
    for (int bank = 0; bank < 2; ++bank)
    {
        Record record{};
        if (LillaFram.readArray(ADDRESS + bank * BANK_BYTES, sizeof(record), reinterpret_cast<uint8_t *>(&record)) != LillaFRAM_2x512::ERROR_0)
        {
            return false;
        }
        if (record.magic == 0x4c494e49 && record.phase <= Complete && record.packets <= 512 && record.crc == Checksum(record) && (active_bank < 0 || static_cast<int32_t>(record.generation - generation) > 0))
        {
            active_bank = bank;
            generation = record.generation;
            state = {static_cast<Phase>(record.phase), record.packets};
        }
    }
    if (active_bank >= 0)
    {
        return true;
    }

    // An existing archive belongs to normal startup/recovery, never to automatic destructive setup.
    uint32_t magic = 0;
    if (LillaFram.readArray(0, sizeof(magic), reinterpret_cast<uint8_t *>(&magic)) != LillaFRAM_2x512::ERROR_0)
    {
        return false;
    }
    state = {magic == 0x4c465241 ? Complete : InitializeFram, 0};
    return true;

}

FLASHMEM bool InitialSetup::Save(const State &state)
{

    // Publish the inactive copy last, preserving the previous checkpoint on interruption.
    const int target = active_bank == 0 ? 1 : 0;
    const uint32_t address = ADDRESS + target * BANK_BYTES;
    Record record{0x4c494e49, generation + 1, state.phase, state.packets, 0};
    record.crc = Checksum(record);
    uint32_t invalid = 0;
    if (LillaFram.writeArray(address, sizeof(invalid), reinterpret_cast<uint8_t *>(&invalid)) != LillaFRAM_2x512::ERROR_0 || LillaFram.writeArray(address + 4, sizeof(record) - 4, reinterpret_cast<uint8_t *>(&record) + 4) != LillaFRAM_2x512::ERROR_0 || LillaFram.writeArray(address, 4, reinterpret_cast<uint8_t *>(&record)) != LillaFRAM_2x512::ERROR_0)
    {
        return false;
    }

    // Confirm the written checkpoint before allowing the next setup phase to run.
    Record actual{};
    if (LillaFram.readArray(address, sizeof(actual), reinterpret_cast<uint8_t *>(&actual)) != LillaFRAM_2x512::ERROR_0 || memcmp(&record, &actual, sizeof(record)) != 0)
    {
        return false;
    }
    active_bank = target;
    generation = record.generation;
    return true;

}
