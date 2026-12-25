#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Controls.h"
#include "Dashboard.h"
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

/** Waveform of the selected reference: click to jump, drag to mark a loop. */
class ReferenceWave : public juce::Component,
                      public juce::SettableTooltipClient
{
public:
    explicit ReferenceWave (MirrorMirrorProcessor&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    double proportionAt (int x) const;

    MirrorMirrorProcessor& processor;
    double dragStart = 0.0;     // proportion where the drag began
    bool dragMoved = false;     // a drag selects a loop; a click jumps
};

/**
    The plugin window. On top the controls you always need (A/B, reference, listening tools),
    below them the dashboard: views with windows you choose, duplicate, move and detach.
*/
class MirrorMirrorEditor : public juce::AudioProcessorEditor,
                           public juce::FileDragAndDropTarget,
                           private juce::Timer
{
public:
    explicit MirrorMirrorEditor (MirrorMirrorProcessor&);
    ~MirrorMirrorEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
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
    void setRole (MirrorMirrorProcessor::Role);
    void applyLoop (int kind);
    void updateControls();
    void showMessage (const juce::String&);

    void showReferenceMenu();
    void showLoopMenu();
    void showBandMenu();
    void showSetupMenu();
    void showAddWindowMenu();
    void showViewMenu();
    void showMenu (juce::PopupMenu&, juce::Component& target, std::function<void (int)>);

    void loadLayout();
    void saveLayout();
    void updateTabs();
    void selectView (int);
    void addView();
    void renameView();
    void addFloating (WindowSpec);

    void drawSourceCopyPanel (juce::Graphics&, juce::Rectangle<int>);

    bool isSourceCopy() const { return processor.getRole() == MirrorMirrorProcessor::Role::premasterSource; }

    MirrorMirrorProcessor& processor;
    MirrorLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 600 };

    SegmentedControl viewTabs;
    juce::TextButton addViewButton { "+" };
    DropButton viewMenuButton { "View" }, setupButton { "Setup" };
    SourceButton trackButton { "YOUR TRACK", "1" };
    SourceButton referenceButton { "REFERENCE", "2" };
    SourceButton premasterButton { "PRE-MASTER", "3" };
    SegmentedControl referenceTabs, listenTabs;
    DropButton referenceMenuButton { "Add a reference" }, loopButton { "Loop" }, bandButton { "Band: All" };
    ReferenceWave wave { processor };
    juce::TextButton addWindowButton { "+ Add window" };
    Dashboard dashboard { processor, lookAndFeel };
    std::vector<std::unique_ptr<FloatingPanel>> floating;
    std::unique_ptr<juce::TextEditor> nameEditor;       // while renaming a view
    std::unique_ptr<juce::FileChooser> chooser;

    DashboardLayout layout;
    int layoutGeneration = -1;
    bool layoutReady = false;   // false while the window is being built

    MirrorMirrorProcessor::Readings shown {};
    MirrorMirrorProcessor::Status status {};
    int tick = 0;
    bool dropHighlight = false;

    MirrorMirrorProcessor::Source quickOther = MirrorMirrorProcessor::Source::reference; // for the A key
    juce::String message;                       // short notice (e.g. "all 3 slots are full")
    int messageTicks = 0;

    juce::Rectangle<int> logoArea, listenLabelArea, messageArea, contentArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MirrorMirrorEditor)
};
