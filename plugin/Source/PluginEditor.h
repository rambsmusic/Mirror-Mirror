#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "LookAndFeel.h"
#include "PluginProcessor.h"

/** One of the three big A/B buttons: a title, a small status line and its keyboard key. */
class SourceButton : public juce::Button
{
public:
    SourceButton (const juce::String& title, const juce::String& key);

    void setSubtitle (const juce::String&);
    void setAvailable (bool);

    void paintButton (juce::Graphics&, bool isHighlighted, bool isDown) override;

private:
    juce::String title, key, subtitle;
    bool available = true;
};

/** The five reference slots: name, loudness, waveform with play position, remove. */
class ReferenceList : public juce::Component
{
public:
    explicit ReferenceList (MirrorMirrorProcessor&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    void setDropHighlight (bool);

private:
    juce::Rectangle<int> rowBounds (int slot) const;
    juce::Rectangle<int> waveBounds (int slot) const;
    juce::Rectangle<int> removeBounds (int slot) const;
    void paintRow (juce::Graphics&, int slot);

    MirrorMirrorProcessor& processor;
    int hoverRow = -1, draggingRow = -1;
    double dragStart = 0.0;     // proportion where the drag on the waveform began
    bool dragMoved = false;     // a drag selects a loop; a click jumps
    double proportionAt (int slot, int x) const;
    bool dropHighlight = false;
};

class MirrorMirrorEditor : public juce::AudioProcessorEditor,
                           public juce::FileDragAndDropTarget,
                           private juce::Timer
{
public:
    explicit MirrorMirrorEditor (MirrorMirrorProcessor&);
    ~MirrorMirrorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    void timerCallback() override;
    void addFiles (const juce::Array<juce::File>&);
    void browseForReferences();
    void choose (MirrorMirrorProcessor::Source);
    void updateControls();
    void showMessage (const juce::String&);

    void drawHeader (juce::Graphics&, juce::Rectangle<int>);
    void drawLoudnessPanel (juce::Graphics&, juce::Rectangle<int>);
    void drawComparePanel (juce::Graphics&, juce::Rectangle<int>);
    void drawTonalPanel (juce::Graphics&, juce::Rectangle<int>);
    void drawHints (juce::Graphics&, juce::Rectangle<int>);
    void drawStatusLine (juce::Graphics&, juce::Rectangle<int>);
    void drawSourceCopyPanel (juce::Graphics&, juce::Rectangle<int>);
    void drawTile (juce::Graphics&, juce::Rectangle<int>, const juce::String& label,
                   const juce::String& value, const juce::String& unit, juce::Colour valueColour);

    bool isSourceCopy() const { return processor.getRole() == MirrorMirrorProcessor::Role::premasterSource; }

    MirrorMirrorProcessor& processor;
    MirrorLookAndFeel lookAndFeel;

    SourceButton trackButton { "YOUR TRACK", "1" };
    SourceButton referenceButton { "REFERENCE", "2" };
    SourceButton premasterButton { "PRE-MASTER", "3" };
    ReferenceList referenceList { processor };
    juce::TextButton addButton { "+ ADD" };
    juce::TextButton matchButton { "LOUDNESS MATCH" };
    juce::TextButton resetButton { "RESET" };
    juce::TextButton compareRefButton { "REFERENCE" }, comparePreButton { "PRE-MASTER" };
    juce::TextButton loopAllButton { "ALL" }, loop10Button { "10 S" }, loop30Button { "30 S" },
                     loop8BarsButton { "8 BARS" }, loop16BarsButton { "16 BARS" };
    void applyLoop (int kind);
    juce::TextButton endOfChainButton { "END OF CHAIN" };
    juce::TextButton startOfChainButton { "START OF CHAIN" };
    juce::Rectangle<int> roleLabelArea;
    void setRole (MirrorMirrorProcessor::Role);
    std::unique_ptr<juce::FileChooser> chooser;

    MirrorMirrorProcessor::Readings shown {};   // numbers on screen (refreshed ~10x per second)
    MirrorMirrorProcessor::Readings latest {};  // newest readings (bars, refreshed every frame)
    MirrorMirrorProcessor::Status status {};
    float peakBarDb = -100.0f;                  // true-peak bar with a gentle fall-off
    int tick = 0;

    MirrorMirrorProcessor::Source quickOther = MirrorMirrorProcessor::Source::reference; // for the A key
    juce::String message;                       // short notice (e.g. "all 5 slots are full")
    int messageTicks = 0;

    juce::Rectangle<int> headerArea, sourceRow, statusArea, loudnessArea, rightArea, footerArea,
                         compareArea, tonalArea, hintsArea, loopLabelArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MirrorMirrorEditor)
};
