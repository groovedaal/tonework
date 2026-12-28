#pragma once
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include "Tokens.h"

// What the interface is made of. The editor decides where things go and what state they are in;
// a finish decides colour, type and material. To try another look, write one more Finish and
// return it from finish(): nothing in PluginEditor.cpp has to change.
namespace ui
{
enum class Type { Name, Title, Label, Small, Preset, Value, Body };

struct TypeStyle
{
    juce::Typeface::Ptr face;
    float size = 12;            // em size in pixels
    float tracking = 0;         // extra space between letters, in ems
};

struct Colours
{
    juce::Colour chassis, surface, key, keyDark, ink, onKey, line, rule, tick, screen, screenLine, screenInk, signal, onSignal, lit, onLit;
    juce::Colour hover, onHover;                // the second ink: whatever is under the pointer or the finger
};

struct CapState
{
    bool on = false, down = false, enabled = true;
    float over = 0;                             // how much of the hover colour it has taken, 0 to 1
    bool primary = false;                       // the one button that starts the sound
    bool playing = false, selected = false;     // for steps
    bool joinLeft = false, joinRight = false;   // part of a segmented row
};

struct KnobState { float angle = 0, over = 0; bool held = false, locked = false, dead = false; };

// A picture printed in dots, kept until what it shows changes. Each one belongs to the component that draws it.
struct Print
{
    juce::Image image; juce::Rectangle<float> area; juce::Point<float> origin; juce::Colour ink; float scale = 0; juce::int64 key = -1;
};
using Tone = std::function<float (float x, float y)>;       // ink, 0 to 1, at a point of the window

class Finish
{
public:
    virtual ~Finish() = default;
    Colours c;

    virtual TypeStyle type (Type) const = 0;
    virtual void chassis (juce::Graphics&, juce::Rectangle<int>) const = 0;
    virtual void section (juce::Graphics&, juce::Rectangle<int>, float titleWidth) const = 0;
    virtual void cap (juce::Graphics&, juce::Rectangle<float>, const CapState&) const = 0;
    virtual juce::Colour capInk (const CapState&) const = 0;
    virtual void tick (juce::Graphics&, juce::Point<float> centre, float radius, float angle, bool on, const KnobState&) const = 0;     // the scale around a knob
    virtual void knob (juce::Graphics&, Print&, juce::Rectangle<float> dial, juce::Point<float> origin, const KnobState&) const = 0;
    virtual void well (juce::Graphics&, juce::Rectangle<float>) const = 0;                    // the display
    virtual void tile (juce::Graphics&, juce::Rectangle<float>, bool lit, float over, bool down) const = 0;     // a panel inside the display
    virtual juce::Colour tileInk (bool lit, bool down) const = 0;
    virtual void screenCap (juce::Graphics&, juce::Rectangle<float>, float over, bool down) const = 0;
    virtual juce::Colour screenCapInk (bool down) const = 0;
    virtual void note (juce::Graphics&, juce::Point<float> centre, float size, bool hollow) const = 0;          // the mark of a step
    virtual void whiteKey (juce::Graphics&, juce::Rectangle<float>, bool down, bool over) const = 0;
    virtual void blackKey (juce::Graphics&, juce::Rectangle<float>, bool down, bool over) const = 0;
    virtual void panel (juce::Graphics&, juce::Rectangle<float>) const = 0;                   // floats over the rest
    virtual juce::String credits() const = 0;                                                 // typefaces, for the about panel

    // Prints tone() in dots over an area. origin is the component's place in the window, so that every picture shares one screen of dots.
    // Nothing is computed again while the key, the ink and the place stay the same.
    void print (juce::Graphics&, Print&, juce::Rectangle<float> area, juce::Point<float> origin, juce::Colour ink, juce::int64 key, const Tone&) const;
    // The few dots that a control which is on leaves around its edge
    void bleed (juce::Graphics&, Print&, juce::Rectangle<float>, juce::Point<float> origin, juce::Colour ink) const;

    juce::Font font (Type) const;
    // Draws in the current colour, squeezing the letters a little before cutting them. Centred by the drawn
    // capitals, not by the font's metrics, so a face that floats above its baseline still sits in the middle.
    void text (juce::Graphics&, const juce::String&, juce::Rectangle<int>, juce::Justification, Type, int lines = 1) const;
    float width (const juce::String&, Type) const;
};

const Finish& finish();
}
