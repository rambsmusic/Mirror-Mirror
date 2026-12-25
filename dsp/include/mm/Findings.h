#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "mm/Features.h"

namespace mm
{

/**
    The TEST button's result: the biggest differences, each with what is different, why it
    matters and what to try. Texts come from a bank of pre-written phrases (several per
    finding); roast mode uses the same numbers and the same advice with funny jabs.
*/
struct Finding
{
    enum class Topic { lowEnd, lowMids, mids, topEnd, dynamics, width, loudness, phase, truePeak };

    Topic topic = Topic::lowEnd;
    double severity = 0.0;   // difference relative to what counts as "different"; 1 = just over
    std::string title;       // what is different, with the number
    std::string why;         // why it matters (or the jab, in roast mode)
    std::string tip;         // what to try
};

enum class FindingsTarget { reference, premaster };

/**
    Up to `maxFindings`, biggest first. The same `seed` always gives the same phrases; pass a
    new one per test so the texts vary. The order and the numbers do not depend on `roast`.
*/
std::vector<Finding> makeFindings (const FeatureStats& yours, const FeatureStats& theirs,
                                   FindingsTarget target, bool roast, uint32_t seed, int maxFindings = 5);

} // namespace mm
