#pragma once

namespace mm
{

/**
    Fair-comparison gains: whichever signal is louder is turned down to the level of the
    quieter one. Nothing is ever turned up, so matching can never push audio into clipping.
*/
struct LoudnessMatch
{
    /** Readings at or below this are "no reading yet" and give no correction. */
    static constexpr double minValidLufs = -70.0;

    /** The largest cut applied (keeps a broken reading from muting a source). */
    static constexpr double maxCutDb = 30.0;

    struct Gains
    {
        double trackDb = 0.0;  // gain for your track (0 or negative)
        double otherDb = 0.0;  // gain for the reference / pre-master (0 or negative)
    };

    static Gains compute (double trackLufs, double otherLufs) noexcept
    {
        Gains g;
        if (trackLufs <= minValidLufs || otherLufs <= minValidLufs)
            return g;

        const double difference = trackLufs - otherLufs;
        const double cut = difference > maxCutDb ? maxCutDb : (difference < -maxCutDb ? -maxCutDb : difference);

        if (cut > 0.0)
            g.trackDb = -cut;
        else
            g.otherDb = cut;

        return g;
    }
};

} // namespace mm
