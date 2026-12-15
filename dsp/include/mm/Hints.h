#pragma once

#include <array>
#include <string>
#include <vector>

#include "mm/Features.h"

namespace mm
{

/**
    Live hints in words: "Missing low end compared to the reference" and so on.

    A hint only appears when a difference is large and has stayed large for a while
    (2 s by default), and only disappears after it has stayed small for a while, so the
    strip never flickers. Runs on the UI thread (it builds strings).
*/
class HintEngine
{
public:
    enum Topic { lowEnd = 0, lowMids, mids, topEnd, dynamics, width, loudness, numTopics };

    /** Your track minus the comparison (reference or pre-master). */
    struct Differences
    {
        bool valid = false;
        std::array<double, numBands> tonalDb {};
        double plrDb = 0.0;
        double widthPercent = 0.0;
        double loudnessLu = 0.0;

        static Differences between (const FeatureStats& yours, const FeatureStats& theirs);
    };

    struct Hint
    {
        Topic topic;
        double amount;      // the difference, in the topic's unit (dB, LU or %)
        std::string text;
    };

    /** What "the other one" is called in the text. */
    void setComparisonName (std::string name) { comparisonName = std::move (name); }

    void setHoldSeconds (double s) { holdSeconds = s; }
    void reset();

    /** Feed the latest differences; `seconds` is the time since the last call. */
    void update (const Differences&, double seconds);

    /** Up to `maxHints` active hints, biggest difference first. */
    std::vector<Hint> getHints (int maxHints = 3) const;

    /** The threshold above which a topic counts as "different" (unit of the topic). */
    static double threshold (Topic) noexcept;

    /** The value of one topic from a set of differences. */
    static double valueOf (Topic, const Differences&) noexcept;

private:
    struct State
    {
        bool active = false;
        double timer = 0.0;     // how long the topic has been past the on/off threshold
        double value = 0.0;
    };

    std::string describe (Topic, double value) const;

    std::array<State, numTopics> states {};
    double holdSeconds = 2.0;
    std::string comparisonName = "the reference";
};

} // namespace mm
