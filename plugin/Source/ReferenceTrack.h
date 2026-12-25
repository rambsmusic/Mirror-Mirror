#pragma once

#include <memory>
#include <vector>

#include <juce_audio_formats/juce_audio_formats.h>

#include "mm/Features.h"

/**
    A reference song decoded into memory at the session's sample rate.

    Once built it never changes, so the audio thread can read it without locks.
*/
struct ReferenceTrack
{
    juce::File file;
    juce::String name;
    juce::AudioBuffer<float> audio;     // always 2 channels, at `sampleRate`
    double sampleRate = 0.0;
    double integratedLufs = -1.0e9;
    float truePeakDb = -100.0f;
    std::vector<float> overview;         // peak per column (0..1), for the waveform strip
    std::vector<mm::FeatureBlock> features; // one per 100 ms, for comparing any region
    int featureBlockLength = 4800;       // samples per feature block

    int64_t getLength() const noexcept { return audio.getNumSamples(); }

    /** Longest reference accepted, to keep memory reasonable. */
    static constexpr double maxMinutes = 15.0;
    static constexpr int overviewPoints = 800;

    /** File types offered for drag and drop and in the file browser. */
    static juce::String getWildcard() { return "*.wav;*.wave;*.aif;*.aiff;*.mp3;*.flac"; }
    static bool isSupportedFile (const juce::File&);

    /**
        Decodes, converts to `sampleRate` and measures a file. Slow: call it on a
        background thread. Returns nullptr and fills `error` on failure.
    */
    static std::unique_ptr<ReferenceTrack> load (const juce::File&, double sampleRate, juce::String& error);
};
