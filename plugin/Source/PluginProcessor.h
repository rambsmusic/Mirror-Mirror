#pragma once

#include <atomic>

#include <juce_audio_processors/juce_audio_processors.h>

#include "mm/LoudnessMeter.h"
#include "mm/TruePeakMeter.h"

/**
    Phase 1: the audio passes through untouched while the plugin measures it.

    The audio thread writes its readings into atomics; the editor reads them on a timer.
    Nothing in processBlock allocates or locks.
*/
class MirrorMirrorProcessor : public juce::AudioProcessor
{
public:
    MirrorMirrorProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    //==============================================================================
    /** Readings for the UI. LUFS values are mm::LoudnessMeter::silence when there is nothing yet. */
    struct Readings
    {
        float momentaryLufs, shortTermLufs, integratedLufs;
        float truePeakMaxDb;    // highest true peak since the last reset
        float truePeakRecentDb; // highest true peak since the UI last asked
    };

    /** Call from the message thread only (it consumes the "recent" peak). */
    Readings takeReadings();

    /** Asks the audio thread to restart integrated loudness and the true-peak hold. */
    void requestReset() { resetRequested.store (true); }

private:
    mm::LoudnessMeter loudness;
    mm::TruePeakMeter truePeak;

    std::atomic<float> momentary { (float) mm::LoudnessMeter::silence };
    std::atomic<float> shortTerm { (float) mm::LoudnessMeter::silence };
    std::atomic<float> integrated { (float) mm::LoudnessMeter::silence };
    std::atomic<float> truePeakMax { 0.0f };
    std::atomic<float> truePeakRecent { 0.0f };
    std::atomic<bool> resetRequested { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MirrorMirrorProcessor)
};
