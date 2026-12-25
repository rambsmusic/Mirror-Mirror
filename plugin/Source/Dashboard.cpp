#include "Dashboard.h"

namespace
{
    using Cell = juce::Rectangle<int>;
    using Layout = DashboardLayout;

    const Cell wholeGrid { 0, 0, Layout::columns, Layout::rows };

    /** A comparison needs something to compare with; the other windows can show any source. */
    Subject validSubject (PanelKind k, Subject s)
    {
        return isComparison (k) && s == Subject::track ? Subject::reference : s;
    }

    juce::XmlElement* write (const WindowSpec& w)
    {
        auto* x = new juce::XmlElement ("Window");
        x->setAttribute ("kind", (int) w.kind);
        x->setAttribute ("subject", (int) w.subject);
        x->setAttribute ("cell", w.cell.toString());
        x->setAttribute ("screen", w.screen.toString());
        return x;
    }

    WindowSpec read (const juce::XmlElement& x)
    {
        WindowSpec w;
        w.kind = (PanelKind) juce::jlimit (0, (int) PanelKind::numKinds - 1, x.getIntAttribute ("kind"));
        w.subject = validSubject (w.kind, (Subject) juce::jlimit (0, 2, x.getIntAttribute ("subject", 1)));
        w.cell = Cell::fromString (x.getStringAttribute ("cell"));
        w.screen = Cell::fromString (x.getStringAttribute ("screen"));
        return w;
    }
}

//==============================================================================
DashboardLayout DashboardLayout::makeDefault()
{
    DashboardLayout l;
    l.views.push_back ({ "Mix", { { PanelKind::tonal, Subject::reference, { 0, 0, 7, 8 }, {} },
                                  { PanelKind::levels, Subject::reference, { 7, 0, 5, 8 }, {} } } });
    l.views.push_back ({ "Stereo", { { PanelKind::correlation, Subject::track, { 0, 0, 6, 4 }, {} },
                                     { PanelKind::correlation, Subject::reference, { 6, 0, 6, 4 }, {} },
                                     { PanelKind::panorama, Subject::track, { 0, 4, 6, 4 }, {} },
                                     { PanelKind::panorama, Subject::reference, { 6, 4, 6, 4 }, {} } } });
    l.views.push_back ({ "Notes", { { PanelKind::notes, Subject::reference, { 0, 0, 12, 8 }, {} } } });
    return l;
}

juce::String DashboardLayout::toXml() const
{
    juce::XmlElement root ("Layout");
    root.setAttribute ("current", current);
    root.setAttribute ("width", width);
    root.setAttribute ("height", height);

    for (const auto& v : views)
    {
        auto* x = root.createNewChildElement ("View");
        x->setAttribute ("name", v.name);
        for (const auto& w : v.windows)
            x->addChildElement (write (w));
    }

    auto* f = root.createNewChildElement ("Floating");
    for (const auto& w : floating)
        f->addChildElement (write (w));

    return root.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}

DashboardLayout DashboardLayout::fromXml (const juce::String& text)
{
    auto root = text.isNotEmpty() ? juce::parseXML (text) : nullptr;
    if (root == nullptr || ! root->hasTagName ("Layout"))
        return makeDefault();

    DashboardLayout l;
    for (auto* x : root->getChildWithTagNameIterator ("View"))
    {
        View v;
        v.name = x->getStringAttribute ("name", "View");
        for (auto* w : x->getChildWithTagNameIterator ("Window"))
        {
            const auto spec = read (*w);
            bool fits = wholeGrid.contains (spec.cell) && spec.cell.getWidth() >= minColumns && spec.cell.getHeight() >= minRows;
            for (const auto& other : v.windows)
                fits = fits && ! other.cell.intersects (spec.cell);
            if (fits)
                v.windows.push_back (spec);
        }
        l.views.push_back (std::move (v));
    }

    if (l.views.empty())
        return makeDefault();

    if (auto* f = root->getChildByName ("Floating"))
        for (auto* w : f->getChildWithTagNameIterator ("Window"))
            l.floating.push_back (read (*w));

    l.current = juce::jlimit (0, (int) l.views.size() - 1, root->getIntAttribute ("current"));
    l.width = root->getIntAttribute ("width", l.width);
    l.height = root->getIntAttribute ("height", l.height);
    return l;
}

//==============================================================================
Panel::Panel (MirrorMirrorProcessor& p, juce::LookAndFeel& look, WindowSpec s, bool isFloating)
    : spec (std::move (s)), processor (p), menuLook (look), floating (isFloating)
{
    for (juce::Component* c : { (juce::Component*) &kindButton, (juce::Component*) &subjectButton, (juce::Component*) &duplicateButton,
                                (juce::Component*) &detachButton, (juce::Component*) &closeButton })
        addAndMakeVisible (c);

    if (floating)
        detachButton.setIcon (IconButton::Icon::dock, "Put it back in the plugin");

    kindButton.onClick      = [this] { showKindMenu(); };
    subjectButton.onClick   = [this] { showSubjectMenu(); };
    duplicateButton.onClick = [this] { if (onDuplicate) onDuplicate (*this); };
    detachButton.onClick    = [this] { if (onDetach) onDetach (*this); };
    closeButton.onClick     = [this] { if (onClose) onClose (*this); };

    apply (spec.kind, spec.subject);
}

juce::String Panel::subjectText (PanelKind kind, Subject s) const
{
    const juce::String name = s == Subject::track ? "Your track" : (s == Subject::reference ? "Reference" : "Pre-master");
    return isComparison (kind) ? "vs " + name : name;
}

void Panel::apply (PanelKind kind, Subject subject)
{
    subject = validSubject (kind, subject);
    if (content == nullptr || kind != spec.kind)
    {
        content = PanelContent::create (kind, processor, subject);
        addAndMakeVisible (*content);
    }
    else
    {
        content->setSubject (subject);
    }

    spec.kind = kind;
    spec.subject = subject;
    kindButton.setText (getPanelName (kind));
    subjectButton.setText (subjectText (kind, subject));
    resized();
}

void Panel::showKindMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&menuLook);
    for (int k = 0; k < (int) PanelKind::numKinds; ++k)
        menu.addItem (k + 1, getPanelName ((PanelKind) k), true, k == (int) spec.kind);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (kindButton).withDeletionCheck (*this).withStandardItemHeight (30),
                        [safe = juce::Component::SafePointer<Panel> (this)] (int result)
    {
        if (safe == nullptr || result <= 0)
            return;
        // Going from a comparison to a single source, your own track is the natural start.
        const auto kind = (PanelKind) (result - 1);
        const bool toSingle = isComparison (safe->spec.kind) && ! isComparison (kind);
        safe->apply (kind, toSingle ? Subject::track : safe->spec.subject);
        if (safe->onChange)
            safe->onChange();
    });
}

void Panel::showSubjectMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&menuLook);
    for (auto s : { Subject::track, Subject::reference, Subject::premaster })
        if (validSubject (spec.kind, s) == s)
            menu.addItem ((int) s + 1, subjectText (spec.kind, s), true, s == spec.subject);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (subjectButton).withDeletionCheck (*this).withStandardItemHeight (30),
                        [safe = juce::Component::SafePointer<Panel> (this)] (int result)
    {
        if (safe == nullptr || result <= 0)
            return;
        safe->apply (safe->spec.kind, (Subject) (result - 1));
        if (safe->onChange)
            safe->onChange();
    });
}

bool Panel::inCorner (juce::Point<int> p) const
{
    return p.x > getWidth() - 20 && p.y > getHeight() - 20;
}

void Panel::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (mmcolours::panel);
    g.fillRoundedRectangle (bounds, floating ? 0.0f : 11.0f);
    g.setColour (floating ? mmcolours::accentDeep : mmcolours::panelEdge);
    g.drawRoundedRectangle (bounds, floating ? 0.0f : 11.0f, 1.0f);
}

void Panel::paintOverChildren (juce::Graphics& g)
{
    // Resize grip.
    const auto r = (float) getWidth() - 5.0f, b = (float) getHeight() - 5.0f;
    g.setColour (mmcolours::muted.withAlpha (0.5f));
    g.drawLine (r - 9.0f, b, r, b - 9.0f, 1.2f);
    g.drawLine (r - 4.5f, b, r, b - 4.5f, 1.2f);
}

void Panel::resized()
{
    auto area = getLocalBounds().reduced (14, 11);
    auto header = area.removeFromTop (30);
    area.removeFromTop (9);

    closeButton.setBounds (header.removeFromRight (24).withSizeKeepingCentre (24, 24));
    header.removeFromRight (2);
    detachButton.setBounds (header.removeFromRight (24).withSizeKeepingCentre (24, 24));
    header.removeFromRight (2);
    duplicateButton.setBounds (header.removeFromRight (24).withSizeKeepingCentre (24, 24));
    header.removeFromRight (8);

    const int wantKind = kindButton.getIdealWidth(), wantSubject = subjectButton.getIdealWidth();
    const int room = juce::jmax (0, header.getWidth() - 8);
    const int kindW = juce::jmin (wantKind, juce::jmax (room / 2, room - wantSubject));
    kindButton.setBounds (header.removeFromLeft (kindW));
    header.removeFromLeft (8);
    subjectButton.setBounds (header.removeFromLeft (juce::jmin (wantSubject, header.getWidth())));

    if (content != nullptr)
        content->setBounds (area);
}

void Panel::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (inCorner (e.getPosition()) ? juce::MouseCursor::BottomRightCornerResizeCursor
                    : e.y < 48                 ? juce::MouseCursor::DraggingHandCursor
                                               : juce::MouseCursor::NormalCursor);
}

void Panel::mouseDown (const juce::MouseEvent& e)
{
    resizing = inCorner (e.getPosition());
    dragging = resizing || e.y < 48;
    if (dragging && onDrag)
        onDrag (*this, e, Drag::start, resizing);
}

void Panel::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging && onDrag)
        onDrag (*this, e, Drag::move, resizing);
}

void Panel::mouseUp (const juce::MouseEvent& e)
{
    if (dragging && onDrag)
        onDrag (*this, e, Drag::end, resizing);
    dragging = false;
}

//==============================================================================
Dashboard::Dashboard (MirrorMirrorProcessor& p, juce::LookAndFeel& look) : processor (p), menuLook (look) {}

void Dashboard::setWindows (const std::vector<WindowSpec>& windows)
{
    showDrop = false;
    swapWith = nullptr;
    panels.clear();
    for (const auto& w : windows)
        addPanel (w);
    resized();
    repaint();
}

std::vector<WindowSpec> Dashboard::getWindows() const
{
    std::vector<WindowSpec> out;
    for (const auto& p : panels)
        out.push_back (p->spec);
    return out;
}

void Dashboard::addPanel (const WindowSpec& w)
{
    auto p = std::make_unique<Panel> (processor, menuLook, w, false);
    p->onChange = [this] { changed(); };
    p->onDuplicate = [this] (Panel& from) { addWindow (from.spec); };

    // These remove the panel whose button is being clicked, so wait until the click is over.
    auto later = [this] (Panel& panel, std::function<void (Dashboard&, Panel&)> action)
    {
        const SafePointer<Dashboard> self (this);           // locals: MSVC rejects `this` in a nested init-capture
        const SafePointer<Panel> target (&panel);
        juce::MessageManager::callAsync ([self, target, action]
        {
            if (self != nullptr && target != nullptr)
                action (*self, *target);
        });
    };
    p->onDetach = [later] (Panel& panel)
    {
        later (panel, [] (Dashboard& self, Panel& target)
        {
            const auto spec = target.spec;
            const auto screen = target.getScreenBounds().translated (30, 30);
            self.removePanel (target);
            if (self.onDetach)
                self.onDetach (spec, screen);
        });
    };
    p->onClose = [later] (Panel& panel)
    {
        later (panel, [] (Dashboard& self, Panel& target) { self.removePanel (target); });
    };
    p->onDrag = [this] (Panel& panel, const juce::MouseEvent& e, Panel::Drag phase, bool resizing) { handleDrag (panel, e, phase, resizing); };
    addAndMakeVisible (*p);
    panels.push_back (std::move (p));
}

void Dashboard::removePanel (Panel& target)
{
    panels.erase (std::remove_if (panels.begin(), panels.end(), [&] (const auto& p) { return p.get() == &target; }), panels.end());
    showDrop = false;
    swapWith = nullptr;
    repaint();
    changed();
}

void Dashboard::changed()
{
    if (onChange)
        onChange();
}

bool Dashboard::isFree (Cell cell, const Panel* ignore) const
{
    if (! wholeGrid.contains (cell))
        return false;
    for (const auto& p : panels)
        if (p.get() != ignore && p->spec.cell.intersects (cell))
            return false;
    return true;
}

bool Dashboard::addWindow (WindowSpec spec)
{
    // The place it had before (a window coming back), else the biggest empty space.
    Cell best = spec.cell.getWidth() >= Layout::minColumns && spec.cell.getHeight() >= Layout::minRows && isFree (spec.cell, nullptr)
                    ? spec.cell : Cell();

    if (best.isEmpty())
        for (int y = 0; y <= Layout::rows - Layout::minRows; ++y)
            for (int x = 0; x <= Layout::columns - Layout::minColumns; ++x)
                for (int h = Layout::minRows; y + h <= Layout::rows; ++h)
                    for (int w = Layout::minColumns; x + w <= Layout::columns; ++w)
                        if (w * h > best.getWidth() * best.getHeight() && isFree ({ x, y, w, h }, nullptr))
                            best = { x, y, w, h };

    // No space: the biggest window that can be cut in two gives up half.
    if (best.isEmpty())
    {
        Panel* biggest = nullptr;
        for (const auto& p : panels)
        {
            const auto& c = p->spec.cell;
            const bool splittable = c.getWidth() >= 2 * Layout::minColumns || c.getHeight() >= 2 * Layout::minRows;
            if (splittable && (biggest == nullptr || c.getWidth() * c.getHeight() > biggest->spec.cell.getWidth() * biggest->spec.cell.getHeight()))
                biggest = p.get();
        }

        if (biggest == nullptr)
        {
            if (onMessage)
                onMessage ("This view is full. Add a view with +, or close a window.");
            return false;
        }

        auto& c = biggest->spec.cell;
        best = c.getWidth() >= 2 * Layout::minColumns ? c.removeFromRight (c.getWidth() / 2) : c.removeFromBottom (c.getHeight() / 2);
    }

    spec.cell = best;
    addPanel (spec);
    resized();
    changed();
    return true;
}

Cell Dashboard::boundsOf (Cell c) const
{
    const float w = (float) (getWidth() + gap) / (float) Layout::columns, h = (float) (getHeight() + gap) / (float) Layout::rows;
    const int x0 = juce::roundToInt (w * (float) c.getX()), y0 = juce::roundToInt (h * (float) c.getY());
    const int x1 = juce::roundToInt (w * (float) c.getRight()), y1 = juce::roundToInt (h * (float) c.getBottom());
    return { x0, y0, x1 - x0 - gap, y1 - y0 - gap };
}

juce::Point<int> Dashboard::cellAt (juce::Point<float> p) const
{
    return { juce::roundToInt (p.x * (float) Layout::columns / (float) juce::jmax (1, getWidth() + gap)),
             juce::roundToInt (p.y * (float) Layout::rows / (float) juce::jmax (1, getHeight() + gap)) };
}

void Dashboard::handleDrag (Panel& panel, const juce::MouseEvent& e, Panel::Drag phase, bool resizing)
{
    // Work in screen positions: the panel, which the event belongs to, moves during the drag.
    const auto offset = e.getScreenPosition() - e.getMouseDownScreenPosition();
    const auto mouse = getLocalPoint (nullptr, e.getScreenPosition());

    if (phase == Panel::Drag::start)
    {
        dragStartBounds = panel.getBounds();
        dropCell = panel.spec.cell;
        panel.toFront (false);
        return;
    }

    if (phase == Panel::Drag::move)
    {
        const auto old = panel.spec.cell;
        swapWith = nullptr;

        if (resizing)
        {
            panel.setSize (juce::jmax (200, dragStartBounds.getWidth() + offset.x), juce::jmax (120, dragStartBounds.getHeight() + offset.y));
            const auto corner = cellAt (panel.getBounds().getBottomRight().toFloat() + juce::Point<float> ((float) gap, (float) gap));
            Cell c = old.withRight (juce::jlimit (old.getX() + Layout::minColumns, juce::jmax (old.getX() + Layout::minColumns, (int) Layout::columns), corner.x))
                        .withBottom (juce::jlimit (old.getY() + Layout::minRows, juce::jmax (old.getY() + Layout::minRows, (int) Layout::rows), corner.y));
            // Stop at the neighbours.
            while (c.getWidth() > Layout::minColumns && ! isFree (c, &panel) && c.getWidth() > old.getWidth())
                c.setWidth (c.getWidth() - 1);
            while (c.getHeight() > Layout::minRows && ! isFree (c, &panel) && c.getHeight() > old.getHeight())
                c.setHeight (c.getHeight() - 1);
            dropCell = isFree (c, &panel) ? c : old;
        }
        else
        {
            panel.setTopLeftPosition (dragStartBounds.getPosition() + offset);
            const auto corner = cellAt (panel.getPosition().toFloat());
            const Cell c = old.withPosition (juce::jlimit (0, Layout::columns - old.getWidth(), corner.x),
                                             juce::jlimit (0, Layout::rows - old.getHeight(), corner.y));
            dropCell = isFree (c, &panel) ? c : old;

            // Over another window: the two change places.
            for (const auto& p : panels)
                if (p.get() != &panel && p->getBounds().contains (mouse))
                {
                    swapWith = p.get();
                    dropCell = p->spec.cell;
                }
        }

        showDrop = true;
        repaint();
        return;
    }

    if (swapWith != nullptr)
        std::swap (panel.spec.cell, swapWith->spec.cell);
    else
        panel.spec.cell = dropCell;

    const bool moved = showDrop;
    showDrop = false;
    swapWith = nullptr;
    resized();
    repaint();
    if (moved)
        changed();
}

void Dashboard::tick()
{
    for (auto& p : panels)
        p->tick();
}

void Dashboard::paint (juce::Graphics& g)
{
    if (panels.empty())
    {
        g.setColour (mmcolours::muted);
        g.setFont (uiFont (15.0f));
        g.drawText ("Empty view. Press + Add window.", getLocalBounds(), juce::Justification::centred);
    }

    if (showDrop)
    {
        const auto r = boundsOf (dropCell).toFloat().reduced (1.0f);
        g.setColour (mmcolours::accent.withAlpha (0.15f));
        g.fillRoundedRectangle (r, 11.0f);
        g.setColour (mmcolours::accent);
        g.drawRoundedRectangle (r, 11.0f, 1.5f);
    }
}

void Dashboard::resized()
{
    for (auto& p : panels)
        p->setBounds (boundsOf (p->spec.cell));
}

//==============================================================================
FloatingPanel::FloatingPanel (MirrorMirrorProcessor& p, juce::LookAndFeel& look, WindowSpec s)
    : panel (p, look, s, true)
{
    setName ("Mirror Mirror - " + getPanelName (s.kind));
    setLookAndFeel (&look);
    setOpaque (true);
    setWantsKeyboardFocus (true);
    addAndMakeVisible (panel);

    panel.onDrag = [this] (Panel&, const juce::MouseEvent& e, Panel::Drag phase, bool resizing)
    {
        const auto offset = e.getScreenPosition() - e.getMouseDownScreenPosition();
        if (phase == Panel::Drag::start)
            dragStartBounds = getBounds();
        else if (phase == Panel::Drag::move && resizing)
            setSize (juce::jmax (320, dragStartBounds.getWidth() + offset.x), juce::jmax (210, dragStartBounds.getHeight() + offset.y));
        else if (phase == Panel::Drag::move)
            setTopLeftPosition (dragStartBounds.getPosition() + offset);
        else if (onMoved)
            onMoved();
    };

    // Bring it back if the screen it was on is gone.
    auto bounds = s.screen.isEmpty() ? juce::Rectangle<int> (120, 120, 460, 340) : s.screen;
    bounds.setSize (juce::jmax (320, bounds.getWidth()), juce::jmax (210, bounds.getHeight()));
    if (auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (bounds))
    {
        const auto usable = display->userBounds.toNearestInt();
        if (usable.getIntersection (bounds.withHeight (40)).getWidth() < 80)
            bounds = bounds.constrainedWithin (usable);
    }

    setBounds (bounds);
    setAlwaysOnTop (true);
    addToDesktop (juce::ComponentPeer::windowHasDropShadow);
    setVisible (true);
}

FloatingPanel::~FloatingPanel()
{
    setLookAndFeel (nullptr);
}

void FloatingPanel::paint (juce::Graphics& g) { g.fillAll (mmcolours::panel); }
void FloatingPanel::resized() { panel.setBounds (getLocalBounds()); }
