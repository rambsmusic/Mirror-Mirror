#include "mm/Listen.h"

#include <algorithm>
#include <cmath>

namespace mm
{

namespace
{
    constexpr double pi = 3.14159265358979323846;
    constexpr double fadeMs = 25.0;

    std::array<float, 4> matrixFor (ListenMode mode) noexcept
    {
        switch (mode)
        {
            case ListenMode::mono:
            case ListenMode::mid:  return { 0.5f, 0.5f, 0.5f, 0.5f };
            case ListenMode::side: return { 0.5f, -0.5f, 0.5f, -0.5f }; // (L-R)/2 from both speakers
            case ListenMode::stereo:
            default:               return { 1.0f, 0.0f, 0.0f, 1.0f };
        }
    }

    float moveTowards (float value, float goal, float step) noexcept
    {
        return value < goal ? std::min (goal, value + step) : std::max (goal, value - step);
    }
}

void ListenProcessor::prepare (double sampleRate)
{
    const double q[] = { 0.541196100146197, 1.3065629648763766 }; // 4th-order Butterworth

    for (int b = 0; b < numBands; ++b)
        for (int edge = 0; edge < 2; ++edge)
        {
            // The lowest band has no low cut and the highest no high cut.
            if ((edge == 0 && b == 0) || (edge == 1 && b == numBands - 1))
                continue;

            const double k = std::tan (pi * std::min (bandEdges[(size_t) (b + edge)], 0.45 * sampleRate) / sampleRate);
            for (int i = 0; i < 2; ++i)
            {
                auto& f = filters[(size_t) b][(size_t) (edge * 2 + i)];
                const double norm = 1.0 / (1.0 + k / q[i] + k * k);
                f.b0 = edge == 0 ? norm : k * k * norm;
                f.b1 = edge == 0 ? -2.0 * norm : 2.0 * k * k * norm;
                f.b2 = f.b0;
                f.a1 = 2.0 * (k * k - 1.0) * norm;
                f.a2 = (1.0 - k / q[i] + k * k) * norm;
            }
        }

    step = (float) (1.0 / std::max (1.0, sampleRate * fadeMs / 1000.0));
    reset();
}

void ListenProcessor::reset() noexcept
{
    current = {};
    previous = {};
    bandFade = 1.0f;
    matrix = matrixFor (ListenMode::stereo);
}

void ListenProcessor::run (Path& path, double& l, double& r) const noexcept
{
    if (path.band == allBands)
        return;

    const auto& filter = filters[(size_t) path.band];
    double x[2] = { l, r };

    for (size_t i = 0; i < filter.size(); ++i)
    {
        const auto& f = filter[i];
        auto& s = path.state[i];
        for (int c = 0; c < 2; ++c)
        {
            const double y = f.b0 * x[c] + s.s1[c];
            s.s1[c] = f.b1 * x[c] - f.a1 * y + s.s2[c];
            s.s2[c] = f.b2 * x[c] - f.a2 * y;
            x[c] = y;
        }
    }

    l = x[0];
    r = x[1];
}

void ListenProcessor::process (float* left, float* right, int numSamples, ListenMode mode, int band) noexcept
{
    if (band < 0 || band >= numBands)
        band = allBands;

    const auto goal = matrixFor (mode);

    // Start a crossfade to the new band. One at a time: a change during a fade waits for it.
    if (band != current.band && bandFade >= 1.0f)
    {
        previous = current;
        current = {};
        current.band = band;
        bandFade = 0.0f;
    }

    if (bandFade >= 1.0f && current.band == allBands && mode == ListenMode::stereo && matrix == goal)
        return;

    for (int i = 0; i < numSamples; ++i)
    {
        for (size_t m = 0; m < matrix.size(); ++m)
            matrix[m] = moveTowards (matrix[m], goal[m], step);

        const double l = matrix[0] * left[i] + matrix[1] * right[i];
        const double r = matrix[2] * left[i] + matrix[3] * right[i];

        double newL = l, newR = r;
        run (current, newL, newR);

        if (bandFade < 1.0f)
        {
            double oldL = l, oldR = r;
            run (previous, oldL, oldR);
            bandFade = std::min (1.0f, bandFade + step);
            newL = oldL + (newL - oldL) * bandFade;
            newR = oldR + (newR - oldR) * bandFade;
        }

        left[i] = (float) newL;
        right[i] = (float) newR;
    }
}

} // namespace mm
