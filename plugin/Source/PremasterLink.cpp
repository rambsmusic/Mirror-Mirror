#include "PremasterLink.h"

#include <cmath>

#include <juce_events/juce_events.h>

void PremasterSlot::write (const float* const* channels, int numChannels, int numSamples, double rate) noexcept
{
    ring.write (channels, numChannels, numSamples);
    sampleRate.store (rate, std::memory_order_relaxed);
    lastWriteMs.store (juce::Time::getMillisecondCounter(), std::memory_order_release);
}

bool PremasterSlot::isLive (double rate, uint32_t nowMs) const noexcept
{
    return claimed.load()
        && std::abs (sampleRate.load() - rate) < 0.5
        && nowMs - lastWriteMs.load() < 2000;
}

PremasterRegistry& PremasterRegistry::get()
{
    // Deliberately never destroyed: copies of the plugin may outlive static destructors.
    static auto* instance = new PremasterRegistry();
    return *instance;
}

PremasterSlot* PremasterRegistry::claim()
{
    JUCE_ASSERT_MESSAGE_THREAD

    for (auto& slot : slots)
    {
        if (slot.claimed.load())
            continue;

        // Allocated once, on first use, and never resized (a reader may still hold the slot).
        if (slot.ring.getCapacity() < ringSize)
            slot.ring.prepare (2, ringSize);

        slot.sampleRate.store (0.0);
        slot.lastWriteMs.store (0);
        slot.claimedAtMs.store (juce::Time::getMillisecondCounter());
        slot.claimed.store (true);
        return &slot;
    }

    return nullptr;
}

void PremasterRegistry::release (PremasterSlot* slot)
{
    JUCE_ASSERT_MESSAGE_THREAD

    if (slot != nullptr)
        slot->claimed.store (false);
}

PremasterSlot* PremasterRegistry::findLiveSource (double sampleRate) const
{
    const auto now = juce::Time::getMillisecondCounter();
    const PremasterSlot* best = nullptr;

    for (auto& slot : slots)
        if (slot.isLive (sampleRate, now) && (best == nullptr || slot.claimedAtMs.load() > best->claimedAtMs.load()))
            best = &slot;

    return const_cast<PremasterSlot*> (best);
}
