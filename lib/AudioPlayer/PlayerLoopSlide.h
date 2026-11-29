/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <stdint.h>

class PlayerLoopSlide
{
public:
    struct Segment
    {
        int source;
        int head;
        int weight;
        int count;
    };

    struct Position
    {

        // Fixed-point window origin, including accumulated fractional motion.
        int64_t first;
        int source;
        float fraction;
    };

    void Reset(int first, int last, int crossfade, float step, int source_first, int source_last, bool reverse = false);
    Position Get_position() const;

    // Resize/shift the reached window while retaining the read position where possible.
    void Reframe(const Position &position, int first_delta, int length, int crossfade, float step);

    // Pure lookup, including interpolation history and lookahead across cycles.
    Segment Describe(int offset) const;
    void Advance(float distance);

    // Pitch-compensated samples per cycle; apply at the first crossfade not already rendered.
    void Queue_step(float step);

    // Protect endpoint samples already used by interpolation.
    void Commit_lookahead(int offset);

    // Limit reconstructed context to retained step changes.
    int History(int requested) const;
    float Fraction() const;
    float Phase() const;

private:
    struct Step
    {
        int64_t cycle;
        int64_t first;
        int64_t stride;
        int64_t cycles_to_edge;
    };
    static constexpr int64_t POSITION_SCALE = 1LL << 24; // Retain fractional motion even at large file offsets and across pitch changes.
    static constexpr int STEP_HISTORY = 8; // Geometry only: no per-voice audio buffers.
    Step steps[STEP_HISTORY] = {};
    int step_count = 0;
    int64_t rendered_until = -1;
    int span = 0;
    int overlap = 0;

    // Playback direction; signed steps always follow source coordinates.
    bool reverse = false;
    int minimum = 0;
    int maximum = 0;
    int64_t cursor = 0;
    float fraction = 0.0f;
    Step Make_step(int64_t cycle, int64_t first, int64_t stride) const;
    int64_t Window_position(int64_t cycle) const;
    int Window(int64_t cycle) const;
};
