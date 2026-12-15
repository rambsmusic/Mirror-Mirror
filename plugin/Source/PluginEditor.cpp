#include "PluginEditor.h"

namespace
{
    constexpr int frameRateHz = 30;
    constexpr float lufsBarMin = -36.0f, lufsBarMax = 0.0f;
    constexpr float peakBarMin = -24.0f, peakBarMax = 3.0f;
    constexpr float truePeakWarnDb = -1.0f; // common streaming ceiling

    bool isSilent (double lufs) { return lufs <= -70.0; }

    juce::String formatLufs (double lufs)
    {
        return isSilent (lufs) ? juce::String ("--") : juce::String (lufs, 1);
    }

    juce::String formatPeak (float db)
    {
        if (db <= -100.0f)
            return "--";
        return (db > 0.0f ? "+" : "") + juce::String (db, 1);
    }

    juce::String formatTime (double seconds)
    {
        const int s = juce::jmax (0, (int) seconds);
        return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
    }

    float proportion (float value, float lo, float hi)
    {
        return juce::jlimit (0.0f, 1.0f, (value - lo) / (hi - lo));
    }

    void drawPanel (juce::Graphics& g, juce::Rectangle<int> area)
    {
        g.setColour (mmcolours::panel);
        g.fillRoundedRectangle (area.toFloat(), 10.0f);
        g.setColour (mmcolours::panelEdge);
        g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 10.0f, 1.0f);
    }

    void drawLabel (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area,
                    juce::Justification just = juce::Justification::centredLeft)
    {
        g.setColour (mmcolours::muted);
        g.setFont (juce::FontOptions (11.0f).withStyle ("Bold").withKerningFactor (0.12f));
        g.drawText (text.toUpperCase(), area, just);
    }
}

//==============================================================================
SourceButton::SourceButton (const juce::String& t, const juce::String& k)
    : Button (t), title (t), key (k)
{
    setClickingTogglesState (false);
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
}

void SourceButton::setSubtitle (const juce::String& s)
{
    if (s != subtitle)
    {
        subtitle = s;
        repaint();
    }
}

void SourceButton::setAvailable (bool a)
{
    if (a != available)
    {
        available = a;
        repaint();
    }
}

void SourceButton::paintButton (juce::Graphics& g, bool isHighlighted, bool isDown)
{
    auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    const bool on = getToggleState();

    if (on)
    {
        g.setGradientFill (juce::ColourGradient (mmcolours::accent.withAlpha (0.55f), bounds.getX(), bounds.getY(),
                                                 mmcolours::accent.withAlpha (0.25f), bounds.getRight(), bounds.getBottom(), false));
    }
    else
    {
        g.setColour (isDown ? mmcolours::accent.withAlpha (0.25f)
                            : (isHighlighted ? mmcolours::panel.brighter (0.10f) : mmcolours::panel));
    }
    g.fillRoundedRectangle (bounds, 12.0f);

    g.setColour (on ? mmcolours::accentSoft : (isHighlighted ? mmcolours::accent.withAlpha (0.7f) : mmcolours::panelEdge));
    g.drawRoundedRectangle (bounds, 12.0f, on ? 1.5f : 1.0f);

    auto inner = getLocalBounds().reduced (16, 10);

    // Keyboard key in the corner.
    auto keyBox = inner.removeFromRight (22).removeFromTop (20).toFloat();
    g.setColour (mmcolours::text.withAlpha (on ? 0.35f : 0.18f));
    g.drawRoundedRectangle (keyBox, 4.0f, 1.0f);
    g.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
    g.drawText (key, keyBox, juce::Justification::centred);

    const float alpha = available ? 1.0f : 0.45f;
    g.setColour ((on ? mmcolours::text : mmcolours::accentSoft).withAlpha (alpha));
    g.setFont (juce::FontOptions (19.0f).withStyle ("Bold").withKerningFactor (0.10f));
    g.drawText (title, inner.removeFromTop (30), juce::Justification::centredLeft);

    g.setColour ((on ? mmcolours::text.withAlpha (0.8f) : mmcolours::muted).withAlpha (alpha * (on ? 0.85f : 1.0f)));
    g.setFont (juce::FontOptions (12.0f));
    g.drawFittedText (subtitle, inner, juce::Justification::topLeft, 1, 1.0f);
}

//==============================================================================
ReferenceList::ReferenceList (MirrorMirrorProcessor& p) : processor (p)
{
    setRepaintsOnMouseActivity (false);
}

juce::Rectangle<int> ReferenceList::rowBounds (int slot) const
{
    const int rowHeight = getHeight() / MirrorMirrorProcessor::maxReferences;
    return { 0, slot * rowHeight, getWidth(), rowHeight - 4 };
}

juce::Rectangle<int> ReferenceList::removeBounds (int slot) const
{
    return rowBounds (slot).removeFromRight (30).withSizeKeepingCentre (22, 22);
}

juce::Rectangle<int> ReferenceList::waveBounds (int slot) const
{
    auto row = rowBounds (slot).reduced (10, 4);
    row.removeFromLeft (22);
    row.removeFromRight (26);
    return row.removeFromBottom (10);
}

void ReferenceList::setDropHighlight (bool on)
{
    dropHighlight = on;
    repaint();
}

void ReferenceList::paint (juce::Graphics& g)
{
    for (int i = 0; i < MirrorMirrorProcessor::maxReferences; ++i)
        paintRow (g, i);

    if (dropHighlight)
    {
        g.setColour (mmcolours::accent.withAlpha (0.12f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
        g.setColour (mmcolours::accent);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 8.0f, 1.5f);
    }
}

void ReferenceList::paintRow (juce::Graphics& g, int slot)
{
    using State = MirrorMirrorProcessor::ReferenceInfo::State;

    const auto info = processor.getReferenceInfo (slot);
    const bool selected = processor.getSelectedReference() == slot && info.state != State::empty;
    auto row = rowBounds (slot);

    g.setColour (selected ? mmcolours::accent.withAlpha (0.16f)
                          : (hoverRow == slot && info.state != State::empty ? mmcolours::track.brighter (0.08f) : mmcolours::track));
    g.fillRoundedRectangle (row.toFloat(), 7.0f);
    if (selected)
    {
        g.setColour (mmcolours::accent.withAlpha (0.7f));
        g.drawRoundedRectangle (row.toFloat().reduced (0.5f), 7.0f, 1.0f);
    }

    auto inner = row.reduced (10, 4);
    auto numberArea = inner.removeFromLeft (22);
    g.setColour (selected ? mmcolours::accentSoft : mmcolours::muted);
    g.setFont (juce::FontOptions (13.0f).withStyle ("Bold"));
    g.drawText (juce::String (slot + 1), numberArea, juce::Justification::centredLeft);

    if (info.state == State::empty)
    {
        g.setColour (mmcolours::muted.withAlpha (0.7f));
        g.setFont (juce::FontOptions (12.0f));
        g.drawText ("Empty  -  drop a WAV, AIFF or MP3 here", inner, juce::Justification::centredLeft);
        return;
    }

    auto removeArea = inner.removeFromRight (26);
    g.setColour (hoverRow == slot ? mmcolours::text : mmcolours::muted);
    g.setFont (juce::FontOptions (15.0f));
    g.drawText (juce::String::fromUTF8 ("\xc3\x97"), removeArea.withTrimmedTop (-2), juce::Justification::centred); // multiplication sign

    auto top = inner.removeFromTop (inner.getHeight() - 11);

    // Name on the left, loudness and length on the right.
    juce::String right;
    if (info.state == State::ready)
        right = formatLufs (info.integratedLufs) + " LUFS   " + formatPeak (info.truePeakDb) + " dBTP   " + formatTime (info.lengthSeconds);
    else if (info.state == State::loading)
        right = "Loading...";
    else
        right = info.error;

    g.setFont (juce::FontOptions (11.5f));
    g.setColour (info.state == State::failed ? mmcolours::warn : mmcolours::muted);
    const int rightWidth = juce::jmin (top.getWidth() / 2, 200);
    g.drawText (right, top.removeFromRight (rightWidth), juce::Justification::centredRight);

    g.setColour (selected ? mmcolours::text : mmcolours::text.withAlpha (0.85f));
    g.setFont (juce::FontOptions (13.0f).withStyle (selected ? "Bold" : "Regular"));
    g.drawText (info.name, top.withTrimmedRight (8), juce::Justification::centredLeft, true);

    // Waveform strip with play position (click or drag to move it).
    auto wave = waveBounds (slot).toFloat();
    const auto loop = processor.getLoop (slot);
    if (loop.active)
    {
        const auto region = wave.withX (wave.getX() + wave.getWidth() * (float) loop.start)
                                .withWidth (wave.getWidth() * (float) (loop.end - loop.start));
        g.setColour (mmcolours::accent.withAlpha (0.22f));
        g.fillRect (region.expanded (0.0f, 2.0f));
        g.setColour (mmcolours::accent);
        g.fillRect (region.getX(), region.getY() - 2.0f, 1.5f, region.getHeight() + 4.0f);
        g.fillRect (region.getRight() - 1.5f, region.getY() - 2.0f, 1.5f, region.getHeight() + 4.0f);
    }

    if (info.overview != nullptr && ! info.overview->empty())
    {
        const auto& points = *info.overview;
        const float midY = wave.getCentreY();
        const float playX = wave.getX() + wave.getWidth() * (float) info.position;
        const int columns = juce::jmax (1, (int) wave.getWidth() / 2);

        for (int c = 0; c < columns; ++c)
        {
            const float x = wave.getX() + (float) c * 2.0f;
            const auto index = (size_t) juce::jmin ((int) points.size() - 1, c * (int) points.size() / columns);
            const float h = juce::jmax (1.0f, points[index] * wave.getHeight());
            g.setColour (x < playX ? mmcolours::accentSoft.withAlpha (selected ? 0.9f : 0.5f)
                                   : mmcolours::muted.withAlpha (selected ? 0.45f : 0.3f));
            g.fillRect (x, midY - h * 0.5f, 1.2f, h);
        }

        g.setColour (mmcolours::text);
        g.fillRect (playX - 0.75f, wave.getY() - 1.0f, 1.5f, wave.getHeight() + 2.0f);
    }
    else
    {
        g.setColour (mmcolours::panelEdge);
        g.fillRect (wave.withSizeKeepingCentre (wave.getWidth(), 1.0f));
    }
}

double ReferenceList::proportionAt (int slot, int x) const
{
    const auto wave = waveBounds (slot);
    return juce::jlimit (0.0, 1.0, (double) (x - wave.getX()) / (double) juce::jmax (1, wave.getWidth()));
}

void ReferenceList::mouseDown (const juce::MouseEvent& e)
{
    draggingRow = -1;
    dragMoved = false;

    for (int i = 0; i < MirrorMirrorProcessor::maxReferences; ++i)
    {
        if (! rowBounds (i).contains (e.getPosition()))
            continue;

        if (processor.getReferenceInfo (i).state == MirrorMirrorProcessor::ReferenceInfo::State::empty)
            return;

        if (removeBounds (i).expanded (4).contains (e.getPosition()))
        {
            processor.removeReference (i);
        }
        else
        {
            processor.selectReference (i);
            if (waveBounds (i).expanded (0, 4).contains (e.getPosition()))
            {
                draggingRow = i;
                dragStart = proportionAt (i, e.x);
            }
        }

        repaint();
        return;
    }
}

void ReferenceList::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingRow < 0)
        return;

    // Dragging along the waveform marks a loop.
    if (std::abs (e.getDistanceFromDragStartX()) > 4)
    {
        dragMoved = true;
        processor.setLoop (draggingRow, dragStart, proportionAt (draggingRow, e.x));
        repaint();
    }
}

void ReferenceList::mouseUp (const juce::MouseEvent& e)
{
    // A plain click on the waveform jumps there.
    if (draggingRow >= 0 && ! dragMoved)
        processor.seekReference (draggingRow, proportionAt (draggingRow, e.x));

    draggingRow = -1;
    repaint();
}

void ReferenceList::mouseMove (const juce::MouseEvent& e)
{
    int row = -1;
    for (int i = 0; i < MirrorMirrorProcessor::maxReferences; ++i)
        if (rowBounds (i).contains (e.getPosition()))
            row = i;

    if (row != hoverRow)
    {
        hoverRow = row;
        repaint();
    }
}

void ReferenceList::mouseExit (const juce::MouseEvent&)
{
    hoverRow = -1;
    repaint();
}

//==============================================================================
MirrorMirrorEditor::MirrorMirrorEditor (MirrorMirrorProcessor& p)
    : AudioProcessorEditor (p), processor (p)
{
    setLookAndFeel (&lookAndFeel);

    trackButton.onClick     = [this] { choose (MirrorMirrorProcessor::Source::track); };
    referenceButton.onClick = [this] { choose (MirrorMirrorProcessor::Source::reference); };
    premasterButton.onClick = [this] { choose (MirrorMirrorProcessor::Source::premaster); };

    for (auto* b : { &trackButton, &referenceButton, &premasterButton })
        addAndMakeVisible (b);

    addAndMakeVisible (referenceList);

    addButton.setTooltip ("Add reference tracks (WAV, AIFF, MP3). You can also drag files onto the plugin.");
    addButton.onClick = [this] { browseForReferences(); };
    addAndMakeVisible (addButton);

    matchButton.setClickingTogglesState (true);
    matchButton.setToggleState (processor.isMatchEnabled(), juce::dontSendNotification);
    matchButton.setTooltip ("Turns the louder signal down so you compare sound, not volume");
    matchButton.onClick = [this] { processor.setMatchEnabled (matchButton.getToggleState()); };
    addAndMakeVisible (matchButton);

    resetButton.setTooltip ("Restart integrated loudness and the true-peak hold");
    resetButton.onClick = [this] { processor.requestReset(); };
    addAndMakeVisible (resetButton);

    // Where this copy sits in the master chain. Almost always "end of chain";
    // a second copy at the start of the chain sends the pre-master to it.
    endOfChainButton.setTooltip ("Normal use: this copy is the LAST plugin on your master bus. You hear and compare here.");
    startOfChainButton.setTooltip ("Only for a second copy placed FIRST on your master bus: it sends the pre-master "
                                   "(the sound before your mastering chain) to the copy at the end.");
    for (auto* b : { &endOfChainButton, &startOfChainButton })
    {
        b->setClickingTogglesState (false);
        addAndMakeVisible (b);
    }
    endOfChainButton.onClick   = [this] { setRole (MirrorMirrorProcessor::Role::main); };
    startOfChainButton.onClick = [this] { setRole (MirrorMirrorProcessor::Role::premasterSource); };

    // What the meters, tonal columns and hints compare your track with.
    compareRefButton.setTooltip ("Compare your track with the selected reference (its loop, or the whole song)");
    comparePreButton.setTooltip ("Before/after: compare the master with the pre-master, to see what the mastering chain did");
    compareRefButton.onClick = [this] { processor.setCompareWith (MirrorMirrorProcessor::CompareWith::reference); updateControls(); };
    comparePreButton.onClick = [this] { processor.setCompareWith (MirrorMirrorProcessor::CompareWith::premaster); updateControls(); };
    addAndMakeVisible (compareRefButton);
    addAndMakeVisible (comparePreButton);

    // Loop presets for the selected reference (drag on its waveform for a free loop).
    loopAllButton.setTooltip ("No loop: the whole song");
    loop10Button.setTooltip ("Loop 10 seconds from the play position");
    loop30Button.setTooltip ("Loop 30 seconds from the play position");
    loop8BarsButton.setTooltip ("Loop 8 bars at the DAW tempo, from the play position");
    loop16BarsButton.setTooltip ("Loop 16 bars at the DAW tempo, from the play position");
    int kind = 0;
    for (auto* b : { &loopAllButton, &loop10Button, &loop30Button, &loop8BarsButton, &loop16BarsButton })
    {
        b->onClick = [this, k = kind++] { applyLoop (k); };
        addAndMakeVisible (b);
    }

    shown = latest = processor.takeReadings();

    setWantsKeyboardFocus (true);
    setSize (900, 800);
    updateControls();
    startTimerHz (frameRateHz);
}

MirrorMirrorEditor::~MirrorMirrorEditor()
{
    setLookAndFeel (nullptr);
}

void MirrorMirrorEditor::choose (MirrorMirrorProcessor::Source s)
{
    using Source = MirrorMirrorProcessor::Source;

    if (s == Source::reference && processor.getNumReferences() == 0)
        showMessage ("Add a reference first: drag a WAV, AIFF or MP3 onto the plugin, or click + ADD.");
    else if (s == Source::premaster && ! processor.getStatus().premasterLinked)
        showMessage ("Pre-master not connected: put a second Mirror Mirror first on the master bus and set it to START OF CHAIN.");

    processor.setSource (s);
    updateControls();
}

void MirrorMirrorEditor::setRole (MirrorMirrorProcessor::Role r)
{
    processor.setRole (r);
    updateControls();
    resized();
    repaint();
}

void MirrorMirrorEditor::applyLoop (int kind)
{
    const int slot = processor.getSelectedReference();
    if (processor.getReferenceInfo (slot).state != MirrorMirrorProcessor::ReferenceInfo::State::ready)
    {
        showMessage ("Load a reference first, then choose a loop.");
        return;
    }

    switch (kind)
    {
        case 0: processor.clearLoop (slot); break;
        case 1: processor.setLoopSeconds (slot, 10.0); break;
        case 2: processor.setLoopSeconds (slot, 30.0); break;
        default:
            if (! processor.setLoopBars (slot, kind == 3 ? 8 : 16))
                showMessage ("The DAW has not sent a tempo yet. Press play once, then try again.");
            break;
    }
    referenceList.repaint();
}

void MirrorMirrorEditor::showMessage (const juce::String& m)
{
    message = m;
    messageTicks = frameRateHz * 6;
    repaint();
}

void MirrorMirrorEditor::updateControls()
{
    using Source = MirrorMirrorProcessor::Source;

    const bool sourceCopy = isSourceCopy();
    for (juce::Component* c : { (juce::Component*) &trackButton, (juce::Component*) &referenceButton,
                                (juce::Component*) &premasterButton, (juce::Component*) &referenceList,
                                (juce::Component*) &addButton, (juce::Component*) &matchButton,
                                (juce::Component*) &compareRefButton, (juce::Component*) &comparePreButton,
                                (juce::Component*) &loopAllButton, (juce::Component*) &loop10Button,
                                (juce::Component*) &loop30Button, (juce::Component*) &loop8BarsButton,
                                (juce::Component*) &loop16BarsButton })
        c->setVisible (! sourceCopy);

    const bool vsPre = processor.getCompareWith() == MirrorMirrorProcessor::CompareWith::premaster;
    compareRefButton.setToggleState (! vsPre, juce::dontSendNotification);
    comparePreButton.setToggleState (vsPre, juce::dontSendNotification);
    const bool haveTempo = processor.getHostBpm() > 0.0;
    loop8BarsButton.setAlpha (haveTempo ? 1.0f : 0.5f);
    loop16BarsButton.setAlpha (haveTempo ? 1.0f : 0.5f);

    const auto source = processor.getSource();
    trackButton.setToggleState (source == Source::track, juce::dontSendNotification);
    referenceButton.setToggleState (source == Source::reference, juce::dontSendNotification);
    premasterButton.setToggleState (source == Source::premaster, juce::dontSendNotification);

    // Subtitles: what you would hear, and how much it is turned down for the match.
    auto matchText = [this] (float db)
    {
        return processor.isMatchEnabled() && db < -0.05f ? "  |  turned down " + juce::String (-db, 1) + " dB" : juce::String();
    };

    trackButton.setSubtitle (formatLufs (shown.integratedLufs) + " LUFS" + matchText (status.trackMatchDb));

    const int sel = processor.getSelectedReference();
    const auto ref = processor.getReferenceInfo (sel);
    const bool haveRef = ref.state == MirrorMirrorProcessor::ReferenceInfo::State::ready;
    referenceButton.setAvailable (haveRef);
    referenceButton.setSubtitle (haveRef ? juce::String (sel + 1) + ". " + ref.name
                                         : (ref.state == MirrorMirrorProcessor::ReferenceInfo::State::loading ? "Loading..." : "No reference loaded"));

    premasterButton.setAvailable (status.premasterLinked);
    premasterButton.setSubtitle (status.premasterLinked ? formatLufs (status.premasterLufs) + " LUFS" + (status.premasterAligned ? "" : "  |  lining up...")
                                                        : "Not connected: see START OF CHAIN");

    matchButton.setToggleState (processor.isMatchEnabled(), juce::dontSendNotification);
    endOfChainButton.setToggleState (! sourceCopy, juce::dontSendNotification);
    startOfChainButton.setToggleState (sourceCopy, juce::dontSendNotification);
}

void MirrorMirrorEditor::timerCallback()
{
    latest = processor.takeReadings();
    status = processor.getStatus();

    // Bar falls at 20 dB per second but jumps up instantly.
    peakBarDb = juce::jmax (latest.truePeakRecentDb, peakBarDb - 20.0f / (float) frameRateHz);

    // Numbers change 10 times per second so they stay readable.
    if (++tick % 3 == 0)
    {
        shown = latest;
        updateControls();
    }

    if (messageTicks > 0 && --messageTicks == 0)
        message.clear();

    repaint();
    referenceList.repaint();
}

//==============================================================================
bool MirrorMirrorEditor::keyPressed (const juce::KeyPress& key)
{
    using Source = MirrorMirrorProcessor::Source;

    if (isSourceCopy())
        return false;

    const auto c = key.getTextCharacter();
    if (c == '1') { choose (Source::track); return true; }
    if (c == '2') { choose (Source::reference); return true; }
    if (c == '3') { choose (Source::premaster); return true; }

    // Quick A/B: toggles between your track and the last thing you compared it with.
    if (c == 'a' || c == 'A' || c == '`')
    {
        const auto now = processor.getSource();
        if (now == Source::track)
            choose (quickOther);
        else
        {
            quickOther = now;
            choose (Source::track);
        }
        return true;
    }

    return false;
}

bool MirrorMirrorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (isSourceCopy())
        return false;

    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;wave;aif;aiff;mp3;flac"))
            return true;
    return false;
}

void MirrorMirrorEditor::fileDragEnter (const juce::StringArray&, int, int) { referenceList.setDropHighlight (true); }
void MirrorMirrorEditor::fileDragExit (const juce::StringArray&)            { referenceList.setDropHighlight (false); }

void MirrorMirrorEditor::filesDropped (const juce::StringArray& paths, int, int)
{
    referenceList.setDropHighlight (false);

    juce::Array<juce::File> files;
    for (auto& p : paths)
        files.add (juce::File (p));
    addFiles (files);
}

void MirrorMirrorEditor::addFiles (const juce::Array<juce::File>& files)
{
    int supported = 0;
    for (auto& f : files)
        if (ReferenceTrack::isSupportedFile (f))
            ++supported;

    const int added = processor.addReferences (files);

    if (supported == 0)
        showMessage ("That file type is not supported. Use WAV, AIFF or MP3.");
    else if (added < supported)
        showMessage ("All 5 reference slots are full. Remove one (x) to add another.");

    updateControls();
}

void MirrorMirrorEditor::browseForReferences()
{
    chooser = std::make_unique<juce::FileChooser> ("Add reference tracks", juce::File(), ReferenceTrack::getWildcard());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& fc) { addFiles (fc.getResults()); });
}

//==============================================================================
void MirrorMirrorEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    headerArea = area.removeFromTop (32);
    area.removeFromTop (10);

    footerArea = area.removeFromBottom (32);
    area.removeFromBottom (10);

    if (! isSourceCopy())
    {
        sourceRow = area.removeFromTop (70);
        const int gap = 12;
        const int w = (sourceRow.getWidth() - 2 * gap) / 3;
        auto row = sourceRow;
        trackButton.setBounds (row.removeFromLeft (w));
        row.removeFromLeft (gap);
        referenceButton.setBounds (row.removeFromLeft (w));
        row.removeFromLeft (gap);
        premasterButton.setBounds (row);

        statusArea = area.removeFromTop (28);
        area.removeFromTop (4);

        hintsArea = area.removeFromBottom (66);
        area.removeFromBottom (10);
    }

    const int leftWidth = 400, gap = 14;
    auto rowA = isSourceCopy() ? area : area.removeFromTop (270);
    loudnessArea = rowA.removeFromLeft (leftWidth).withHeight (juce::jmin (rowA.getHeight(), 270));
    rowA.removeFromLeft (gap);
    rightArea = rowA;

    if (! isSourceCopy())
    {
        area.removeFromTop (10);
        compareArea = area.removeFromLeft (leftWidth);
        area.removeFromLeft (gap);
        tonalArea = area;

        // Compare-with toggle sits in the compare panel's title row.
        auto title = compareArea.reduced (16, 12).removeFromTop (24);
        comparePreButton.setBounds (title.removeFromRight (104).withSizeKeepingCentre (104, 24));
        title.removeFromRight (6);
        compareRefButton.setBounds (title.removeFromRight (104).withSizeKeepingCentre (104, 24));
    }

    // Reference panel: title row with + ADD, the five slots, then the loop presets.
    auto refs = rightArea.reduced (14, 12);
    auto title = refs.removeFromTop (26);
    addButton.setBounds (title.removeFromRight (78).withSizeKeepingCentre (78, 24));
    refs.removeFromTop (6);
    auto loopBar = refs.removeFromBottom (26);
    refs.removeFromBottom (6);
    referenceList.setBounds (refs);

    loopLabelArea = loopBar.removeFromLeft (44);
    const int loopGap = 6;
    const int loopWidth = (loopBar.getWidth() - 4 * loopGap) / 5;
    for (auto* b : { &loopAllButton, &loop10Button, &loop30Button, &loop8BarsButton, &loop16BarsButton })
    {
        b->setBounds (loopBar.removeFromLeft (loopWidth).withSizeKeepingCentre (loopWidth, 24));
        loopBar.removeFromLeft (loopGap);
    }

    // Footer: match toggle, role, reset.
    auto footer = footerArea;
    resetButton.setBounds (footer.removeFromRight (90).withSizeKeepingCentre (90, 30));
    footer.removeFromRight (10);
    if (! isSourceCopy())
    {
        matchButton.setBounds (footer.removeFromLeft (170).withSizeKeepingCentre (170, 30));
        footer.removeFromLeft (10);
    }
    startOfChainButton.setBounds (footer.removeFromRight (150).withSizeKeepingCentre (150, 30));
    footer.removeFromRight (6);
    endOfChainButton.setBounds (footer.removeFromRight (140).withSizeKeepingCentre (140, 30));
    footer.removeFromRight (8);
    roleLabelArea = footer.removeFromRight (juce::jmin (footer.getWidth(), 150));
}

void MirrorMirrorEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (mmcolours::background.brighter (0.04f), 0.0f, 0.0f,
                                             mmcolours::background, 0.0f, (float) getHeight(), false));
    g.fillAll();

    drawHeader (g, headerArea);
    drawLoudnessPanel (g, loudnessArea);
    drawLabel (g, "This copy is at:", roleLabelArea, juce::Justification::centredRight);

    if (isSourceCopy())
    {
        drawSourceCopyPanel (g, rightArea);
        return;
    }

    drawStatusLine (g, statusArea);

    drawPanel (g, rightArea);
    auto title = rightArea.reduced (14, 12).removeFromTop (26);
    drawLabel (g, "References", title);
    g.setColour (mmcolours::muted.withAlpha (0.8f));
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("click wave = jump, drag = loop", title.withTrimmedLeft (90).withTrimmedRight (86),
                juce::Justification::centredLeft);
    drawLabel (g, "Loop", loopLabelArea);

    drawComparePanel (g, compareArea);
    drawTonalPanel (g, tonalArea);
    drawHints (g, hintsArea);
}

void MirrorMirrorEditor::drawHeader (juce::Graphics& g, juce::Rectangle<int> area)
{
    // Small mirrored mark: two facing arcs.
    auto mark = area.removeFromLeft (28).toFloat().withSizeKeepingCentre (22.0f, 22.0f);
    g.setColour (mmcolours::accent);
    g.drawEllipse (mark.withTrimmedRight (8.0f), 1.6f);
    g.setColour (mmcolours::accentSoft.withAlpha (0.55f));
    g.drawEllipse (mark.withTrimmedLeft (8.0f), 1.6f);

    area.removeFromLeft (8);
    g.setColour (mmcolours::text);
    g.setFont (juce::FontOptions (18.0f).withStyle ("Bold").withKerningFactor (0.18f));
    g.drawText ("MIRROR MIRROR", area, juce::Justification::centredLeft);

    g.setColour (mmcolours::muted);
    g.setFont (juce::FontOptions (12.0f).withKerningFactor (0.05f));
    g.drawText ("by RBS Mastering", area, juce::Justification::centredRight);
}

void MirrorMirrorEditor::drawStatusLine (juce::Graphics& g, juce::Rectangle<int> area)
{
    using Source = MirrorMirrorProcessor::Source;

    juce::String text;
    juce::Colour colour = mmcolours::muted;

    if (message.isNotEmpty())
    {
        text = message;
        colour = mmcolours::warn;
    }
    else if (status.offline)
    {
        text = "Exporting: audio passes through untouched.";
    }
    else
    {
        const auto source = processor.getSource();
        if (source == Source::track)
            text = "You hear: your track.";
        else if (source == Source::reference)
            text = processor.getReferenceInfo (processor.getSelectedReference()).state == MirrorMirrorProcessor::ReferenceInfo::State::ready
                       ? "You hear: the reference." : "You hear: your track (no reference ready yet).";
        else
            text = status.premasterLinked ? "You hear: the pre-master." : "You hear: your track (pre-master not connected).";

        if (! processor.isMatchEnabled())
            text << "  Loudness match is off.";
        else if (status.trackMatchDb < -0.05f)
            text << "  Your track is turned down " << juce::String (-status.trackMatchDb, 1) << " dB to match.";
        else if (status.otherMatchDb < -0.05f)
            text << "  " << (source == Source::premaster ? "Pre-master" : "Reference") << " turned down "
                 << juce::String (-status.otherMatchDb, 1) << " dB to match.";
        else
            text << "  Levels are matched.";

        text << "   Keys: 1 2 3, A = quick A/B.";
    }

    g.setColour (colour);
    g.setFont (juce::FontOptions (12.0f));
    g.drawFittedText (text, area.withTrimmedLeft (4), juce::Justification::centredLeft, 1, 0.9f);
}

void MirrorMirrorEditor::drawSourceCopyPanel (juce::Graphics& g, juce::Rectangle<int> area)
{
    drawPanel (g, area);
    auto inner = area.reduced (22, 18);

    drawLabel (g, "Pre-master source", inner.removeFromTop (18));
    inner.removeFromTop (10);

    g.setColour (status.premasterSourceActive ? mmcolours::good : mmcolours::warn);
    g.setFont (juce::FontOptions (20.0f).withStyle ("Bold"));
    g.drawText (status.premasterSourceActive ? "Sending" : "Not sending", inner.removeFromTop (30), juce::Justification::centredLeft);
    inner.removeFromTop (10);

    g.setColour (mmcolours::text.withAlpha (0.85f));
    g.setFont (juce::FontOptions (13.5f));
    g.drawFittedText ("This copy passes audio through untouched and sends the sound before your mastering chain "
                      "to the Mirror Mirror at the end of the chain.\n\n"
                      "Put this copy first on your master bus, and the main copy last (set to END OF CHAIN). "
                      "Then press PRE-MASTER (or key 3) in the main copy to hear the difference, level-matched.",
                      inner.removeFromTop (150), juce::Justification::topLeft, 10, 1.0f);
}

void MirrorMirrorEditor::drawTile (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& label,
                                   const juce::String& value, const juce::String& unit, juce::Colour valueColour)
{
    drawLabel (g, label, area.removeFromTop (16));

    auto unitArea = area.removeFromBottom (16);
    g.setColour (valueColour);
    g.setFont (juce::FontOptions (36.0f).withStyle ("Bold"));
    g.drawText (value, area, juce::Justification::centredLeft);

    g.setColour (mmcolours::muted);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (unit, unitArea, juce::Justification::centredLeft);
}

void MirrorMirrorEditor::drawLoudnessPanel (juce::Graphics& g, juce::Rectangle<int> area)
{
    drawPanel (g, area);
    auto inner = area.reduced (18, 14);

    drawLabel (g, isSourceCopy() ? "Pre-master (this copy's input)" : "Your track", inner.removeFromTop (16));
    inner.removeFromTop (6);

    // Four readouts: loudness three ways, and the true-peak hold.
    auto tiles = inner.removeFromTop (78);
    const int tileWidth = tiles.getWidth() / 4;
    const bool over = shown.truePeakMaxDb > truePeakWarnDb;
    drawTile (g, tiles.removeFromLeft (tileWidth), "Momentary", formatLufs (shown.momentaryLufs), "LUFS", mmcolours::text);
    drawTile (g, tiles.removeFromLeft (tileWidth), "Short-term", formatLufs (shown.shortTermLufs), "LUFS", mmcolours::text);
    drawTile (g, tiles.removeFromLeft (tileWidth), "Integrated", formatLufs (shown.integratedLufs), "LUFS", mmcolours::accentSoft);
    drawTile (g, tiles, "True peak", formatPeak (shown.truePeakMaxDb), "dBTP max", over ? mmcolours::warn : mmcolours::text);

    // Loudness bar: short-term fill, momentary line, integrated marker, reference marker.
    inner.removeFromTop (20);
    drawLabel (g, "Loudness", inner.removeFromTop (14));
    inner.removeFromTop (10);
    auto bar = inner.removeFromTop (12).toFloat();
    g.setColour (mmcolours::track);
    g.fillRoundedRectangle (bar, 4.0f);

    if (! isSilent (latest.shortTermLufs))
    {
        auto fill = bar.withWidth (bar.getWidth() * proportion (latest.shortTermLufs, lufsBarMin, lufsBarMax));
        g.setGradientFill (juce::ColourGradient (mmcolours::accent.withAlpha (0.55f), bar.getX(), 0.0f,
                                                 mmcolours::accentSoft, bar.getRight(), 0.0f, false));
        g.fillRoundedRectangle (fill, 4.0f);
    }

    if (! isSilent (latest.momentaryLufs))
    {
        const float x = bar.getX() + bar.getWidth() * proportion (latest.momentaryLufs, lufsBarMin, lufsBarMax);
        g.setColour (mmcolours::text.withAlpha (0.9f));
        g.fillRect (juce::Rectangle<float> (x - 1.0f, bar.getY() - 3.0f, 2.0f, bar.getHeight() + 6.0f));
    }

    if (! isSilent (latest.integratedLufs))
    {
        const float x = bar.getX() + bar.getWidth() * proportion (latest.integratedLufs, lufsBarMin, lufsBarMax);
        juce::Path tri;
        tri.addTriangle (x - 5.0f, bar.getBottom() + 9.0f, x + 5.0f, bar.getBottom() + 9.0f, x, bar.getBottom() + 2.0f);
        g.setColour (mmcolours::accentSoft);
        g.fillPath (tri);
    }

    if (! isSourceCopy())
    {
        const auto& theirs = processor.getComparison().theirs;
        if (theirs.valid && ! isSilent (theirs.integratedLufs))
        {
            const float x = bar.getX() + bar.getWidth() * proportion ((float) theirs.integratedLufs, lufsBarMin, lufsBarMax);
            juce::Path tri;
            tri.addTriangle (x - 5.0f, bar.getY() - 9.0f, x + 5.0f, bar.getY() - 9.0f, x, bar.getY() - 2.0f);
            g.setColour (mmcolours::good.withAlpha (0.9f));
            g.fillPath (tri);
        }
    }

    auto scale = inner.removeFromTop (28).toFloat().withTrimmedTop (10.0f);
    g.setFont (juce::FontOptions (11.0f));
    for (float mark : { -36.0f, -30.0f, -23.0f, -18.0f, -14.0f, -9.0f, -6.0f, 0.0f })
    {
        const float x = bar.getX() + bar.getWidth() * proportion (mark, lufsBarMin, lufsBarMax);
        g.setColour (mmcolours::muted);
        g.drawText (juce::String ((int) mark), juce::Rectangle<float> (x - 20.0f, scale.getY(), 40.0f, 14.0f),
                    juce::Justification::centred);
    }

    // True-peak bar.
    inner.removeFromTop (4);
    auto peakBar = inner.removeFromTop (8).toFloat();
    g.setColour (mmcolours::track);
    g.fillRoundedRectangle (peakBar, 3.0f);
    const float warnX = peakBar.getX() + peakBar.getWidth() * proportion (truePeakWarnDb, peakBarMin, peakBarMax);
    g.setColour (mmcolours::warn.withAlpha (0.12f));
    g.fillRect (peakBar.withLeft (warnX));
    if (peakBarDb > peakBarMin)
    {
        g.setColour (peakBarDb > truePeakWarnDb ? mmcolours::warn : mmcolours::good.withAlpha (0.85f));
        g.fillRoundedRectangle (peakBar.withWidth (peakBar.getWidth() * proportion (peakBarDb, peakBarMin, peakBarMax)), 3.0f);
    }

    g.setColour (mmcolours::muted.withAlpha (0.8f));
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (isSourceCopy() ? "top: loudness (bar short-term, line momentary)   |   bottom: true peak"
                               : "purple = yours   green = comparison   bottom bar = true peak",
                inner.withTrimmedTop (6), juce::Justification::topLeft);
}

namespace
{
    /** Green when close, orange when far. */
    juce::Colour diffColour (double diff, double threshold)
    {
        return std::abs (diff) <= threshold ? mmcolours::good : mmcolours::warn;
    }

    juce::String signedText (double v, int decimals = 1)
    {
        return (v > 0.0 ? "+" : "") + juce::String (v, decimals);
    }
}

void MirrorMirrorEditor::drawComparePanel (juce::Graphics& g, juce::Rectangle<int> area)
{
    using Topic = mm::HintEngine::Topic;

    drawPanel (g, area);
    auto inner = area.reduced (16, 12);
    drawLabel (g, "Compare with", inner.removeFromTop (24));
    inner.removeFromTop (8);

    const auto& c = processor.getComparison();
    const bool vsPre = processor.getCompareWith() == MirrorMirrorProcessor::CompareWith::premaster;

    // Column headings.
    auto header = inner.removeFromTop (18);
    const int labelWidth = 130, colWidth = (header.getWidth() - labelWidth) / 3;
    header.removeFromLeft (labelWidth);
    drawLabel (g, "You", header.removeFromLeft (colWidth), juce::Justification::centredRight);
    drawLabel (g, vsPre ? "Pre-master" : "Reference", header.removeFromLeft (colWidth), juce::Justification::centredRight);
    drawLabel (g, "Difference", header, juce::Justification::centredRight);
    inner.removeFromTop (4);

    struct Row { const char* name; double yours, theirs; Topic topic; const char* unit; };
    const Row rows[] = {
        { "Loudness",       c.yours.integratedLufs, c.theirs.integratedLufs, Topic::loudness, "LUFS" },
        { "Dynamics (PLR)", c.yours.plrDb,          c.theirs.plrDb,          Topic::dynamics, "dB" },
        { "Stereo width",   c.yours.widthPercent,   c.theirs.widthPercent,   Topic::width,    "%" },
        { "True peak",      c.yours.peakDb,         c.theirs.peakDb,         Topic::numTopics, "dBTP" },
    };

    const int rowHeight = juce::jmin (30, inner.getHeight() / 4);
    for (const auto& r : rows)
    {
        auto line = inner.removeFromTop (rowHeight);
        g.setColour (mmcolours::panelEdge.withAlpha (0.6f));
        g.fillRect (line.removeFromBottom (1));

        g.setColour (mmcolours::text.withAlpha (0.85f));
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (r.name, line.removeFromLeft (labelWidth), juce::Justification::centredLeft);

        auto value = [&] (bool valid, double v)
        {
            return valid && v > -200.0 ? juce::String (v, 1) : juce::String ("--");
        };

        g.setFont (juce::FontOptions (15.0f).withStyle ("Bold"));
        g.setColour (mmcolours::accentSoft);
        g.drawText (value (c.yours.valid, r.yours), line.removeFromLeft (colWidth), juce::Justification::centredRight);
        g.setColour (mmcolours::text.withAlpha (0.75f));
        g.drawText (value (c.theirs.valid, r.theirs), line.removeFromLeft (colWidth), juce::Justification::centredRight);

        if (c.yours.valid && c.theirs.valid && r.yours > -200.0 && r.theirs > -200.0)
        {
            const double d = r.yours - r.theirs;
            const double limit = r.topic == Topic::numTopics ? 1.0 : mm::HintEngine::threshold (r.topic);
            g.setColour (diffColour (d, limit));
            g.drawText (signedText (d) + " " + r.unit, line, juce::Justification::centredRight);
        }
    }

    g.setColour (mmcolours::muted.withAlpha (0.8f));
    g.setFont (juce::FontOptions (11.0f));
    const juce::String note = vsPre ? "Last " + juce::String ((int) MirrorMirrorProcessor::liveWindowSeconds) + " s of both, at the same moment."
                                    : "You: last " + juce::String ((int) MirrorMirrorProcessor::liveWindowSeconds) + " s.  Reference: its loop, or the whole song.";
    g.drawText (note, inner, juce::Justification::bottomLeft);
}

void MirrorMirrorEditor::drawTonalPanel (juce::Graphics& g, juce::Rectangle<int> area)
{
    drawPanel (g, area);
    auto inner = area.reduced (16, 12);
    auto title = inner.removeFromTop (24);
    drawLabel (g, "Tonal balance", title);

    g.setFont (juce::FontOptions (11.0f));
    g.setColour (mmcolours::good.withAlpha (0.8f));
    g.drawText (processor.getCompareWith() == MirrorMirrorProcessor::CompareWith::premaster ? "pre-master" : "reference",
                title.removeFromRight (70), juce::Justification::centredRight);
    g.setColour (mmcolours::accentSoft);
    g.drawText ("you  |", title.removeFromRight (40), juce::Justification::centredRight);
    inner.removeFromTop (6);

    const auto& c = processor.getComparison();
    auto labels = inner.removeFromBottom (16);
    auto diffs = inner.removeFromBottom (18);
    inner.removeFromBottom (4);

    // Bars show each band's share of the energy, -36 dB (empty) to 0 dB (all of it).
    constexpr float floorDb = -36.0f;
    const int columnWidth = inner.getWidth() / mm::numBands;

    for (int b = 0; b < mm::numBands; ++b)
    {
        auto column = inner.removeFromLeft (columnWidth).reduced (8, 0);
        auto diffArea = diffs.removeFromLeft (columnWidth);
        auto labelArea = labels.removeFromLeft (columnWidth);

        g.setColour (mmcolours::track);
        g.fillRoundedRectangle (column.toFloat(), 4.0f);

        auto drawBar = [&] (juce::Rectangle<int> slot, bool valid, double db, juce::Colour colour)
        {
            if (! valid)
                return;
            const float p = proportion ((float) db, floorDb, 0.0f);
            auto r = slot.toFloat();
            g.setColour (colour);
            g.fillRoundedRectangle (r.withTop (r.getBottom() - r.getHeight() * p), 3.0f);
        };

        auto halves = column.reduced (4, 4);
        auto leftHalf = halves.removeFromLeft (halves.getWidth() / 2).withTrimmedRight (2);
        auto rightHalf = halves.withTrimmedLeft (2);
        drawBar (leftHalf, c.yours.valid, c.yours.tonalDb[(size_t) b], mmcolours::accentSoft.withAlpha (0.85f));
        drawBar (rightHalf, c.theirs.valid, c.theirs.tonalDb[(size_t) b], mmcolours::good.withAlpha (0.55f));

        if (c.yours.valid && c.theirs.valid)
        {
            const double d = c.yours.tonalDb[(size_t) b] - c.theirs.tonalDb[(size_t) b];
            g.setColour (diffColour (d, mm::HintEngine::threshold (mm::HintEngine::lowEnd)));
            g.setFont (juce::FontOptions (12.5f).withStyle ("Bold"));
            g.drawText (signedText (d), diffArea, juce::Justification::centred);
        }

        drawLabel (g, mm::bandName (b), labelArea, juce::Justification::centred);
    }
}

void MirrorMirrorEditor::drawHints (juce::Graphics& g, juce::Rectangle<int> area)
{
    drawPanel (g, area);
    auto inner = area.reduced (16, 8);
    const auto& hints = processor.getComparison().hints;

    if (hints.empty())
    {
        g.setColour (mmcolours::muted);
        g.setFont (juce::FontOptions (13.0f));
        const auto& c = processor.getComparison();
        g.drawText (c.yours.valid && c.theirs.valid
                        ? "No big differences right now. Hints appear when something stays clearly different for 2 seconds."
                        : "Play your track to see hints here.",
                    inner, juce::Justification::centredLeft);
        return;
    }

    const int lineHeight = inner.getHeight() / 3;
    for (const auto& h : hints)
    {
        auto line = inner.removeFromTop (lineHeight);
        auto dot = line.removeFromLeft (16).toFloat().withSizeKeepingCentre (7.0f, 7.0f);
        g.setColour (mmcolours::warn);
        g.fillEllipse (dot);
        g.setColour (mmcolours::text);
        g.setFont (juce::FontOptions (13.5f));
        g.drawText (juce::String (h.text), line, juce::Justification::centredLeft);
    }
}
