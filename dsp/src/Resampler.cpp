#include "mm/Resampler.h"

#include <algorithm>
#include <cmath>

namespace mm
{

namespace
{
    constexpr double pi = 3.14159265358979323846;
    constexpr int zeroCrossings = 24;     // kernel half-width, in zero crossings
    constexpr int tableSteps = 512;       // kernel table points per zero crossing
    constexpr double kaiserBeta = 9.0;    // about 90 dB stop-band

    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 60; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
            if (term < sum * 1.0e-14)
                break;
        }
        return sum;
    }

    std::vector<float> makeKernelTable()
    {
        std::vector<float> table ((size_t) (zeroCrossings * tableSteps + 2), 0.0f);
        const double norm = besselI0 (kaiserBeta);

        for (int i = 0; i <= zeroCrossings * tableSteps; ++i)
        {
            const double x = (double) i / tableSteps;            // in zero crossings
            const double r = x / zeroCrossings;
            const double window = besselI0 (kaiserBeta * std::sqrt (std::max (0.0, 1.0 - r * r))) / norm;
            const double sinc = i == 0 ? 1.0 : std::sin (pi * x) / (pi * x);
            table[(size_t) i] = (float) (sinc * window);
        }
        return table;
    }
}

std::vector<float> resample (const float* input, size_t numInputSamples, double inputRate, double outputRate)
{
    if (numInputSamples == 0 || inputRate <= 0.0 || outputRate <= 0.0)
        return {};

    if (std::abs (inputRate - outputRate) < 1.0e-6)
        return std::vector<float> (input, input + numInputSamples);

    static const std::vector<float> table = makeKernelTable();

    const double step = inputRate / outputRate;                        // input samples per output sample
    const double cutoff = std::min (1.0, outputRate / inputRate) * 0.97; // fraction of the input Nyquist
    const double halfLength = zeroCrossings / cutoff;                  // in input samples
    const auto numOutput = (size_t) std::floor ((double) numInputSamples / step);
    const long long last = (long long) numInputSamples - 1;

    std::vector<float> output (numOutput);

    for (size_t j = 0; j < numOutput; ++j)
    {
        const double t = (double) j * step;
        const auto first = (long long) std::ceil (t - halfLength);
        const auto end = (long long) std::floor (t + halfLength);

        double sum = 0.0;
        for (long long i = std::max (0LL, first); i <= std::min (last, end); ++i)
        {
            const double position = std::abs ((double) i - t) * cutoff * tableSteps;
            const auto index = (size_t) position;
            if (index >= (size_t) (zeroCrossings * tableSteps))
                continue;

            const double frac = position - (double) index;
            const double w = table[index] + frac * (table[index + 1] - table[index]);
            sum += w * input[i];
        }

        output[j] = (float) (sum * cutoff);
    }

    return output;
}

} // namespace mm
