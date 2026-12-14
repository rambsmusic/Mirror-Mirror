#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace mm
{

/**
    Click-free switching between several audio sources.

    Every source has its own gain that moves in a straight line towards 1 (selected) or
    0 (not selected) at a fixed speed. Because each gain only ever moves smoothly, any
    sequence of switches, however fast, never makes a jump in the output.

    All methods are real-time safe.
*/
template <int NumSources>
class SourceFader
{
public:
    void prepare (double sampleRate, double fadeMs) noexcept
    {
        const double samples = std::max (1.0, sampleRate * fadeMs / 1000.0);
        step = (float) (1.0 / samples);
        snapTo (target);
    }

    /** Chooses the source to fade towards. */
    void select (int source) noexcept
    {
        target = std::clamp (source, 0, NumSources - 1);
    }

    /** Jumps straight to a source (no fade). */
    void snapTo (int source) noexcept
    {
        target = std::clamp (source, 0, NumSources - 1);
        for (int s = 0; s < NumSources; ++s)
            gains[(size_t) s] = s == target ? 1.0f : 0.0f;
    }

    int getTarget() const noexcept { return target; }

    /** Current gain of a source (the value used for the next sample). */
    float getGain (int source) const noexcept { return gains[(size_t) source]; }

    /** True if this source is (still) audible. */
    bool isActive (int source) const noexcept { return gains[(size_t) source] > 0.0f; }

    /** True while any gain is still moving. */
    bool isFading() const noexcept
    {
        for (int s = 0; s < NumSources; ++s)
            if (gains[(size_t) s] != (s == target ? 1.0f : 0.0f))
                return true;
        return false;
    }

    /**
        Fills `out` with the gain of `source` for the next numSamples samples and
        advances it. Call once per source per block, with the same numSamples.
    */
    void render (int source, float* out, int numSamples) noexcept
    {
        float g = gains[(size_t) source];
        const float goal = source == target ? 1.0f : 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            if (g < goal)      g = std::min (goal, g + step);
            else if (g > goal) g = std::max (goal, g - step);
            out[i] = g;
        }

        gains[(size_t) source] = g;
    }

    /** Advances a source that is not being rendered this block (keeps all gains in step). */
    void skip (int source, int numSamples) noexcept
    {
        float& g = gains[(size_t) source];
        const float goal = source == target ? 1.0f : 0.0f;
        const float move = step * (float) numSamples;
        g = g < goal ? std::min (goal, g + move) : std::max (goal, g - move);
    }

private:
    std::array<float, (size_t) NumSources> gains {};
    float step = 1.0f / 1000.0f;
    int target = 0;
};

/** A gain that glides to new values instead of jumping (used for loudness matching). */
class SmoothedGain
{
public:
    void prepare (double sampleRate, double glideMs) noexcept
    {
        coefficient = (float) (1.0 - std::exp (-1.0 / std::max (1.0, sampleRate * glideMs / 1000.0)));
    }

    void setTarget (float linearGain) noexcept { target = linearGain; }
    void snap (float linearGain) noexcept      { target = current = linearGain; }
    float getCurrent() const noexcept          { return current; }

    /** Writes the gliding gain for the next numSamples samples into `out`. */
    void render (float* out, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            current += (target - current) * coefficient;
            out[i] = current;
        }
    }

private:
    float coefficient = 0.001f;
    float current = 1.0f;
    float target = 1.0f;
};

} // namespace mm
