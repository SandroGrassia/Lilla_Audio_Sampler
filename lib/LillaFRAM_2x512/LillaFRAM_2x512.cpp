/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

/**************************************************************************
 * Derived from FRAM_MB85RC_I2C by SOSAndroid.fr (E. Ha.).
 * Adapted for LILLA Audio Sampler to manage n.2 MB85RC512V devices as a
 * single linear address space.
 *
 * Distributed under the BSD License reproduced in FRAM_MB85RC_I2C.h.
 * Copyright (c) 2013, SOSAndroid.fr (E. Ha.). All rights reserved.
 **************************************************************************/

#include "LillaFRAM_2x512.h"

byte LillaFRAM_2x512::begin()
{
    return checkDevice();
}

byte LillaFRAM_2x512::checkDevice(void)
{
    for (uint8_t chip = 0; chip < FRAM_CHIPS; ++chip)
    {
        uint16_t currentManufacturer = 0;
        uint16_t currentDensityCode = 0;
        const byte result = verifyDeviceID(FIRST_I2C_ADDRESS + chip, currentManufacturer, currentDensityCode);
        if (result != ERROR_0 || currentManufacturer != FRAM_MANUFACTURER_ID || currentDensityCode != FRAM_DENSITY_CODE)
        {
            return ERROR_7;
        }
    }
    return ERROR_0;
}

bool LillaFRAM_2x512::validRange(uint32_t framAddr, uint32_t items)
{
    return items != 0 && framAddr < TOTAL_SIZE && items <= (TOTAL_SIZE - framAddr);
}

uint8_t LillaFRAM_2x512::chipAddress(uint32_t framAddr)
{
    return FIRST_I2C_ADDRESS + static_cast<uint8_t>(framAddr / FRAM_CHIP_SIZE);
}

uint16_t LillaFRAM_2x512::localAddress(uint32_t framAddr)
{
    return static_cast<uint16_t>(framAddr % FRAM_CHIP_SIZE);
}

uint8_t LillaFRAM_2x512::transferSize(uint32_t address, uint32_t remaining)
{
    // Keep the address and payload within Wire2's buffer and within one FRAM chip.
    constexpr uint32_t payload = 128;
    static_assert(payload + 2 <= BUFFER_LENGTH);
    const uint32_t inChip = FRAM_CHIP_SIZE - localAddress(address);
    const uint32_t count = remaining < inChip ? remaining : inChip;
    return static_cast<uint8_t>(count < payload ? count : payload);
}

void LillaFRAM_2x512::beginAddressTransmission(uint32_t framAddr)
{
    const uint16_t address = localAddress(framAddr);
    Wire2.beginTransmission(chipAddress(framAddr));
    Wire2.write(static_cast<uint8_t>(address >> 8));
    Wire2.write(static_cast<uint8_t>(address & 0xFF));
}

byte LillaFRAM_2x512::writeArray(uint32_t framAddr, uint32_t items, uint8_t values[])
{
    if (items == 0)
    {
        return ERROR_8;
    }
    if (!validRange(framAddr, items))
    {
        return ERROR_11;
    }

    // Advance only after the current bus transaction succeeds.
    for (uint32_t offset = 0; offset < items;)
    {
        const uint32_t address = framAddr + offset;
        const uint8_t chunk = transferSize(address, items - offset);

        beginAddressTransmission(address);
        if (Wire2.write(values + offset, chunk) != chunk)
        {
            return ERROR_1;
        }

        const byte result = Wire2.endTransmission();
        if (result != ERROR_0)
        {
            return result;
        }

        offset += chunk;
    }

    return ERROR_0;
}

byte LillaFRAM_2x512::readArray(uint32_t framAddr, uint32_t items, uint8_t values[])
{
    if (items == 0)
    {
        return ERROR_8;
    }

    if (!validRange(framAddr, items))
    {
        return ERROR_11;
    }

    // Advance only after the current bus transaction succeeds.
    for (uint32_t offset = 0; offset < items;)
    {
        const uint32_t address = framAddr + offset;
        const uint8_t chunk = transferSize(address, items - offset);

        beginAddressTransmission(address);
        byte result = Wire2.endTransmission();

        if (result != ERROR_0)
        {
            return result;
        }

        const uint8_t received = Wire2.requestFrom(chipAddress(address), chunk);

        if (received != chunk)
        {
            return ERROR_4;
        }

        for (uint16_t i = 0; i < chunk; ++i)
        {
            values[offset + i] = static_cast<uint8_t>(Wire2.read());
        }

        offset += chunk;
    }

    return ERROR_0;
}

byte LillaFRAM_2x512::writeByte(uint32_t framAddr, uint8_t value)
{
    return writeArray(framAddr, 1, &value);
}

byte LillaFRAM_2x512::readByte(uint32_t framAddr, uint8_t *value)
{
    return readArray(framAddr, 1, value);
}

byte LillaFRAM_2x512::verifyDeviceID(uint8_t address, uint16_t &manufacturerId, uint16_t &densityCode)
{
    uint8_t buffer[3] = {0, 0, 0};

    Wire2.beginTransmission(FRAM_DEVICE_ID_RESERVED_SLAVE_ID >> 1);
    Wire2.write(static_cast<byte>(address << 1));
    byte result = Wire2.endTransmission(false);
    if (result != ERROR_0)
    {
        return result;
    }

    const uint8_t received = Wire2.requestFrom(FRAM_DEVICE_ID_RESERVED_SLAVE_ID >> 1, 3);
    if (received != 3)
    {
        return ERROR_4;
    }

    for (uint8_t i = 0; i < 3; ++i)
    {
        buffer[i] = static_cast<uint8_t>(Wire2.read());
    }

    manufacturerId = static_cast<uint16_t>((buffer[0] << 4) | (buffer[1] >> 4));
    densityCode = static_cast<uint16_t>(buffer[1] & 0x0F);
    return ERROR_0;
}

void LillaFRAM_2x512::Destructive_Fram_Test(const uint8_t writevalue)
{
    Serial.println("ArchivingManager::Destructive_Fram_Test(void) - start - first 1000 byte of each chip are written.");

    bool chipPresent[FRAM_CHIPS] = {false};

    // Verifica la presenza di ciascun chip
    for (uint8_t chip = 0; chip < FRAM_CHIPS; ++chip)
    {
        const uint8_t i2cAddress = LillaFRAM_2x512::FIRST_I2C_ADDRESS + chip;

        Wire2.beginTransmission(i2cAddress);
        chipPresent[chip] = (Wire2.endTransmission() == 0);

        Serial.print(F("FRAM "));
        Serial.print(chip);
        Serial.print(F(" at I2C address 0x"));
        Serial.print(i2cAddress, HEX);
        Serial.println(chipPresent[chip] ? F(": PRESENT") : F(": NOT PRESENT"));
    }

    // Test dei primi 1000 indirizzi di ciascun chip
    for (uint8_t chip = 0; chip < FRAM_CHIPS; ++chip)
    {
        if (!chipPresent[chip])
        {
            continue;
        }

        const uint32_t chipBaseAddress = static_cast<uint32_t>(chip) * FRAM_CHIP_SIZE;

        for (uint16_t localAddress = 0; localAddress < 1000; ++localAddress)
        {
            const uint32_t globalAddress = chipBaseAddress + localAddress;
            const byte writeResult = writeByte(globalAddress, writevalue);

            if (writeResult != LillaFRAM_2x512::ERROR_0)
            {
                Serial.print(F("WRITE error on FRAM "));
                Serial.print(chip);
                Serial.print(F(", global location: "));
                Serial.println(globalAddress);
                continue;
            }

            uint8_t readvalue = 0;
            const byte readResult = readByte(globalAddress, &readvalue);

            if (readResult != LillaFRAM_2x512::ERROR_0)
            {
                Serial.print(F("READ error on FRAM "));
                Serial.print(chip);
                Serial.print(F(", global location: "));
                Serial.println(globalAddress);
                continue;
            }

            if (writevalue != readvalue)
            {
                Serial.print(F("NOT corresponding value on FRAM "));
                Serial.print(chip);
                Serial.print(F(", global location: "));
                Serial.println(globalAddress);
            }
        }

        Serial.print("Chip n.");
        Serial.print(chip);
        Serial.println("- Test done.");
    }
}
