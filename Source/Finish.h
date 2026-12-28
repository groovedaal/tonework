#pragma once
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
    juce::Colour chassis, surface, key, keyDark, ink, inkMuted, onKey, line, rule, tick, screen, screenRaised, screenLine, screenOff, screenInk, screenMuted, signal, onSignal, lit, onLit;
};

struct CapState
{
    bool on = false, down = false, over = false, enabled = true;
    bool primary = false;                       // the one button that starts the sound
    bool playing = false, selected = false;     // for steps
    bool joinLeft = false, joinRight = false;   // part of a segmented row
};

class Finish
{
public:
    virtual ~Finish() = default;
    Colours c;

    virtual TypeStyle type (Type) const = 0;
    virtual void chassis (juce::Graphics&, juce::Rectangle<int>) const = 0;
    virtual void section (juce::Graphics&, juce::Rectangle<int>) const = 0;
    virtual void cap (juce::Graphics&, juce::Rectangle<float>, const CapState&) const = 0;
    virtual juce::Colour capInk (const CapState&) const = 0;
    virtual void roundCap (juce::Graphics&, juce::Rectangle<float>, const CapState&) const = 0;
    virtual void knob (juce::Graphics&, juce::Rectangle<float> dial, float angle, bool locked, bool dead) const = 0;
    virtual void well (juce::Graphics&, juce::Rectangle<float>) const = 0;                    // the display
    virtual void tile (juce::Graphics&, juce::Rectangle<float>, bool lit) const = 0;          // a panel inside the display
    virtual void screenCap (juce::Graphics&, juce::Rectangle<float>, bool over, bool down) const = 0;
    virtual void whiteKey (juce::Graphics&, juce::Rectangle<float>, bool down, bool over) const = 0;
    virtual void blackKey (juce::Graphics&, juce::Rectangle<float>, bool down, bool over) const = 0;
    virtual void panel (juce::Graphics&, juce::Rectangle<float>) const = 0;                   // floats over the rest

    virtual juce::Colour nameInk() const { return c.ink; }      // the instrument's name
    virtual juce::String credits() const = 0;                   // typefaces, for the about panel

    juce::Font font (Type) const;
    // Draws in the current colour, squeezing the letters a little before cutting them. Centred by the drawn
    // capitals, not by the font's metrics, so a face that floats above its baseline still sits in the middle.
    void text (juce::Graphics&, const juce::String&, juce::Rectangle<int>, juce::Justification, Type, int lines = 1) const;
    float width (const juce::String&, Type) const;
};

const Finish& finish();
}
