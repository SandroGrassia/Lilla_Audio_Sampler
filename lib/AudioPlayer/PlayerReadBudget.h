/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <cmath>
#include <stdint.h>
#include "PlayerInterpolator.h"
#include "PlayerAntialias.h"
#include "PlaybackProfile.h"

enum class PlayerReadSource : uint8_t { Flash, Psram, Ram }; // Storage classes used by the source-read budget.

namespace PlayerReadBudget
{
constexpr int Live_noclick_samples = 32; // Source samples blended at each Live FWD return, after the attack from A.
constexpr float Limit_us = 1800.0f; // Initial source-read allowance per block; leaves 1100 us of the 2900 us audio cycle for other work and safety margin.
constexpr float Margin = 1.10f; // Initial transfer-model margin, to be validated with the full audio chain on hardware.
constexpr float Maximum_modulation = MAX_PITCH_MODULATION; // Reserve both MIDI bend and full-depth vibrato even before they are used.

struct Plan // Source geometry and worst reachable pitch for one current, pending, or edited voice.
{

    // Actual storage selected by the reader.
    PlayerReadSource source = PlayerReadSource::Flash;

    // Maximum reachable pitch after the source-specific ceiling.
    float pitch = 1.0f;
    int span = 0; // Inclusive A..B source length.

    // NoClick region length, in source samples.
    int crossfade = 0;

    // File loops may require several source segments in one block.
    bool loop = false;

    // Ping-pong uses two raw legs rather than a NoClick segment.
    bool pingpong = false;

    // Sliding file loops read and mix both source endpoints.
    bool dynamic_crossfade = false;

    // Live circular-buffer reads can split at wrap and loop boundaries.
    bool live = false;

    // TONE enables source-domain filtering for upward pitch.
    bool antialias = false;

    // Uncached recordings can reopen Flash packets during a read.
    bool packets = false;
};

float Transfer_us(PlayerReadSource source, uint32_t samples); // Estimate one source transfer; zero samples returns the fixed per-operation cost.

float Estimate(const Plan &plan, uint32_t output_samples); // Reserve source segments, minimum read sizes and interpolation context.
}
