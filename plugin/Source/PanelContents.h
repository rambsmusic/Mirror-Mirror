#pragma once

#include <memory>

#include "Controls.h"
#include "PluginProcessor.h"

/** What a dashboard window can show. The order is saved in projects: only add at the end. */
enum class PanelKind { tonal = 0, levels, correlation, panorama, notes, numKinds };

juce::String getPanelName (PanelKind);

/** True for windows that compare your track with something; false for windows about one source. */
bool isComparison (PanelKind);

using Subject = MirrorMirrorProcessor::Subject;

/** The inside of a dashboard window. */
class PanelContent : public juce::Component
{
public:
    PanelContent (MirrorMirrorProcessor& p, Subject s) : processor (p), subject (s) {}

    void setSubject (Subject s) { subject = s; subjectChanged(); repaint(); }

    /** Called 30 times per second while visible. */
    virtual void tick() = 0;

    static std::unique_ptr<PanelContent> create (PanelKind, MirrorMirrorProcessor&, Subject);

protected:
    virtual void subjectChanged() {}

    /** Explains an empty window, e.g. "Load a reference". Empty if there is something to show. */
    juce::String missingText (bool comparing) const;
    static void drawMessage (juce::Graphics&, juce::Rectangle<int>, const juce::String&);

    MirrorMirrorProcessor& processor;
    Subject subject;
};
