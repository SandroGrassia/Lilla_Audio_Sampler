/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#include "PlayerReadBudget.h"

float PlayerReadBudget::Transfer_us(PlayerReadSource source, uint32_t samples)
{
    return source == PlayerReadSource::Flash ? 2.2526f + 0.385575f * samples : (source == PlayerReadSource::Psram ? 0.4655f + 0.059608f * samples : 0.1165f + 0.006258f * samples);
}

float PlayerReadBudget::Estimate(const Plan &plan, uint32_t output_samples)
{

    // Reserve source segments, minimum read sizes and interpolation context.
    if (!std::isfinite(plan.pitch) || plan.pitch <= 0.0f || plan.span <= 0)
    {
        return INFINITY;
    }

    // Fractional starting positions can require both interpolation neighbours.
    float extent = std::ceil((output_samples - 1u) * plan.pitch) + 2.0f;
    const float filtered_extent = plan.antialias && plan.pitch > 1.0f ? extent + PlayerAntialias::History(plan.pitch) : std::ceil((output_samples - 1u) * std::fmin(plan.pitch, 1.0f)) + PlayerInterpolator::Taps;

    // Include IIR source history or the low-pitch FIR neighbours.
    extent = std::fmax(extent, filtered_extent);
    if (extent > PlayerAntialias::Basket_capacity)
    {
        return INFINITY;
    }

    // Upper bound for source samples in this harvest.
    const uint32_t samples = static_cast<uint32_t>(extent);

    // Long windows split into individually calibrated transfers.
    uint32_t operations = samples > 4500u ? 2u : 1u;
    if (plan.source != PlayerReadSource::Ram && plan.loop)
    {

        // Playback period of a file loop.
        const int period = plan.pingpong ? 2 * (plan.span - 1) : plan.span - plan.crossfade;
        if (period <= 0 || plan.crossfade < 0 || plan.crossfade > plan.span / 2)
        {
            return INFINITY;
        }

        // Include a partially covered period at each end.
        operations = (plan.pingpong ? 2u : 3u) * (samples / static_cast<uint32_t>(period) + 2u);
    }
    if (plan.live)
    {

        // Each logical live segment may wrap the circular buffer.
        operations *= 2u;
        if (plan.crossfade > 0)
        {

            // Mixed segments read both current PSRAM endpoints.
            operations *= 2u;
        }
    }
    if (plan.dynamic_crossfade && plan.crossfade > 0)
    {

        // Blend chunks use a shared 32-sample scratch buffer.
        operations += 2u * (samples / 32u + 2u);
    }
    if (plan.packets)
    {

        // At most two 64 KiB packets for each bounded logical segment.
        operations *= 2u;
    }

    // Nine extra samples per operation bound the model's minimum of ten.
    float cost = Transfer_us(plan.source, samples + 9u * operations) + (operations - 1u) * Transfer_us(plan.source, 0);
    if (plan.source == PlayerReadSource::Ram)
    {

        // Initial allowance for scalar/modulo wavetable assembly beyond the memcpy calibration.
        cost += 0.01f * samples;
    }
    else if (plan.crossfade > 0)
    {

        // Charging a full RAM span as well safely covers every possible NoClick split.
        cost += Transfer_us(PlayerReadSource::Ram, samples + 9u * operations) + (operations - 1u) * Transfer_us(PlayerReadSource::Ram, 0);
        if (plan.live || plan.dynamic_crossfade)
        {

            // Reserve the second endpoint and its linear blend.
            cost += Transfer_us(plan.source, samples) + 0.05f * samples;
        }
    }
    if (plan.packets)
    {

        // Initial packet-open allowance; not included in the seek/read calibration.
        cost += 40.0f * operations;
    }
    if (plan.antialias && plan.pitch > 1.0f)
    {

        // Initial IIR CPU allowance (60 cycles/source sample at 600 MHz), including context; validate on hardware.
        cost += 0.10f * samples + 8.0f;
    }
    return cost * Margin;

}
