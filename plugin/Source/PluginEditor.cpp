#include "PluginEditor.h"

namespace
{
    constexpr int frameRateHz = 30;

    juce::String formatLufs (double lufs)
    {
        return lufs <= -70.0 ? juce::String ("--") : juce::String (lufs, 1);
    }

    /** A project saved before the dashboard, or a small screen, must still get a usable window. */
    constexpr int minWidth = 860, minHeight = 660, maxWidth = 2200, maxHeight = 1500;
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
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5b3bab), bounds.getX(), bounds.getY(),
                                                 juce::Colour (0xff33245c), bounds.getRight(), bounds.getBottom(), false));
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
ReferenceWave::ReferenceWave (MirrorMirrorProcessor& p) : processor (p)
{
    setTooltip ("Click to jump, drag to mark a loop");
}

double ReferenceWave::proportionAt (int x) const
{
    return juce::jlimit (0.0, 1.0, (double) x / (double) juce::jmax (1, getWidth()));
}

void ReferenceWave::paint (juce::Graphics& g)
{
    const int slot = processor.getSelectedReference();
    const auto info = processor.getReferenceInfo (slot);
    const auto area = getLocalBounds().toFloat();

    if (info.overview == nullptr || info.overview->empty())
    {
        g.setColour (info.state == MirrorMirrorProcessor::ReferenceInfo::State::failed ? mmcolours::warn : mmcolours::muted);
        g.setFont (uiFont (13.5f));
        const juce::String text = info.state == MirrorMirrorProcessor::ReferenceInfo::State::loading ? "Loading..."
                                  : info.error.isNotEmpty() ? info.error : juce::String ("Drop up to 3 reference tracks here (WAV, AIFF or MP3)");
        g.drawText (text, getLocalBounds().withTrimmedLeft (6), juce::Justification::centredLeft);
        return;
    }

    const auto loop = processor.getLoop (slot);
    const float loopX0 = area.getWidth() * (float) loop.start, loopX1 = area.getWidth() * (float) loop.end;
    if (loop.active)
    {
        g.setColour (mmcolours::accent.withAlpha (0.22f));
        g.fillRoundedRectangle (loopX0, 0.0f, loopX1 - loopX0, area.getHeight(), 3.0f);
        g.setColour (mmcolours::accent);
        g.fillRect (loopX0, 0.0f, 1.5f, area.getHeight());
        g.fillRect (loopX1 - 1.5f, 0.0f, 1.5f, area.getHeight());
    }

    const auto& points = *info.overview;
    const int columns = juce::jmax (1, getWidth() / 3);
    const float playX = area.getWidth() * (float) info.position;
    const float loudest = juce::jmax (0.01f, *std::max_element (points.begin(), points.end()));
    for (int c = 0; c < columns; ++c)
    {
        const float x = (float) c * 3.0f;
        float peak = 0.0f;
        const int from = c * (int) points.size() / columns, to = juce::jmax (from + 1, (c + 1) * (int) points.size() / columns);
        for (int i = from; i < to && i < (int) points.size(); ++i)
            peak = juce::jmax (peak, points[(size_t) i]);

        // Squared, so drops and breaks look clearly different even in loud masters.
        const float shape = peak / loudest;
        const float h = juce::jmax (1.5f, shape * shape * (area.getHeight() - 4.0f));
        const bool inside = ! loop.active || (x >= loopX0 && x <= loopX1);
        g.setColour (inside ? mmcolours::accentSoft.withAlpha (x < playX ? 0.95f : 0.55f) : mmcolours::muted.withAlpha (0.4f));
        g.fillRect (x, area.getCentreY() - h * 0.5f, 2.0f, h);
    }

    g.setColour (mmcolours::text);
    g.fillRect (playX - 0.75f, 0.0f, 1.5f, area.getHeight());
}

void ReferenceWave::mouseDown (const juce::MouseEvent& e)
{
    dragMoved = false;
    dragStart = proportionAt (e.x);
}

void ReferenceWave::mouseDrag (const juce::MouseEvent& e)
{
    if (std::abs (e.getDistanceFromDragStartX()) > 4)
    {
        dragMoved = true;
        processor.setLoop (processor.getSelectedReference(), dragStart, proportionAt (e.x));
        repaint();
    }
}

void ReferenceWave::mouseUp (const juce::MouseEvent& e)
{
    if (! dragMoved)
        processor.seekReference (processor.getSelectedReference(), proportionAt (e.x));
    repaint();
}

//==============================================================================
MirrorMirrorEditor::MirrorMirrorEditor (MirrorMirrorProcessor& p)
    : AudioProcessorEditor (p), processor (p)
{
    setLookAndFeel (&lookAndFeel);

    for (juce::Component* c : { (juce::Component*) &viewTabs, (juce::Component*) &addViewButton, (juce::Component*) &viewMenuButton,
                                (juce::Component*) &setupButton, (juce::Component*) &trackButton, (juce::Component*) &referenceButton,
                                (juce::Component*) &premasterButton, (juce::Component*) &referenceTabs, (juce::Component*) &referenceMenuButton,
                                (juce::Component*) &wave, (juce::Component*) &loopButton, (juce::Component*) &listenTabs,
                                (juce::Component*) &bandButton, (juce::Component*) &addWindowButton, (juce::Component*) &dashboard })
        addAndMakeVisible (c);

    for (auto* b : { &addViewButton, &addWindowButton })
    {
        b->setWantsKeyboardFocus (false);
        b->setMouseClickGrabsKeyboardFocus (false);
    }

    trackButton.onClick     = [this] { choose (MirrorMirrorProcessor::Source::track); };
    referenceButton.onClick = [this] { choose (MirrorMirrorProcessor::Source::reference); };
    premasterButton.onClick = [this] { choose (MirrorMirrorProcessor::Source::premaster); };

    viewTabs.onSelect = [this] (int i) { selectView (i); };
    addViewButton.setTooltip ("New view");
    addViewButton.onClick = [this] { addView(); };
    viewMenuButton.setTooltip ("Rename, duplicate or delete this view");
    viewMenuButton.onClick = [this] { showViewMenu(); };
    setupButton.onClick = [this] { showSetupMenu(); };

    referenceTabs.setItems ({ "1", "2", "3" });
    referenceTabs.onSelect = [this] (int i)
    {
        if (processor.getReferenceInfo (i).state == MirrorMirrorProcessor::ReferenceInfo::State::empty)
            browseForReferences();
        else
            processor.selectReference (i);
        updateControls();
    };
    referenceMenuButton.onClick = [this]
    {
        if (processor.getNumReferences() == 0 && processor.getSelectedReference() < 0)
            browseForReferences();
        else
            showReferenceMenu();
    };
    loopButton.onClick = [this] { showLoopMenu(); };

    listenTabs.setItems ({ "STEREO", "MONO", "MID", "SIDE" });
    listenTabs.onSelect = [this] (int i) { processor.setListenMode ((mm::ListenMode) i); updateControls(); };
    bandButton.setTooltip ("Hear one frequency range alone, in your track, the reference or the pre-master");
    bandButton.onClick = [this] { showBandMenu(); };
    addWindowButton.onClick = [this] { showAddWindowMenu(); };

    dashboard.onChange = [this] { saveLayout(); };
    dashboard.onMessage = [this] (const juce::String& m) { showMessage (m); };
    dashboard.onDetach = [this] (WindowSpec spec, juce::Rectangle<int> screen)
    {
        spec.screen = screen;
        addFloating (spec);
        saveLayout();
    };

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (minWidth, minHeight, maxWidth, maxHeight);
    layout = DashboardLayout::fromXml (processor.getLayoutXml());
    setSize (juce::jlimit (minWidth, maxWidth, layout.width), juce::jlimit (minHeight, maxHeight, layout.height));
    status = processor.getStatus();
    shown = processor.getMeters();
    updateTabs();
    updateControls();
    startTimerHz (frameRateHz); // the first tick fills the dashboard, once the window is on screen
}

MirrorMirrorEditor::~MirrorMirrorEditor()
{
    stopTimer();
    floating.clear();
    setLookAndFeel (nullptr);
}

//==============================================================================
// Views and windows.

void MirrorMirrorEditor::loadLayout()
{
    layoutReady = false;
    layoutGeneration = processor.getLayoutGeneration();
    layout = DashboardLayout::fromXml (processor.getLayoutXml());
    floating.clear();
    for (const auto& w : layout.floating)
        addFloating (w);
    dashboard.setWindows (layout.views[(size_t) layout.current].windows);
    updateTabs();
    layoutReady = true;
}

void MirrorMirrorEditor::saveLayout()
{
    if (! layoutReady)
        return;

    layout.views[(size_t) layout.current].windows = dashboard.getWindows();
    layout.floating.clear();
    for (const auto& f : floating)
    {
        f->panel.spec.screen = f->getBounds();
        layout.floating.push_back (f->panel.spec);
    }
    layout.width = getWidth();
    layout.height = getHeight();
    processor.setLayoutXml (layout.toXml());
}

void MirrorMirrorEditor::updateTabs()
{
    juce::StringArray names;
    for (const auto& v : layout.views)
        names.add (v.name);
    viewTabs.setItems (names);
    viewTabs.setSelected (layout.current);
    addViewButton.setEnabled (layout.views.size() < 6);
    resized();
}

void MirrorMirrorEditor::selectView (int i)
{
    if (i == layout.current || i < 0 || i >= (int) layout.views.size())
        return;
    nameEditor.reset();
    saveLayout();
    layout.current = i;
    dashboard.setWindows (layout.views[(size_t) i].windows);
    updateTabs();
    saveLayout();
}

void MirrorMirrorEditor::addView()
{
    if (layout.views.size() >= 6)
        return;
    saveLayout();
    layout.views.push_back ({ "View " + juce::String ((int) layout.views.size() + 1),
                              { { PanelKind::tonal, Subject::reference, { 0, 0, 12, 8 }, {} } } });
    selectView ((int) layout.views.size() - 1);
}

void MirrorMirrorEditor::renameView()
{
    nameEditor = std::make_unique<juce::TextEditor>();
    auto& ed = *nameEditor;
    const int n = juce::jmax (1, (int) layout.views.size());
    const auto tabs = viewTabs.getBounds();
    ed.setBounds (tabs.withWidth (juce::jmax (110, tabs.getWidth() / n)).withX (tabs.getX() + tabs.getWidth() * layout.current / n));
    ed.setFont (uiFont (14.0f, true));
    ed.setInputRestrictions (14);
    ed.setText (layout.views[(size_t) layout.current].name, false);
    addAndMakeVisible (ed);
    ed.selectAll();
    ed.grabKeyboardFocus();

    auto finish = [this] (bool keep)
    {
        if (nameEditor == nullptr)
            return;
        const auto text = nameEditor->getText().trim();
        if (keep && text.isNotEmpty())
            layout.views[(size_t) layout.current].name = text;
        // The editor is calling us: delete it once it is done.
        const SafePointer<MirrorMirrorEditor> safe (this);  // a local: MSVC rejects `this` in a nested init-capture
        juce::MessageManager::callAsync ([safe]
        {
            if (safe != nullptr)
            {
                safe->nameEditor.reset();
                safe->updateTabs();
                safe->saveLayout();
            }
        });
    };
    ed.onReturnKey = [finish] { finish (true); };
    ed.onFocusLost = [finish] { finish (true); };
    ed.onEscapeKey = [finish] { finish (false); };
}

void MirrorMirrorEditor::addFloating (WindowSpec spec)
{
    auto f = std::make_unique<FloatingPanel> (processor, lookAndFeel, spec);
    auto* raw = f.get();
    f->onMoved = [this] { saveLayout(); };
    f->onKey = [this] (const juce::KeyPress& k) { return keyPressed (k); };
    f->panel.onChange = [this] { saveLayout(); };
    f->panel.onDuplicate = [this, raw] (Panel& panel)
    {
        auto copy = panel.spec;
        copy.screen = raw->getBounds().translated (30, 30);
        addFloating (copy);
        saveLayout();
    };

    auto remove = [this, raw] (bool dock)
    {
        const SafePointer<MirrorMirrorEditor> safe (this);
        const SafePointer<FloatingPanel> target (raw);
        juce::MessageManager::callAsync ([safe, target, dock]
        {
            if (safe == nullptr || target == nullptr)
                return;
            if (dock && ! safe->dashboard.addWindow (target->panel.spec))
                return; // no room in this view
            auto& list = safe->floating;
            list.erase (std::remove_if (list.begin(), list.end(), [&] (const auto& p) { return p.get() == target.getComponent(); }), list.end());
            safe->saveLayout();
        });
    };
    f->panel.onDetach = [remove] (Panel&) { remove (true); };
    f->panel.onClose = [remove] (Panel&) { remove (false); };
    floating.push_back (std::move (f));
}

//==============================================================================
// Menus.

void MirrorMirrorEditor::showMenu (juce::PopupMenu& menu, juce::Component& target, std::function<void (int)> action)
{
    menu.setLookAndFeel (&lookAndFeel);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target).withDeletionCheck (*this).withStandardItemHeight (30),
                        [safe = SafePointer<MirrorMirrorEditor> (this), action = std::move (action)] (int result)
    {
        if (safe != nullptr && result > 0)
        {
            action (result);
            safe->updateControls();
        }
    });
}

void MirrorMirrorEditor::showReferenceMenu()
{
    const int sel = processor.getSelectedReference();
    const bool full = processor.getNumReferences() >= MirrorMirrorProcessor::maxReferences;
    juce::PopupMenu menu;
    menu.addItem (1, "Add a reference...", ! full);
    menu.addItem (2, "Remove this reference", sel >= 0);
    showMenu (menu, referenceMenuButton, [this, sel] (int r)
    {
        if (r == 1)
            browseForReferences();
        else
            processor.removeReference (sel);
    });
}

void MirrorMirrorEditor::showLoopMenu()
{
    const bool tempo = processor.getHostBpm() > 0.0;
    juce::PopupMenu menu;
    menu.addItem (1, "Off (whole song)", true, ! processor.getLoop (processor.getSelectedReference()).active);
    menu.addSeparator();
    menu.addItem (2, "10 seconds from here");
    menu.addItem (3, "30 seconds from here");
    menu.addItem (4, tempo ? "8 bars from here" : "8 bars (press play in the DAW first)", tempo);
    menu.addItem (5, tempo ? "16 bars from here" : "16 bars (press play in the DAW first)", tempo);
    menu.addSeparator();
    menu.addItem (6, "Or drag on the waveform", false);
    showMenu (menu, loopButton, [this] (int r) { applyLoop (r - 1); });
}

void MirrorMirrorEditor::showBandMenu()
{
    juce::PopupMenu menu;
    const int current = processor.getListenBand();
    menu.addItem (1, "All", true, current < 0);
    for (int b = 0; b < mm::numBands; ++b)
        menu.addItem (b + 2, juce::String (mm::bandName (b)) + "  (" + mm::bandRangeText (b) + ")", true, b == current);
    showMenu (menu, bandButton, [this] (int r) { processor.setListenBand (r - 2); });
}

void MirrorMirrorEditor::showSetupMenu()
{
    using Role = MirrorMirrorProcessor::Role;
    juce::PopupMenu menu;
    if (! isSourceCopy())
        menu.addItem (1, "Loudness match", true, processor.isMatchEnabled());
    menu.addItem (2, "Reset meters");
    menu.addSectionHeader ("This copy is at");
    menu.addItem (3, "End of chain (normal use)", true, ! isSourceCopy());
    menu.addItem (4, "Start of chain (sends the pre-master)", true, isSourceCopy());
    if (! isSourceCopy())
    {
        menu.addSeparator();
        menu.addItem (5, "Restore the original views");
    }
    showMenu (menu, setupButton, [this] (int r)
    {
        switch (r)
        {
            case 1: processor.setMatchEnabled (! processor.isMatchEnabled()); break;
            case 2: processor.requestReset(); break;
            case 3: setRole (Role::main); break;
            case 4: setRole (Role::premasterSource); break;
            case 5: processor.setLayoutXml ({}); loadLayout(); saveLayout(); break;
            default: break;
        }
    });
}

void MirrorMirrorEditor::showAddWindowMenu()
{
    juce::PopupMenu menu;
    for (int k = 0; k < (int) PanelKind::numKinds; ++k)
        menu.addItem (k + 1, getPanelName ((PanelKind) k));
    showMenu (menu, addWindowButton, [this] (int r)
    {
        const auto kind = (PanelKind) (r - 1);
        dashboard.addWindow ({ kind, isComparison (kind) ? Subject::reference : Subject::track, {}, {} });
    });
}

void MirrorMirrorEditor::showViewMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, "Rename");
    menu.addItem (2, "Duplicate", layout.views.size() < 6);
    menu.addItem (3, "Delete", layout.views.size() > 1);
    showMenu (menu, viewMenuButton, [this] (int r)
    {
        if (r == 1)
        {
            renameView();
        }
        else if (r == 2)
        {
            saveLayout();
            auto copy = layout.views[(size_t) layout.current];
            copy.name = copy.name.substring (0, 12) + " 2";
            layout.views.push_back (copy);
            selectView ((int) layout.views.size() - 1);
        }
        else if (r == 3 && layout.views.size() > 1)
        {
            layout.views.erase (layout.views.begin() + layout.current);
            layout.current = juce::jmax (0, layout.current - 1);
            dashboard.setWindows (layout.views[(size_t) layout.current].windows);
            updateTabs();
            saveLayout();
        }
    });
}

//==============================================================================
void MirrorMirrorEditor::choose (MirrorMirrorProcessor::Source s)
{
    using Source = MirrorMirrorProcessor::Source;

    if (s == Source::reference && processor.getNumReferences() == 0)
        showMessage ("Add a reference first: drop a file on the plugin.");
    else if (s == Source::premaster && ! processor.getStatus().premasterLinked)
        showMessage ("Pre-master: put a second copy first on the master bus, Setup > Start of chain.");

    processor.setSource (s);
    updateControls();
}

void MirrorMirrorEditor::setRole (MirrorMirrorProcessor::Role r)
{
    processor.setRole (r);
    updateControls();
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
        default: processor.setLoopBars (slot, kind == 3 ? 8 : 16); break;
    }
}

void MirrorMirrorEditor::showMessage (const juce::String& m)
{
    message = m;
    messageTicks = frameRateHz * 6;
    repaint (messageArea);
}

void MirrorMirrorEditor::updateControls()
{
    using Source = MirrorMirrorProcessor::Source;
    using State = MirrorMirrorProcessor::ReferenceInfo::State;

    const bool sourceCopy = isSourceCopy();
    for (juce::Component* c : { (juce::Component*) &viewTabs, (juce::Component*) &addViewButton, (juce::Component*) &viewMenuButton,
                                (juce::Component*) &trackButton, (juce::Component*) &referenceButton, (juce::Component*) &premasterButton,
                                (juce::Component*) &referenceTabs, (juce::Component*) &referenceMenuButton, (juce::Component*) &wave,
                                (juce::Component*) &loopButton, (juce::Component*) &listenTabs, (juce::Component*) &bandButton,
                                (juce::Component*) &addWindowButton, (juce::Component*) &dashboard })
        c->setVisible (! sourceCopy);
    for (auto& f : floating)
        f->setVisible (! sourceCopy);

    const auto source = processor.getSource();
    trackButton.setToggleState (source == Source::track, juce::dontSendNotification);
    referenceButton.setToggleState (source == Source::reference, juce::dontSendNotification);
    premasterButton.setToggleState (source == Source::premaster, juce::dontSendNotification);

    // Subtitles: loudness, and how much it is turned down for the match.
    const auto pair = [this] (float db) { return processor.isMatchEnabled() && db < -0.05f ? ", turned down " + juce::String (-db, 1) + " dB" : juce::String(); };
    trackButton.setSubtitle (formatLufs (shown.integratedLufs) + " LUFS" + pair (status.trackMatchDb));

    const int sel = processor.getSelectedReference();
    const auto ref = processor.getReferenceInfo (sel);
    const bool haveRef = ref.state == State::ready;
    const bool otherIsPre = source == Source::premaster;
    referenceButton.setAvailable (haveRef);
    referenceButton.setSubtitle (haveRef ? formatLufs (ref.integratedLufs) + " LUFS" + (otherIsPre ? juce::String() : pair (status.otherMatchDb))
                                         : (ref.state == State::loading ? "Loading..." : "No reference loaded"));
    premasterButton.setAvailable (status.premasterLinked);
    premasterButton.setSubtitle (status.premasterLinked
                                     ? formatLufs (status.premasterLufs) + " LUFS" + (status.premasterAligned ? (otherIsPre ? pair (status.otherMatchDb) : juce::String())
                                                                                                             : juce::String (", lining up..."))
                                     : "Not connected, see Setup");

    referenceTabs.setSelected (sel);
    for (int i = 0; i < MirrorMirrorProcessor::maxReferences; ++i)
        referenceTabs.setDimmed (i, processor.getReferenceInfo (i).state == State::empty);
    referenceMenuButton.setText (ref.name.isNotEmpty() ? ref.name : juce::String ("Add a reference"));

    const auto loop = processor.getLoop (sel);
    juce::String loopText = "Loop: Off";
    if (loop.active)
    {
        // Whole bars at the DAW tempo read as bars, anything else as seconds.
        const double seconds = (loop.end - loop.start) * ref.lengthSeconds;
        const double bars = seconds * processor.getHostBpm() / 60.0 / processor.getHostBeatsPerBar();
        const int whole = juce::roundToInt (bars);
        loopText = whole > 0 && std::abs (bars - whole) < 0.01 ? "Loop: " + juce::String (whole) + (whole == 1 ? " bar" : " bars")
                                                               : "Loop: " + juce::String (seconds, 1) + " s";
    }
    loopButton.setText (loopText);
    loopButton.setEnabled (haveRef);

    listenTabs.setSelected ((int) processor.getListenMode());
    const int band = processor.getListenBand();
    bandButton.setText ("Band: " + juce::String (band < 0 ? "All" : mm::bandName (band)));
    bandButton.setLit (band >= 0);
}

void MirrorMirrorEditor::timerCallback()
{
    // First tick, or the DAW has loaded a project behind our back.
    if (layoutGeneration != processor.getLayoutGeneration())
    {
        const bool first = layoutGeneration < 0;
        loadLayout();
        if (! first)
            setSize (juce::jlimit (minWidth, maxWidth, layout.width), juce::jlimit (minHeight, maxHeight, layout.height));
    }

    status = processor.getStatus();

    // Numbers change 10 times per second so they stay readable.
    if (++tick % 3 == 0)
    {
        shown = processor.getMeters();
        updateControls();
    }

    if (messageTicks > 0 && --messageTicks == 0)
    {
        message.clear();
        repaint (messageArea);
    }

    if (isSourceCopy())
    {
        repaint();
        return;
    }

    if (tick % 2 == 0)
        wave.repaint();
    dashboard.tick();
    for (auto& f : floating)
        f->panel.tick();
}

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

void MirrorMirrorEditor::fileDragEnter (const juce::StringArray&, int, int) { dropHighlight = true; repaint(); }
void MirrorMirrorEditor::fileDragExit (const juce::StringArray&)            { dropHighlight = false; repaint(); }

void MirrorMirrorEditor::filesDropped (const juce::StringArray& paths, int, int)
{
    dropHighlight = false; repaint();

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
        showMessage ("All 3 reference slots are full. Remove one to add another.");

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
    auto area = getLocalBounds().reduced (18, 16);

    auto header = area.removeFromTop (36);
    setupButton.setBounds (header.removeFromRight (setupButton.getIdealWidth()));
    header.removeFromRight (8);
    viewMenuButton.setBounds (header.removeFromRight (viewMenuButton.getIdealWidth()));
    header.removeFromRight (8);
    addViewButton.setBounds (header.removeFromRight (36));
    header.removeFromRight (8);
    const int views = juce::jmax (1, (int) layout.views.size());
    const int tabWidth = juce::jmin (88, juce::jmax (60, (header.getWidth() - 250) / views));
    viewTabs.setBounds (header.removeFromRight (tabWidth * views));
    logoArea = header;
    area.removeFromTop (12);
    contentArea = area;

    auto sources = area.removeFromTop (70);
    const int gap = 12, w = (sources.getWidth() - 2 * gap) / 3;
    trackButton.setBounds (sources.removeFromLeft (w));
    sources.removeFromLeft (gap);
    referenceButton.setBounds (sources.removeFromLeft (w));
    sources.removeFromLeft (gap);
    premasterButton.setBounds (sources);
    area.removeFromTop (12);

    auto refs = area.removeFromTop (40);
    referenceTabs.setBounds (refs.removeFromLeft (108).withSizeKeepingCentre (108, 36));
    refs.removeFromLeft (10);
    referenceMenuButton.setBounds (refs.removeFromLeft (190).withSizeKeepingCentre (190, 36));
    refs.removeFromLeft (12);
    loopButton.setBounds (refs.removeFromRight (122).withSizeKeepingCentre (122, 36));
    refs.removeFromRight (12);
    wave.setBounds (refs);
    area.removeFromTop (10);

    auto listenRow = area.removeFromTop (36);
    listenLabelArea = listenRow.removeFromLeft (52);
    listenTabs.setBounds (listenRow.removeFromLeft (288));
    listenRow.removeFromLeft (10);
    bandButton.setBounds (listenRow.removeFromLeft (142));
    addWindowButton.setBounds (listenRow.removeFromRight (124));
    messageArea = listenRow.reduced (12, 0);
    area.removeFromTop (12);

    dashboard.setBounds (area);
    saveLayout();
}

void MirrorMirrorEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (mmcolours::background.brighter (0.04f), 0.0f, 0.0f,
                                             mmcolours::background, 0.0f, (float) getHeight(), false));
    g.fillAll();

    // Small mirrored mark: two facing arcs.
    auto logo = logoArea;
    const auto mark = logo.removeFromLeft (28).toFloat().withSizeKeepingCentre (22.0f, 22.0f);
    g.setColour (mmcolours::accent);
    g.drawEllipse (mark.withTrimmedRight (8.0f), 1.6f);
    g.setColour (mmcolours::accentSoft.withAlpha (0.55f));
    g.drawEllipse (mark.withTrimmedLeft (8.0f), 1.6f);
    logo.removeFromLeft (8);
    g.setColour (mmcolours::text);
    g.setFont (juce::FontOptions (18.0f).withStyle ("Bold").withKerningFactor (0.18f));
    g.drawText ("MIRROR MIRROR", logo, juce::Justification::centredLeft);

    if (isSourceCopy())
    {
        drawSourceCopyPanel (g, contentArea.withHeight (juce::jmin (270, contentArea.getHeight())));
        return;
    }

    g.setColour (mmcolours::muted);
    g.setFont (uiFont (14.0f));
    g.drawText ("Listen", listenLabelArea, juce::Justification::centredLeft);

    const juce::String notice = message.isNotEmpty() ? message : (status.offline ? juce::String ("Exporting: audio passes untouched.") : juce::String());
    g.setColour (mmcolours::warn);
    g.setFont (uiFont (13.0f));
    g.drawFittedText (notice, messageArea, juce::Justification::centredLeft, 2, 0.85f);
}

void MirrorMirrorEditor::paintOverChildren (juce::Graphics& g)
{
    if (dropHighlight)
    {
        g.setColour (mmcolours::accent.withAlpha (0.12f));
        g.fillAll();
        g.setColour (mmcolours::accent);
        g.drawRect (getLocalBounds(), 3);
    }
}

void MirrorMirrorEditor::drawSourceCopyPanel (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (mmcolours::panel);
    g.fillRoundedRectangle (area.toFloat(), 11.0f);
    auto inner = area.reduced (22, 18);

    g.setColour (mmcolours::muted);
    g.setFont (uiFont (13.0f, true));
    g.drawText ("PRE-MASTER SOURCE", inner.removeFromTop (18), juce::Justification::centredLeft);
    inner.removeFromTop (10);

    g.setColour (status.premasterSourceActive ? mmcolours::good : mmcolours::warn);
    g.setFont (juce::FontOptions (20.0f).withStyle ("Bold"));
    g.drawText (status.premasterSourceActive ? "Sending" : "Not sending", inner.removeFromTop (30), juce::Justification::centredLeft);
    inner.removeFromTop (10);

    g.setColour (mmcolours::text.withAlpha (0.85f));
    g.setFont (juce::FontOptions (13.5f));
    g.drawFittedText ("This copy passes audio through untouched and sends the sound before your mastering chain "
                      "to the Mirror Mirror at the end of the chain.\n\n"
                      "Put this copy first on your master bus, and the main copy last (Setup > End of chain). "
                      "Then press PRE-MASTER (or key 3) in the main copy to hear the difference, level-matched.",
                      inner.removeFromTop (150), juce::Justification::topLeft, 10, 1.0f);
}
