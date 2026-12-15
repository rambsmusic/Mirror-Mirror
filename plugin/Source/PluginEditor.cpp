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
    return { 0, slot * rowHeight, getWidth(), rowHeight - 6 };
}

juce::Rectangle<int> ReferenceList::removeBounds (int slot) const
{
    return rowBounds (slot).removeFromRight (30).withSizeKeepingCentre (22, 22);
}

juce::Rectangle<int> ReferenceList::waveBounds (int slot) const
{
    auto row = rowBounds (slot).reduced (10, 6);
    row.removeFromLeft (22);
    row.removeFromRight (26);
    return row.removeFromBottom (18);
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

    auto inner = row.reduced (10, 6);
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

    auto top = inner.removeFromTop (inner.getHeight() - 20);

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

void ReferenceList::mouseDown (const juce::MouseEvent& e)
{
    draggingRow = -1;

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
                mouseDrag (e);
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

    const auto wave = waveBounds (draggingRow);
    processor.seekReference (draggingRow, (double) (e.x - wave.getX()) / (double) juce::jmax (1, wave.getWidth()));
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

    shown = latest = processor.takeReadings();

    setWantsKeyboardFocus (true);
    setSize (880, 580);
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
                                (juce::Component*) &addButton, (juce::Component*) &matchButton })
        c->setVisible (! sourceCopy);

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
    headerArea = area.removeFromTop (36);
    area.removeFromTop (12);

    footerArea = area.removeFromBottom (34);
    area.removeFromBottom (12);

    if (! isSourceCopy())
    {
        sourceRow = area.removeFromTop (76);
        const int gap = 12;
        const int w = (sourceRow.getWidth() - 2 * gap) / 3;
        auto row = sourceRow;
        trackButton.setBounds (row.removeFromLeft (w));
        row.removeFromLeft (gap);
        referenceButton.setBounds (row.removeFromLeft (w));
        row.removeFromLeft (gap);
        premasterButton.setBounds (row);

        statusArea = area.removeFromTop (30);
        area.removeFromTop (4);
    }

    auto left = area.removeFromLeft (420);
    area.removeFromLeft (14);
    rightArea = area;

    loudnessArea = left.removeFromTop (juce::jmin (196, left.getHeight() - 112));
    left.removeFromTop (12);
    truePeakArea = left;

    // Reference panel: title row with + ADD, then the five slots.
    auto refs = rightArea.reduced (14, 12);
    auto title = refs.removeFromTop (26);
    addButton.setBounds (title.removeFromRight (78).withSizeKeepingCentre (78, 24));
    refs.removeFromTop (8);
    referenceList.setBounds (refs);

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
    drawTruePeakPanel (g, truePeakArea);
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
    g.drawText ("drop files here, click the wave to jump", title.withTrimmedLeft (90).withTrimmedRight (86),
                juce::Justification::centredLeft);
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

    // Three readouts.
    auto tiles = inner.removeFromTop (80);
    const int tileWidth = tiles.getWidth() / 3;
    drawTile (g, tiles.removeFromLeft (tileWidth), "Momentary", formatLufs (shown.momentaryLufs), "LUFS", mmcolours::text);
    drawTile (g, tiles.removeFromLeft (tileWidth), "Short-term", formatLufs (shown.shortTermLufs), "LUFS", mmcolours::text);
    drawTile (g, tiles, "Integrated", formatLufs (shown.integratedLufs), "LUFS", mmcolours::accentSoft);

    inner.removeFromTop (12);

    // Horizontal loudness bar: short-term fill, momentary line, integrated marker.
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

    // Reference loudness marker, so you see where the reference sits.
    if (! isSourceCopy())
    {
        const auto ref = processor.getReferenceInfo (processor.getSelectedReference());
        if (ref.state == MirrorMirrorProcessor::ReferenceInfo::State::ready && ! isSilent (ref.integratedLufs))
        {
            const float x = bar.getX() + bar.getWidth() * proportion ((float) ref.integratedLufs, lufsBarMin, lufsBarMax);
            juce::Path tri;
            tri.addTriangle (x - 5.0f, bar.getY() - 9.0f, x + 5.0f, bar.getY() - 9.0f, x, bar.getY() - 2.0f);
            g.setColour (mmcolours::good.withAlpha (0.9f));
            g.fillPath (tri);
        }
    }

    // Scale.
    auto scale = inner.removeFromTop (28).toFloat().withTrimmedTop (10.0f);
    g.setFont (juce::FontOptions (11.0f));
    for (float mark : { -36.0f, -30.0f, -23.0f, -18.0f, -14.0f, -9.0f, -6.0f, 0.0f })
    {
        const float x = bar.getX() + bar.getWidth() * proportion (mark, lufsBarMin, lufsBarMax);
        g.setColour (mmcolours::muted);
        g.drawText (juce::String ((int) mark), juce::Rectangle<float> (x - 20.0f, scale.getY(), 40.0f, 14.0f),
                    juce::Justification::centred);
    }

    g.setColour (mmcolours::muted.withAlpha (0.8f));
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (isSourceCopy() ? "bar = short-term   |   line = momentary   |   purple = integrated"
                               : "bar = short-term  |  line = momentary  |  purple = integrated  |  green = reference",
                inner, juce::Justification::centredLeft);
}

void MirrorMirrorEditor::drawTruePeakPanel (juce::Graphics& g, juce::Rectangle<int> area)
{
    drawPanel (g, area);
    auto inner = area.reduced (18, 12);

    const bool over = shown.truePeakMaxDb > truePeakWarnDb;
    drawTile (g, inner.removeFromLeft (150), "True peak (max)", formatPeak (shown.truePeakMaxDb), "dBTP",
              over ? mmcolours::warn : mmcolours::text);

    inner.removeFromLeft (10);
    auto barArea = inner.withSizeKeepingCentre (inner.getWidth(), 40);
    auto bar = barArea.removeFromTop (14).toFloat();

    g.setColour (mmcolours::track);
    g.fillRoundedRectangle (bar, 4.0f);

    // Zone above the warning ceiling.
    const float warnX = bar.getX() + bar.getWidth() * proportion (truePeakWarnDb, peakBarMin, peakBarMax);
    g.setColour (mmcolours::warn.withAlpha (0.12f));
    g.fillRect (bar.withLeft (warnX));

    if (peakBarDb > peakBarMin)
    {
        const float p = proportion (peakBarDb, peakBarMin, peakBarMax);
        g.setColour (peakBarDb > truePeakWarnDb ? mmcolours::warn : mmcolours::good.withAlpha (0.85f));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * p), 4.0f);
    }

    g.setFont (juce::FontOptions (11.0f));
    g.setColour (mmcolours::muted);
    auto scale = barArea.toFloat().withTrimmedTop (6.0f);
    for (float mark : { -24.0f, -18.0f, -12.0f, -6.0f, -3.0f, 0.0f, 3.0f })
    {
        const float x = bar.getX() + bar.getWidth() * proportion (mark, peakBarMin, peakBarMax);
        g.drawText (juce::String ((int) mark), juce::Rectangle<float> (x - 15.0f, scale.getY(), 30.0f, 14.0f),
                    juce::Justification::centred);
    }
}
