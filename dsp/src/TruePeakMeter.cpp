#include "mm/TruePeakMeter.h"

#include <algorithm>
#include <cmath>

namespace mm
{

namespace
{
    constexpr double pi = 3.14159265358979323846;

    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 50; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
            if (term < sum * 1.0e-12)
                break;
        }
        return sum;
    }
}

double TruePeakMeter::linearToDb (double linear) noexcept
{
    return linear > 0.0 ? 20.0 * std::log10 (linear) : -1.0e9;
}

void TruePeakMeter::prepare (double sampleRate, int numChannels)
{
    factor = sampleRate < 96000.0 ? 4 : (sampleRate < 192000.0 ? 2 : 1);
    tapsPerPhase = 16;

    // Windowed-sinc prototype low-pass at the original Nyquist frequency, split into
    // `factor` polyphase branches. Each branch is normalised to unity gain at DC.
    // The prototype uses an odd length (the last slot stays zero) so its delay is a whole
    // number of input samples: one branch then reproduces the input samples exactly and
    // the others land on evenly spaced points in between.
    const int numTaps = factor * tapsPerPhase;
    const double centre = 0.5 * (numTaps - 2);
    const double beta = 8.0;
    const double i0Beta = besselI0 (beta);

    std::vector<double> prototype ((size_t) numTaps);

    for (int m = 0; m < numTaps - 1; ++m)
    {
        const double x = (m - centre) / factor;
        const double sinc = std::abs (x) < 1.0e-12 ? 1.0 : std::sin (pi * x) / (pi * x);
        const double r = centre > 0.0 ? (m - centre) / centre : 0.0;
        const double window = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0Beta;
        prototype[(size_t) m] = sinc * window;
    }

    coefficients.assign ((size_t) numTaps, 0.0);

    for (int p = 0; p < factor; ++p)
    {
        double sum = 0.0;
        for (int k = 0; k < tapsPerPhase; ++k)
            sum += prototype[(size_t) (p + k * factor)];

        for (int k = 0; k < tapsPerPhase; ++k)
            coefficients[(size_t) (p * tapsPerPhase + k)] = prototype[(size_t) (p + k * factor)] / sum;
    }

    history.assign ((size_t) std::max (numChannels, 1), std::vector<double> ((size_t) (2 * tapsPerPhase), 0.0));
    writePos.assign (history.size(), 0);

    reset();
}

void TruePeakMeter::reset()
{
    for (auto& h : history)
        std::fill (h.begin(), h.end(), 0.0);

    std::fill (writePos.begin(), writePos.end(), 0);
    maxPeak = 0.0f;
}

float TruePeakMeter::process (const float* const* channels, int numChannels, int numSamples)
{
    numChannels = std::min (numChannels, (int) history.size());
    double blockPeak = 0.0;

    for (int ch = 0; ch < numChannels; ++ch)
    {
        const float* in = channels[ch];
        double* buf = history[(size_t) ch].data();
        int w = writePos[(size_t) ch];

        for (int i = 0; i < numSamples; ++i)
        {
            const double x = in[i];
            blockPeak = std::max (blockPeak, std::abs (x));

            if (factor == 1)
                continue;

            // Mirrored ring: buf[w + 1 .. w + T] always holds the last T samples, oldest first.
            buf[w] = x;
            buf[w + tapsPerPhase] = x;
            const double* newest = buf + w + tapsPerPhase;

            for (int p = 0; p < factor; ++p)
            {
                const double* h = coefficients.data() + p * tapsPerPhase;
                double y = 0.0;

                for (int k = 0; k < tapsPerPhase; ++k)
                    y += h[k] * newest[-k];

                blockPeak = std::max (blockPeak, std::abs (y));
            }

            w = (w + 1) % tapsPerPhase;
        }

        writePos[(size_t) ch] = w;
    }

    const auto peak = (float) blockPeak;
    maxPeak = std::max (maxPeak, peak);
    return peak;
}

} // namespace mm
