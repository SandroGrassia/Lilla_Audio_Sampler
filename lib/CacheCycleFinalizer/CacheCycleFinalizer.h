/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include <AudioStream.h>
#include "config.h"
#include "SharedElements.h"

class AudioPlayer;
class PatchCacheManager;
class AudioTables;

class CacheCycleFinalizer : public AudioStream
{
private:
    AudioPlayer *players = nullptr;
    PatchCacheManager *cache_manager = nullptr;
    AudioTables *audio_tables = nullptr;

public:
    CacheCycleFinalizer() : AudioStream(0, nullptr) {}

    // Connect the players and resource owners for end-of-cycle reclamation.
    void Begin(AudioPlayer *players_ptr, PatchCacheManager *cache_manager_ptr, AudioTables *audio_tables_ptr = nullptr);
    virtual void update();
};
