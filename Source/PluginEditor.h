#pragma once
#include "PluginProcessor.h"
#include "Finish.h"

namespace ui
{
// Text and shapes made of round dots, for the display
float dotText (juce::Graphics&, const juce::String&, float x, float y, float pitch);
juce::String shortName (int param);

// The hover colour arrives and leaves in 90 ms. Only the colour changes: nothing moves or grows.
class Fade : private juce::Timer
{
public:
    explicit Fade (juce::Component& c) : owner (c) {}
    float value = 0;
    void to (bool on) { target = on ? 1.f : 0.f; if (! juce::exactlyEqual (value, target)) startTimerHz (60); }
private:
    juce::Component& owner; float target = 0;
    void timerCallback() override { value = target > value ? juce::jmin (target, value + 0.185f) : juce::jmax (target, value - 0.185f); if (juce::exactlyEqual (value, target)) stopTimer(); owner.repaint(); }
};

enum class Icon { None, Previous, Next, Play, Stop, Disc, Bars, Squares, Dots };

// Every button on the chassis: a cap with an icon, a word or both. Joined ones make a segmented row.
class Cap : public juce::TextButton
{
public:
    Icon icon = Icon::None; bool primary = false, menu = false;
    void paintButton (juce::Graphics&, bool, bool) override;
    void buttonStateChanged() override { fade.to (isEnabled() && isOver()); }
    juce::Rectangle<int> face() const;      // what is drawn, without the room around it
private:
    Fade fade { *this };
};
// The same, inside the display
class ScreenCap : public juce::TextButton
{
public:
    using TextButton::TextButton;
    void paintButton (juce::Graphics&, bool, bool) override;
    void buttonStateChanged() override { fade.to (isOver()); }
private:
    Fade fade { *this };
};

class Keys : public juce::MidiKeyboardComponent
{
public:
    using MidiKeyboardComponent::MidiKeyboardComponent;
    void drawWhiteNote (int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour, juce::Colour) override;
    void drawBlackNote (int, juce::Graphics&, juce::Rectangle<float>, bool, bool, juce::Colour) override;
};

struct Look : juce::LookAndFeel_V4
{
    Look();
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& r, const juce::String& t) override { LookAndFeel_V4::drawPopupMenuSectionHeader (g, r, t.toUpperCase()); }
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    juce::Font getPopupMenuFont() override { return finish().font (Type::Preset); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return finish().font (Type::Label); }
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
};

// Shared interface state
struct Shared
{
    ToneworkProcessor& p;
    int step = -1;          // step being edited (-1: none)
    int page = 0, pad = 0;
    std::function<void()> changed;
    bool locking (int param) const { return step >= 0 && (tw::defs()[(size_t) param].flags & tw::Lock) != 0; }
    float shown (int param, bool& locked) const;
    void write (int param, float v);
};

class Control : public juce::Component, public juce::SettableTooltipClient
{
public:
    Control (Shared&, int param, bool compact = false);
    void setParam (int);
    int getParam() const { return id; }
    bool aside = false;     // label beside the box instead of above
    bool refresh();
    juce::Rectangle<int> lit() const;       // the box, when it is on
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent& e) override { fade.to (! e.source.isTouch()); }
    void mouseExit (const juce::MouseEvent&) override { fade.to (false); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
private:
    Shared& s; int id; bool compact, dragging = false, gesture = false, moved = false; float start = 0, last = -1e9f; bool lastLock = false; int lastExtra = 0;
    std::unique_ptr<juce::TextEditor> entry;
    Fade fade { *this }; Print ball; bool pressed = false;
    bool isMenu() const; bool isBox() const; juce::Rectangle<int> box() const;
    void showChoices(); void showOptions(); void typeValue(); void resetValue();
    juce::String label() const; juce::String valueText (float) const;
};

struct Group { juce::String title; int cols; std::vector<int> params; };

class SourceView : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit SourceView (Shared&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { fade.to (false); }
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { over = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { over = false; repaint(); }
    void tick();
private:
    Shared& s; ScreenCap menu { "Sounds" }; Fade fade { *this }; int hot = -1;       // the pad or the handle under the pointer
    std::vector<Print> waves; Print edge;
    std::unique_ptr<juce::FileChooser> chooser; int grab = 0, note = -1; bool over = false, wasActive = false; tw::Bank* lastBank = nullptr; juce::uint32 lastHash = 0;
    int mode() const { return (int) s.p.value (tw::MODE); }
    juce::Rectangle<int> waveArea() const { return getLocalBounds().reduced (16, 14).withTrimmedTop (40); }
    juce::Rectangle<int> padArea (int) const;
    void showMenu(); void openFiles (bool folder);
    void drag (const juce::MouseEvent&); int handleAt (juce::Point<int>) const; int spotAt (juce::Point<int>) const;
    void wave (juce::Graphics&, size_t slot, const tw::Sample*, juce::Rectangle<float>, juce::Colour);
    void paintKit (juce::Graphics&, const tw::Bank&); void paintMulti (juce::Graphics&, const tw::Bank&);
};

class StepGrid : public juce::Component, private juce::Timer
{
public:
    explicit StepGrid (Shared& x) : s (x) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override { if (const int n = at (e.getPosition()) % 16; n != hot) { hot = n; repaint(); } fade.to (! e.source.isTouch()); }
    void mouseExit (const juce::MouseEvent&) override { fade.to (false); }
    bool editMode = false; int lastPlay = -1;
    void lit (juce::Array<juce::Rectangle<int>>&) const;     // the steps that are on
private:
    Shared& s; int down = -1, hot = -1; bool held = false; Fade fade { *this };
    int at (juce::Point<int>) const; juce::Rectangle<int> cell (int) const;
    void select (int); void toggle (int); bool canEdit();
    void timerCallback() override;
};

class StepField : public juce::Component
{
public:
    enum K { Note, Vel, Len, Cond, Retrig, Micro };
    StepField (Shared& x, K k) : s (x), kind (k) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { pressed = false; repaint(); }
    void mouseEnter (const juce::MouseEvent& e) override { fade.to (! e.source.isTouch()); }
    void mouseExit (const juce::MouseEvent&) override { fade.to (false); }
private:
    Fade fade { *this }; bool pressed = false; Shared& s; K kind; float start = 0; int startNotes[tw::kMaxNotes] {};
};

class InfoButton : public juce::Button
{
public:
    InfoButton() : Button ("About Tonework") { setTooltip ("About Tonework"); }
    void paintButton (juce::Graphics&, bool, bool) override;
    void buttonStateChanged() override { fade.to (isOver()); }
private:
    Fade fade { *this };
};

// Who made it and what it is made of. Covers the window so that any click closes it.
class AboutPanel : public juce::Component
{
public:
    AboutPanel();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { setVisible (false); }
    bool keyPressed (const juce::KeyPress&) override;
    static constexpr int kX = 190, kY = 72, kW = 470, kH = 262;
};

class Content : public juce::Component, private juce::Timer
{
public:
    explicit Content (ToneworkProcessor&);
    ~Content() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    static constexpr int W = 1210, H = 834;
    void showPage (int);
    void showAbout (bool);
    void newIdea(); void writeOrUndo();
    Shared shared;
private:
    ToneworkProcessor& p;
    Cap prev, next, name, modes[4], play, tabs[5], edit, pages[4], clearLocks, done, fresh, write;
    InfoButton info; AboutPanel about;
    Control gain, warm; SourceView source; Keys keys;
    std::vector<std::unique_ptr<Control>> controls; std::vector<Group> groups; std::vector<juce::Rectangle<int>> frames;
    Control seqMode, len, rate, swing, bpm; StepGrid grid; juce::OwnedArray<StepField> fields;
    int page = 0, lastMode = -1, lastPad = -1, heldNotes = 0; float meter[2] {}; int lastGen = 0; juce::String toast, lastName; int toastTicks = 0;
    juce::Rectangle<int> pageArea, seqArea, meterArea, messageArea;
    juce::Array<juce::Rectangle<int>> glow; std::map<juce::int64, Print> edges; Print strip; int swell = 0;
    juce::Array<juce::Rectangle<int>> lit() const;
    void rebuild(); void layoutPage(); void updateSeqRow(); void presetMenu(); void askName();
    std::unique_ptr<juce::AlertWindow> dialog;
    void timerCallback() override;
};
}

class ToneworkEditor : public juce::AudioProcessorEditor
{
public:
    explicit ToneworkEditor (ToneworkProcessor&);
    ~ToneworkEditor() override { setLookAndFeel (nullptr); }
    void paint (juce::Graphics& g) override { g.fillAll (ui::finish().c.chassis); }
    void resized() override;
    ui::Content content;
private:
    ui::Look look; juce::TooltipWindow tips { this, 900 };
};
