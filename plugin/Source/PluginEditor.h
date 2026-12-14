#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "LookAndFeel.h"
#include "PluginProcessor.h"

class MirrorMirrorEditor : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit MirrorMirrorEditor (MirrorMirrorProcessor&);
    ~MirrorMirrorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    void drawHeader (juce::Graphics&, juce::Rectangle<int>);
    void drawLoudnessPanel (juce::Graphics&, juce::Rectangle<int>);
    void drawTruePeakPanel (juce::Graphics&, juce::Rectangle<int>);
    void drawTile (juce::Graphics&, juce::Rectangle<int>, const juce::String& label,
                   const juce::String& value, const juce::String& unit, juce::Colour valueColour);

    MirrorMirrorProcessor& processor;
    MirrorLookAndFeel lookAndFeel;
    juce::TextButton resetButton { "RESET" };

    MirrorMirrorProcessor::Readings shown {};   // numbers on screen (refreshed ~10x per second)
    MirrorMirrorProcessor::Readings latest {};  // newest readings (bars, refreshed every frame)
    float peakBarDb = -100.0f;                  // true-peak bar with a gentle fall-off
    int tick = 0;

    juce::Rectangle<int> loudnessArea, truePeakArea, footerArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MirrorMirrorEditor)
};
