#include "SdSoundSource.h"

/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/
#include "CaptureSources.h"
#include "PatchCacheManager.h"
#include "SharedLiveSampler.h"

uint32_t PatchCacheManager::File_samples(int16_t file_id)
{
    if (SdSoundSource::Is_sd(file_id))
    {
        return SdSoundSource::Samples(file_id);
    }
    const auto *capture = Capture_find(file_id);
    if (capture != nullptr)
    {
        return capture->audio.samples;
    }
    if (file_id < 0 || file_id >= FIRST_LIVE_SAMPLING_FILE)
    {
        return 0;
    }
    if (file_id < FIRST_RECORDING_FILE)
    {
        return FlashFileRegisterParser::length(file_id) / sizeof(int16_t);
    }
    const auto &recording = Recording[(file_id - FIRST_RECORDING_FILE) / 2];
    return recording.consistent && recording.bytes > 0 ? recording.bytes / sizeof(int16_t) : 0;
}

void PatchCacheManager::Begin(void)
{
    SdSoundSource::Unbind_all();
    for (auto &item : cache)
    {
        item = {};
    }
    for (auto &item : required)
    {
        item = {};
    }
    required_count = 0;
    retirement_counter = 0;
    for (uint8_t slot = 0; slot < CAPTURE_SOURCES; ++slot)
    {
        const auto &source = Capture_sources[slot].audio;
        if (source.psram_ptr != nullptr)
        {
            Reserve_capture(slot, source.file_id, source.samples);
        }
    }
}

int16_t *PatchCacheManager::Reserve_capture(uint8_t slot, int16_t file_id, uint32_t samples)
{
    if (samples == 0 || samples > PATCH_CACHE_ARRAY_SAMPLES || cache_pointer[slot] == nullptr)
    {
        return nullptr;
    }
    cache[slot] = {};
    cache[slot].state = Ready;
    cache[slot].file_id = file_id;
    cache[slot].samples = samples;
    cache[slot].copied = samples;
    cache[slot].valid = true;
    return cache_pointer[slot];
}

void PatchCacheManager::Set_cache_pointer(uint8_t cache_id, int16_t *pointer)
{
        cache_pointer[cache_id] = pointer;
}

bool PatchCacheManager::Sd_sources_ready(int patch_id) const
{
    for (const auto &instrument : Patch[patch_id].Instrument)
    {
        if (instrument.used && SdSoundSource::Is_sd(Sound[instrument.sound_id].file) && Get_source(Sound[instrument.sound_id].file).samples == 0)
        {
            return false;
        }
    }
    return true;
}

FLASHMEM void PatchCacheManager::Load_sd_sources(int patch_id)
{
    for (const auto &instrument : Patch[patch_id].Instrument)
    {
        if (!instrument.used)
        {
            continue;
        }
        const int file = Sound[instrument.sound_id].file;
        if (!SdSoundSource::Is_sd(file) || Get_source(file).samples != 0)
        {
            continue;
        }
        if (!SdSoundSource::Prepare(file) || SdSoundSource::Samples(file) > PATCH_CACHE_ARRAY_SAMPLES)
        {
            Serial.printf("SD SOUND: reference %d unavailable\n", file);
            continue;
        }
        bool ready = false;
        for (uint8_t slot = 0; slot < PATCH_CACHE_ARRAY_COUNT; ++slot)
        {
            if (cache[slot].state != Free)
            {
                continue;
            }
            int16_t *destination = Reserve_capture(slot, file, SdSoundSource::Samples(file));
            if (destination != nullptr && SdSoundSource::Load(file, destination))
            {
                SdSoundSource::Bind(file, destination);
                ready = true;
            }
            else
            {
                cache[slot] = {};
            }
            break;
        }
        Serial.printf("SD SOUND: %s: %s\n", SdSoundSource::Name(file), ready ? "PSRAM READY" : "AUDIO FILE UNAVAILABLE");
    }
}

int PatchCacheManager::Find_required(int16_t file_id, uint32_t first_sample, uint32_t samples) const
{
    for (uint8_t i = 0; i < required_count; ++i)
    {
        if (required[i].file_id == file_id && required[i].first_sample == first_sample && required[i].samples == samples)
        {
            return i;
        }
    }
    return -1;
}

int PatchCacheManager::Find_complete(int16_t file_id, uint32_t first_sample, uint32_t samples) const
{
    for (uint8_t i = 0; i < PATCH_CACHE_ARRAY_COUNT; ++i)
    {
        if (cache[i].valid && cache[i].file_id == file_id && cache[i].first_sample == first_sample && cache[i].samples == samples)
        {
            return i;
        }
    }
    return -1;
}

void PatchCacheManager::Retire(uint8_t cache_id)
{
    if (cache[cache_id].state == Ready)
    {
        cache[cache_id].state = Retiring;
        cache[cache_id].retired_order = ++retirement_counter;
    }
}

void PatchCacheManager::Set_required_files(const Preset_struct (&presets)[INSTRUMENTS])
{
    const auto previous = required_count;
    Request old_required[INSTRUMENTS];

    for (uint8_t i = 0; i < previous; ++i)
    {
        old_required[i] = required[i];
    }

    required_count = 0;

    for (const auto &preset : presets)
    {
        if (!preset.active || (preset.file >= FIRST_LIVE_SAMPLING_FILE && !SdSoundSource::Is_sd(preset.file)))
        {
            continue;
        }
        Request request;
        request.file_id = preset.file;
        request.samples = File_samples(preset.file);
        if (preset.file < FIRST_RECORDING_FILE && request.samples > PATCH_CACHE_ARRAY_SAMPLES)
        {
            request.first_sample = preset.A;
            request.samples = preset.B - preset.A + 1;
        }
        if (Find_required(request.file_id, request.first_sample, request.samples) >= 0)
        {
            continue;
        }
        request.failed = request.samples == 0 || request.samples > PATCH_CACHE_ARRAY_SAMPLES;
        for (uint8_t i = 0; i < previous; ++i)
        {
            if (old_required[i].file_id == request.file_id && old_required[i].samples == request.samples && old_required[i].first_sample == request.first_sample)
            {
                request.failed |= old_required[i].failed;
            }
        }
        required[required_count++] = request;
    }

    for (uint8_t i = 0; i < PATCH_CACHE_ARRAY_COUNT; ++i)
    {
        if (Capture_find(cache[i].file_id) != nullptr)
        {
            // Unsaved sources must survive sampler and patch changes.
            continue;
        }

        const int request = Find_required(cache[i].file_id, cache[i].first_sample, cache[i].samples);
        const bool keep = request >= 0 && !required[request].failed && required[request].samples == cache[i].samples;

        if (!keep)
        {
            if (cache[i].state == Loading)
            {
                cache[i] = {};
            }
            else
            {
                Retire(i);
            }
        }
    }

    for (uint8_t i = 0; i < required_count; ++i)
    {
        if (required[i].failed)
        {
            continue;
        }

        const int ready = Find_complete(required[i].file_id, required[i].first_sample, required[i].samples);
        if (ready >= 0)
        {
            cache[ready].state = Ready;
        }
    }
}

AudioFileSource PatchCacheManager::Get_source(int16_t file_id, uint32_t first_sample, uint32_t last_sample) const
{
    const auto *capture = Capture_find(file_id);
    if (capture != nullptr)
    {
        return capture->audio;
    }

    AudioFileSource result;
    result.file_id = file_id;
    result.samples = SdSoundSource::Is_sd(file_id) ? 0 : File_samples(file_id);

    for (uint8_t i = 0; i < PATCH_CACHE_ARRAY_COUNT; ++i)
    {
        if (cache[i].state == Ready && cache[i].valid && cache[i].file_id == file_id && first_sample >= cache[i].first_sample && last_sample < cache[i].first_sample + cache[i].samples)
        {
            result.storage = Psram;
            result.psram_ptr = cache_pointer[i];
            result.samples = cache[i].samples;
            result.first_sample = cache[i].first_sample;
            result.cache_id = i;
            break;
        }
    }
    return result;
}

AudioFileSource PatchCacheManager::Get_slide_source(int16_t file_id, uint32_t first_sample, uint32_t last_sample, int slide) const
{
    if (slide != 0 && file_id < FIRST_RECORDING_FILE)
    {
        const uint32_t samples = File_samples(file_id);
        return Get_source(file_id, 0, samples == 0 ? 0 : samples - 1);
    }
    return Get_source(file_id, first_sample, last_sample);
}

bool PatchCacheManager::Has_pending_copy(void) const
{
    for (uint8_t i = 0; i < required_count; ++i)
    {
        if (!required[i].failed && Find_complete(required[i].file_id, required[i].first_sample, required[i].samples) < 0)
        {
            return true;
        }
    }
    return false;
}

bool PatchCacheManager::Prepare_copy(CopyJob &job)
{
    job = {};
    int selected = -1;
    for (uint8_t i = 0; i < PATCH_CACHE_ARRAY_COUNT; ++i)
    {
        if (cache[i].state == Loading)
        {
            selected = i;
            break;
        }
    }

    if (selected < 0)
    {
        for (uint8_t request = 0; request < required_count; ++request)
        {
            if (required[request].failed || Find_complete(required[request].file_id, required[request].first_sample, required[request].samples) >= 0)
            {
                continue;
            }
            for (uint8_t i = 0; i < PATCH_CACHE_ARRAY_COUNT; ++i)
            {
                if (cache[i].state == Free && cache_pointer[i] != nullptr)
                {
                    selected = i;
                    cache[i] = {};
                    cache[i].state = Loading;
                    cache[i].file_id = required[request].file_id;
                    cache[i].samples = required[request].samples;
                    cache[i].first_sample = required[request].first_sample;
                    break;
                }
            }
            break;
        }
    }

    if (selected < 0)
    {
        return false;
    }

    const auto &item = cache[selected];
    job.cache_id = selected;
    job.file_id = item.file_id;
    job.first_sample = item.first_sample + item.copied;
    const uint32_t remaining = item.samples - item.copied;
    constexpr uint32_t chunk_samples = 4 * AUDIO_BLOCK_SAMPLES;
    job.samples = remaining < chunk_samples ? remaining : chunk_samples;
    job.destination = cache_pointer[selected] + item.copied;
    return true;
}

bool PatchCacheManager::Complete_copy(const CopyJob &job, bool success)
{
    auto &item = cache[job.cache_id];
    if (item.state != Loading || item.file_id != job.file_id || item.first_sample + item.copied != job.first_sample)
    {
        return false;
    }

    if (!success)
    {
        const int request = Find_required(item.file_id, item.first_sample, item.samples);
        if (request >= 0)
        {
            required[request].failed = true;
        }
        item = {};
        return false;
    }

    item.copied += job.samples;
    if (item.copied == item.samples)
    {
        item.valid = true;
        item.state = Ready;
        return true;
    }
    return false;
}

uint16_t PatchCacheManager::Get_reclaim_mask(void) const
{
    bool missing = false;
    for (uint8_t i = 0; i < required_count; ++i)
    {
        missing |= !required[i].failed && Find_complete(required[i].file_id, required[i].first_sample, required[i].samples) < 0;
    }
    if (!missing)
    {
        return 0;
    }

    int oldest = -1;
    for (uint8_t i = 0; i < PATCH_CACHE_ARRAY_COUNT; ++i)
    {
        if (cache[i].state == Free || cache[i].state == Loading)
        {
            return 0;
        }
        if (cache[i].state == Retiring && (oldest < 0 || static_cast<int32_t>(cache[i].retired_order - cache[oldest].retired_order) < 0))
        {
            oldest = i;
        }
    }

    return oldest < 0 ? 0 : static_cast<uint16_t>(1u << oldest);
}

void PatchCacheManager::Invalidate_file(int16_t file_id)
{
    for (uint8_t i = 0; i < PATCH_CACHE_ARRAY_COUNT; ++i)
    {
        if (cache[i].file_id != file_id)
        {
            continue;
        }
        cache[i].valid = false;
        if (cache[i].state == Loading || cache[i].state == Free)
        {
            cache[i] = {};
        }
        else
        {
            Retire(i);
        }
    }

    for (auto &request : required)
    {
        if (request.file_id == file_id)
        {
            request.samples = 0;
            request.failed = true;
        }
    }
}

void PatchCacheManager::Release_unreferenced_caches(uint16_t referenced_cache_mask)
{
    for (uint8_t i = 0; i < PATCH_CACHE_ARRAY_COUNT; ++i)
    {
        if (cache[i].state == Retiring && (referenced_cache_mask & static_cast<uint16_t>(1u << i)) == 0)
        {
            cache[i].state = Free;
        }
    }
}
