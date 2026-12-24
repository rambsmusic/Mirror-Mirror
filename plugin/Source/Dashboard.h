#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "PanelContents.h"

/** One window: what it shows, whose audio, and where it sits. */
struct WindowSpec
{
    PanelKind kind = PanelKind::tonal;
    Subject subject = Subject::reference;
    juce::Rectangle<int> cell;      // place on the dashboard grid
    juce::Rectangle<int> screen;    // place on the screen, once detached
};

/** All views, their windows and the detached windows. Saved with the DAW project. */
struct DashboardLayout
{
    struct View
    {
        juce::String name;
        std::vector<WindowSpec> windows;
    };

    std::vector<View> views;
    std::vector<WindowSpec> floating;
    int current = 0;
    int width = 1000, height = 800;     // size of the plugin window

    static DashboardLayout makeDefault();
    static DashboardLayout fromXml (const juce::String&);   // falls back to the default
    juce::String toXml() const;

    static constexpr int columns = 12, rows = 8;
    static constexpr int minColumns = 4, minRows = 3;
};

/** Frame of a window: two menus (what to show, whose audio), icons, and the content. */
class Panel : public juce::Component
{
public:
    enum class Drag { start, move, end };

    Panel (MirrorMirrorProcessor&, juce::LookAndFeel&, WindowSpec, bool isFloating);

    WindowSpec spec;

    std::function<void()> onChange;                 // the menus changed the spec
    std::function<void (Panel&)> onDuplicate, onDetach, onClose;
    /** Dragging the title bar (resizing = false) or the bottom-right corner (true). */
    std::function<void (Panel&, const juce::MouseEvent&, Drag, bool resizing)> onDrag;

    void tick() { if (content != nullptr) content->tick(); }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    bool inCorner (juce::Point<int>) const;
    void showKindMenu();
    void showSubjectMenu();
    void apply (PanelKind, Subject);
    juce::String subjectText (PanelKind, Subject) const;

    MirrorMirrorProcessor& processor;
    juce::LookAndFeel& menuLook;
    const bool floating;
    DropButton kindButton { "Window", false }, subjectButton { "Source", false };
    IconButton duplicateButton { "Duplicate this window", IconButton::Icon::duplicate };
    IconButton detachButton { "Detach: move it anywhere, also to a second screen", IconButton::Icon::detach };
    IconButton closeButton { "Close", IconButton::Icon::close };
    std::unique_ptr<PanelContent> content;
    bool dragging = false, resizing = false;
};

/** The area with the windows of the current view. Windows snap to a grid and never overlap. */
class Dashboard : public juce::Component
{
public:
    Dashboard (MirrorMirrorProcessor&, juce::LookAndFeel&);

    std::function<void()> onChange;
    std::function<void (WindowSpec, juce::Rectangle<int> screenBounds)> onDetach;
    std::function<void (const juce::String&)> onMessage;

    void setWindows (const std::vector<WindowSpec>&);
    std::vector<WindowSpec> getWindows() const;

    /** Finds room (splitting the biggest window if needed). Returns false if the view is full. */
    bool addWindow (WindowSpec);

    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void addPanel (const WindowSpec&);
    void removePanel (Panel&);
    void changed();
    void handleDrag (Panel&, const juce::MouseEvent&, Panel::Drag, bool resizing);
    bool isFree (juce::Rectangle<int> cell, const Panel* ignore) const;
    juce::Rectangle<int> boundsOf (juce::Rectangle<int> cell) const;
    juce::Point<int> cellAt (juce::Point<float>) const;   // nearest grid corner

    static constexpr int gap = 10;
    MirrorMirrorProcessor& processor;
    juce::LookAndFeel& menuLook;
    std::vector<std::unique_ptr<Panel>> panels;

    juce::Rectangle<int> dragStartBounds, dropCell;
    Panel* swapWith = nullptr;
    bool showDrop = false;
};

/** A detached window on the desktop. */
class FloatingPanel : public juce::Component
{
public:
    FloatingPanel (MirrorMirrorProcessor&, juce::LookAndFeel&, WindowSpec);
    ~FloatingPanel() override;

    Panel panel;
    std::function<void()> onMoved;
    std::function<bool (const juce::KeyPress&)> onKey;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress& k) override { return onKey && onKey (k); }

private:
    juce::Rectangle<int> dragStartBounds;
};
