#include "mm/Hints.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mm
{

namespace
{
    constexpr double releaseFraction = 0.6; // a hint stays until the difference drops below 60 % of its threshold

    std::string amountText (double v, const char* unit)
    {
        char buf[32];
        std::snprintf (buf, sizeof (buf), "%.1f %s", std::abs (v), unit);
        return buf;
    }
}

HintEngine::Differences HintEngine::Differences::between (const FeatureStats& yours, const FeatureStats& theirs)
{
    Differences d;
    d.valid = yours.valid && theirs.valid;
    if (! d.valid)
        return d;

    for (int b = 0; b < numBands; ++b)
        d.tonalDb[(size_t) b] = yours.tonalDb[(size_t) b] - theirs.tonalDb[(size_t) b];

    d.plrDb = yours.plrDb - theirs.plrDb;
    d.widthPercent = yours.widthPercent - theirs.widthPercent;
    d.loudnessLu = yours.integratedLufs - theirs.integratedLufs;
    return d;
}

double HintEngine::threshold (Topic t) noexcept
{
    switch (t)
    {
        case dynamics: return 2.0;   // dB of PLR
        case width:    return 8.0;   // percentage points
        case loudness: return 2.0;   // LU
        default:       return 2.0;   // dB of tonal balance
    }
}

double HintEngine::valueOf (Topic t, const Differences& d) noexcept
{
    // Energy-weighted bands would let the loudest band dominate; a plain average of the
    // dB differences matches how the ear judges "more low end" or "brighter".
    switch (t)
    {
        case lowEnd:   return 0.5 * (d.tonalDb[sub] + d.tonalDb[bass]);
        case lowMids:  return d.tonalDb[lowMid];
        case mids:     return d.tonalDb[mid];
        case topEnd:   return 0.5 * (d.tonalDb[highMid] + d.tonalDb[air]);
        case dynamics: return d.plrDb;
        case width:    return d.widthPercent;
        case loudness: return d.loudnessLu;
        default:       return 0.0;
    }
}

void HintEngine::reset()
{
    states = {};
}

void HintEngine::update (const Differences& d, double seconds)
{
    if (! d.valid)
        return;

    for (int t = 0; t < numTopics; ++t)
    {
        auto& s = states[(size_t) t];
        const double v = valueOf ((Topic) t, d);
        const double limit = threshold ((Topic) t);
        s.value = v;

        // Count how long the value has been on the "other side" of the switching point.
        const bool wantsChange = s.active ? std::abs (v) < limit * releaseFraction
                                          : std::abs (v) > limit;
        s.timer = wantsChange ? s.timer + seconds : 0.0;

        if (s.timer >= holdSeconds)
        {
            s.active = ! s.active;
            s.timer = 0.0;
        }
    }
}

std::vector<HintEngine::Hint> HintEngine::getHints (int maxHints) const
{
    std::vector<Hint> hints;
    for (int t = 0; t < numTopics; ++t)
        if (states[(size_t) t].active)
            hints.push_back ({ (Topic) t, states[(size_t) t].value, describe ((Topic) t, states[(size_t) t].value) });

    std::sort (hints.begin(), hints.end(), [] (const Hint& a, const Hint& b)
    {
        return std::abs (a.amount) / threshold (a.topic) > std::abs (b.amount) / threshold (b.topic);
    });

    if ((int) hints.size() > maxHints)
        hints.resize ((size_t) std::max (0, maxHints));

    return hints;
}

std::string HintEngine::describe (Topic t, double v) const
{
    const bool more = v > 0.0;
    const std::string& other = comparisonName;

    switch (t)
    {
        case lowEnd:   return (more ? "More low end than " : "Missing low end compared to ") + other + " (" + amountText (v, "dB") + ")";
        case lowMids:  return (more ? "Heavier low-mids than " : "Thinner low-mids than ") + other + (more ? ", may sound muddy" : "") + " (" + amountText (v, "dB") + ")";
        case mids:     return (more ? "Mids pushed forward vs " : "Mids scooped vs ") + other + " (" + amountText (v, "dB") + ")";
        case topEnd:   return (more ? "Top end is brighter/harsher than " : "Top end is darker than ") + other + " (" + amountText (v, "dB") + ")";
        case dynamics: return (more ? "More dynamic (punchier peaks) than " : "Less dynamic (more squashed) than ") + other + " (" + amountText (v, "dB") + " PLR)";
        case width:    return (more ? "Wider stereo image than " : "Narrower stereo image than ") + other + " (" + amountText (v, "%") + ")";
        case loudness: return (more ? "Louder than " : "Quieter than ") + other + " (" + amountText (v, "LU") + ")";
        default:       return {};
    }
}

} // namespace mm
