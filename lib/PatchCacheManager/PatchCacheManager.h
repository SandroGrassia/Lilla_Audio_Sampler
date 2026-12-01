/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/
#pragma once

#include <Arduino.h>
#include "SharedElements.h"
#include "LillaSerialFlash.h"


class PatchCacheManager
{
public:
    struct CopyJob
    {
        int8_t cache_id = -1;
        int16_t file_id = -1;
        uint32_t first_sample = 0;
        uint16_t samples = 0;
        int16_t *destination = nullptr;
    };

private:
    enum CacheState : uint8_t { Free, Loading, Ready, Retiring };
    struct CacheStruct
    {
        CacheState state = Free;
        int16_t file_id = -1;
        uint32_t first_sample = 0;
        uint32_t samples = 0;
        uint32_t copied = 0;
        uint32_t retired_order = 0;
        bool valid = false;
    };
    struct Request
    {
        int16_t file_id = -1;
        uint32_t first_sample = 0;
        uint32_t samples = 0;
        bool failed = false;
    };
    CacheStruct cache[PATCH_CACHE_ARRAY_COUNT];
    int16_t *cache_pointer[PATCH_CACHE_ARRAY_COUNT] = {};
    Request required[INSTRUMENTS];
    uint8_t required_count = 0;
    uint32_t retirement_counter = 0;

    // Read the complete logical file length from metadata without copying audio.
    static uint32_t File_samples(int16_t file_id);

    // Find an active file-range request, including requests that fall back to Flash.
    int Find_required(int16_t file_id, uint32_t first_sample, uint32_t samples) const;

    // Find reusable, fully copied data that has not been invalidated.
    int Find_complete(int16_t file_id, uint32_t first_sample, uint32_t samples) const;

    // Keep old audio readable until all player references disappear.
    void Retire(uint8_t cache_id);

public:

    // Initialize metadata without accessing external RAM during static construction.
    PatchCacheManager() = default;
    bool Sd_sources_ready(int patch_id) const;

    // Foreground only, after all players have drained and Begin has reset caches.
    FLASHMEM void Load_sd_sources(int patch_id);

    // Attach an allocated PSRAM buffer during setup.
    void Set_cache_pointer(uint8_t cache_id, int16_t *pointer);

    // Invalidate all caches after players have been drained; call with audio interrupts disabled.
    void Begin(void);

    // Caller drains all players and cache readers first.
    int16_t *Reserve_capture(uint8_t slot, int16_t file_id, uint32_t samples);

    // Pin the published file ranges and queue missing data; call with audio interrupts disabled.
    void Set_required_files(const Preset_struct (&presets)[INSTRUMENTS]);

    // Return only complete, pinned data, otherwise select Flash.
    AudioFileSource Get_source(int16_t file_id, uint32_t first_sample = 0, uint32_t last_sample = 0) const;

    // Sliding RAW windows require access to the complete source.
    AudioFileSource Get_slide_source(int16_t file_id, uint32_t first_sample, uint32_t last_sample, int slide) const;

    // Foreground status: queued or loading files, excluding completed and failed requests.
    bool Has_pending_copy(void) const;

    // Reserve one bounded copy operation; call from main with audio interrupts disabled.
    bool Prepare_copy(CopyJob &job);

    // Publish a completed file or discard a failed copy; call with audio interrupts disabled.
    bool Complete_copy(const CopyJob &job, bool success);

    // Select the oldest retiring cache only when a pending file has no free slot.
    uint16_t Get_reclaim_mask(void) const;

    // Prevent reuse after file replacement while preserving existing readers.
    void Invalidate_file(int16_t file_id);

    // Recycle retired buffers after the final audio reader releases them.
    void Release_unreferenced_caches(uint16_t referenced_cache_mask);
};
