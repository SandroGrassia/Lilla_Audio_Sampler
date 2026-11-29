/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <SD.h>

class SdStorage
{
public:

    // Initialize SD and migrate/hide an existing firmware directory before opening files.
    FLASHMEM static bool Begin();

    // Create and hide the firmware directory on an initialized SD with no open files.
    FLASHMEM static bool Ensure();
private:

    // Update and verify only the directory attributes, then remount to discard stale caches.
    FLASHMEM static bool Hide();

    // Validate a directory entry set and add Hidden/System while preserving other metadata.
    static bool Hide_entry(uint8_t *entry, size_t bytes, bool exfat);
};
