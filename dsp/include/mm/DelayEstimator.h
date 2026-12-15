#pragma once

namespace mm
{

/**
    Finds how many samples `late` lags behind `early` (e.g. the master behind the
    pre-master, because limiters and linear-phase EQs add latency).

    Uses normalised cross-correlation over lags 0..maxLag. The confidence is the
    correlation at the best lag (1 = identical shape, 0 = unrelated). Not real-time:
    run it on a background thread.
*/
struct DelayEstimate
{
    int lag = 0;
    double confidence = 0.0;
};

DelayEstimate estimateDelay (const float* early, const float* late, int numSamples, int maxLag);

/**
    Turns a stream of noisy estimates into a stable delay: a new value is only taken
    after two confident estimates in a row agree on it.
*/
class DelayTracker
{
public:
    static constexpr double minConfidence = 0.5;

    /** Returns true if the delay changed. */
    bool update (const DelayEstimate& e) noexcept
    {
        if (e.confidence < minConfidence)
            return false;

        const bool agreesWithCandidate = candidate >= 0 && e.lag >= candidate - 1 && e.lag <= candidate + 1;
        candidate = e.lag;

        if (! agreesWithCandidate || (hasDelay && e.lag == delay))
            return false;

        const bool changed = ! hasDelay || e.lag != delay;
        delay = e.lag;
        hasDelay = true;
        return changed;
    }

    bool isLocked() const noexcept { return hasDelay; }
    int getDelay() const noexcept  { return delay; }
    void reset() noexcept          { hasDelay = false; delay = 0; candidate = -1; }

private:
    int delay = 0;
    int candidate = -1;
    bool hasDelay = false;
};

} // namespace mm
