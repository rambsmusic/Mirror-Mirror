#include "mm/DelayEstimator.h"

#include <algorithm>
#include <cmath>

namespace mm
{

DelayEstimate estimateDelay (const float* early, const float* late, int numSamples, int maxLag)
{
    DelayEstimate best;
    maxLag = std::max (0, std::min (maxLag, numSamples / 2));
    const int window = numSamples - maxLag;
    if (window <= 0)
        return best;

    double earlyEnergy = 0.0;
    for (int i = 0; i < window; ++i)
        earlyEnergy += (double) early[i] * early[i];

    // Energy of late[lag .. lag + window), slid one sample at a time.
    double lateEnergy = 0.0;
    for (int i = 0; i < window; ++i)
        lateEnergy += (double) late[i] * late[i];

    if (earlyEnergy <= 1.0e-12)
        return best;

    double bestScore = -2.0;

    for (int lag = 0; lag <= maxLag; ++lag)
    {
        if (lag > 0)
        {
            const double out = late[lag - 1], in = late[lag + window - 1];
            lateEnergy = std::max (0.0, lateEnergy - out * out + in * in);
        }

        if (lateEnergy <= 1.0e-12)
            continue;

        double sum = 0.0;
        const float* l = late + lag;
        for (int i = 0; i < window; ++i)
            sum += (double) early[i] * l[i];

        const double score = sum / std::sqrt (earlyEnergy * lateEnergy);
        if (score > bestScore)
        {
            bestScore = score;
            best.lag = lag;
        }
    }

    best.confidence = std::max (0.0, bestScore);
    return best;
}

} // namespace mm
