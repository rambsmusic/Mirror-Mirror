#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include "mm/AudioRing.h"

/**
    Lets one copy of Mirror Mirror (the "pre-master source", first in the master chain)
    hand its input to another copy (the main one, last in the chain).

    Both copies live in the same plugin binary inside the DAW, so they can share memory.
    Slots are created once and never freed, so a pointer to a slot is always safe to use,
    even after the copy that owned it was removed.
*/
struct PremasterSlot
{
    mm::AudioRing ring;                       // stereo audio from the pre-master source
    std::atomic<bool> claimed { false };
    std::atomic<double> sampleRate { 0.0 };
    std::atomic<uint32_t> lastWriteMs { 0 };  // juce::Time::getMillisecondCounter() of the last write
    std::atomic<uint32_t> claimedAtMs { 0 };

    /** Audio thread of the pre-master source. */
    void write (const float* const* channels, int numChannels, int numSamples, double rate) noexcept;

    /** True if audio arrived recently at the given sample rate. */
    bool isLive (double rate, uint32_t nowMs) const noexcept;
};

class PremasterRegistry
{
public:
    static constexpr int numSlots = 8;
    static constexpr int ringSize = 1 << 18; // about 5 s at 48 kHz

    static PremasterRegistry& get();

    /** Message thread. Returns nullptr if every slot is taken. */
    PremasterSlot* claim();

    /** Message thread. */
    void release (PremasterSlot*);

    /** Message thread: the live source that started most recently, or nullptr. */
    PremasterSlot* findLiveSource (double sampleRate) const;

private:
    PremasterRegistry() = default;
    std::array<PremasterSlot, numSlots> slots;
};
