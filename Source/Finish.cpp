#include "Finish.h"
#include "Halftone.h"
#include <BinaryData.h>
#include <array>

namespace ui
{
using juce::Colour; using juce::Graphics; using Rect = juce::Rectangle<float>;

juce::Font Finish::font (Type t) const
{
    const auto s = type (t);
    return juce::Font (juce::FontOptions (s.face).withPointHeight (s.size)).withExtraKerningFactor (s.tracking);
}
float Finish::width (const juce::String& s, Type t) const { return juce::GlyphArrangement::getStringWidth (font (t), s); }
void Finish::text (Graphics& g, const juce::String& s, juce::Rectangle<int> r, juce::Justification j, Type t, int lines) const
{
    if (s.isEmpty()) return;
    const auto f = font (t); static std::array<float, 8> drops; auto& drop = drops[(size_t) t];
    if (juce::exactlyEqual (drop, 0.f))
    {
        juce::GlyphArrangement h; h.addLineOfText (f, "H", 0, 0); juce::Path p; h.createPath (p);
        drop = (f.getHeight() / 2 - f.getAscent()) - p.getBounds().getCentreY(); if (juce::exactlyEqual (drop, 0.f)) drop = 0.001f;
    }
    Graphics::ScopedSaveState save (g); g.addTransform (juce::AffineTransform::translation (0, drop));
    g.setFont (f); g.drawFittedText (s, r, j, lines, 0.8f);
}

void Finish::print (Graphics& g, Print& p, Rect area, juce::Point<float> origin, Colour ink, juce::int64 key, const Tone& tone) const
{
    if (area.isEmpty() || ! g.clipRegionIntersects (area.getSmallestIntegerContainer())) return;
    const float scale = juce::jlimit (0.5f, 3.f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (p.image.isNull() || p.key != key || p.ink != ink || p.area != area || p.origin != origin || ! juce::exactlyEqual (p.scale, scale))
    {
        const int w = juce::jmax (1, juce::roundToInt (std::ceil (area.getWidth() * scale))), h = juce::jmax (1, juce::roundToInt (std::ceil (area.getHeight() * scale)));
        p = { juce::Image (juce::Image::ARGB, w, h, false), area, origin, ink, scale, key };
        juce::Image::BitmapData d (p.image, juce::Image::BitmapData::writeOnly);
        std::vector<std::uint32_t> line ((size_t) (w * h));
        groovedaal::printTone (line.data(), w, h, w, scale, origin.x + area.getX(), origin.y + area.getY(), ink.getARGB(), tone);
        for (int y = 0; y < h; ++y) std::memcpy (d.getLinePointer (y), line.data() + y * w, (size_t) w * 4);
    }
    g.setOpacity (1.f); g.drawImageTransformed (p.image, juce::AffineTransform::scale (1.f / scale).translated (area.getPosition()));
}
void Finish::bleed (Graphics& g, Print& p, Rect r, juce::Point<float> origin, Colour ink) const
{
    constexpr float reach = 7.f; const auto q = r + origin;
    print (g, p, r.expanded (reach), origin, ink, 1, [q] (float x, float y)
    {
        const float d = std::hypot (juce::jmax (q.getX() - x, x - q.getRight(), 0.f), juce::jmax (q.getY() - y, y - q.getBottom(), 0.f));
        return d > 0 && d < reach ? 0.34f * std::pow (1.f - d / reach, 1.6f) : 0.f;
    });
}

namespace
{
// One cold colour and one hot one on near black. Knobs, waveforms and lit edges are printed in dots; words, lines and frames are not.
class Halftone : public Finish
{
public:
    Halftone()
    {
        const auto& p = groovedaal::halftone; auto k = [] (std::uint32_t v) { return Colour (v); };
        c = { k (p.chassis), k (p.surface), k (p.key), k (p.keyDark), k (p.ink), k (p.onKey), k (p.line), k (p.rule), k (p.tick), k (p.screen), k (p.screenLine), k (p.screenInk),
              k (p.tonework), k (p.onSignal), k (p.toneworkLit), k (p.onLit), k (p.hover), k (p.onHover) };
    }

    TypeStyle type (Type t) const override
    {
        static const auto regular = juce::Typeface::createSystemTypefaceFor (BinaryData::FifteenTwenty_otf, BinaryData::FifteenTwenty_otfSize);
        static const auto demi = juce::Typeface::createSystemTypefaceFor (BinaryData::FifteenTwentyDemi_otf, BinaryData::FifteenTwentyDemi_otfSize);
        static const auto bold = juce::Typeface::createSystemTypefaceFor (BinaryData::FifteenTwentyBold_otf, BinaryData::FifteenTwentyBold_otfSize);
        auto style = [] (juce::Typeface::Ptr f, const groovedaal::TextStyle& y) { return TypeStyle { f, y.size, y.trackingEm }; };
        switch (t)
        {
            case Type::Name: return style (demi, groovedaal::nameText);
            case Type::Title: return style (bold, groovedaal::titleText);
            case Type::Label: return style (bold, groovedaal::labelText);
            case Type::Small: return { bold, 12.f, 0.f };       // sixteen controls to a row: a label at 14 would not fit
            case Type::Preset: return style (regular, groovedaal::presetText);
            case Type::Body: return style (regular, groovedaal::bodyText);
            case Type::Value: break;
        }
        return style (regular, groovedaal::valueText);
    }

    juce::String credits() const override
    {
        return "Acoustic sounds: public domain recordings (CC0) from the Versilian Community Sample Library and VSCO 2 Community Edition.\n\n"
               "Typeface: FifteenTwenty by Stewart C. Russell (CC0).\nBuilt with JUCE.";
    }

    void chassis (Graphics& g, juce::Rectangle<int> r) const override { g.setColour (c.chassis); g.fillRect (r); }

    void section (Graphics& g, juce::Rectangle<int> r, float titleWidth) const override
    {
        // A plotted frame with a dot on each corner, and a scale that runs from the title to the other side
        frame (g, r.toFloat(), 1.f, c.line);
        for (auto q : { r.getTopLeft(), r.getTopRight(), r.getBottomLeft(), r.getBottomRight() }) dot (g, { (float) q.x + (q.x == r.getX() ? 0.5f : -0.5f), (float) q.y + (q.y == r.getY() ? 0.5f : -0.5f) }, 3.f);
        const float x = (float) r.getX() + 14 + titleWidth + 12, e = (float) r.getRight() - 18, y = (float) r.getY() + 18; if (e - x < 24) return;
        g.fillRect (x, y - 0.5f, e - x, 1.f); g.fillRect (x + 14, y - 4.5f, 2.f, 9.f); g.fillRect (x + 19, y - 4.5f, 2.f, 9.f); dot (g, { e, y }, 3.f);
    }

    Colour capInk (const CapState& s) const override { return s.down ? c.onHover : s.on || s.playing ? c.onSignal : c.onKey.interpolatedWith (c.hover, s.over); }
    void cap (Graphics& g, Rect r, const CapState& s) const override
    {
        const float a = s.enabled ? 1.f : 0.45f; const auto edge = c.line.interpolatedWith (c.hover, s.down ? 1.f : s.over).withMultipliedAlpha (a);
        if (s.primary) { frame (g, r, 1.5f, edge); r = r.reduced (4.5f); }
        g.setColour (s.down ? c.hover : s.on || s.playing ? c.signal.interpolatedWith (c.hover, s.over).withMultipliedAlpha (a) : c.chassis); g.fillRect (r);
        if (s.joinLeft && s.over <= 0 && ! s.down) r = r.withLeft (r.getX() - 1);     // neighbours share one line
        frame (g, r, 1.f, edge);
        if (s.over > 0 && ! s.down) frame (g, r, 2.f, c.hover.withAlpha (s.over));
        if (s.selected) frame (g, r, 3.f, s.playing ? c.onSignal : edge);
    }

    void tick (Graphics& g, juce::Point<float> o, float radius, float angle, bool on, const KnobState& s) const override
    {
        g.setColour (s.dead ? c.tick.withMultipliedAlpha (0.6f) : on ? ink (s) : c.tick);
        g.drawLine ({ o.getPointOnCircumference (radius - 5.f, angle), o.getPointOnCircumference (radius, angle) }, on ? 2.f : 1.f);
    }
    void knob (Graphics& g, Print& p, Rect dial, juce::Point<float> origin, const KnobState& s) const override
    {
        // A ball, lit on the side where it points. In the hand, or locked to a step, it is solid. The hand is a gap in the ink.
        const float R = dial.getWidth() * 0.325f; const auto o = dial.getCentre(), at = o + origin; const bool solid = s.held || s.locked;
        const juce::int64 key = juce::roundToInt (s.angle * 500.f) * 4 + (solid ? 1 : 0) + (s.dead ? 2 : 0);
        print (g, p, Rect (R * 2, R * 2).withCentre (o).expanded (2.5f), origin, ink (s), solid ? (s.dead ? 3 : 1) : key, [=] (float x, float y) { return groovedaal::knobTone (x - at.x, y - at.y, R, s.angle, solid) * (s.dead ? 0.35f : 1.f); });
        if (s.dead) return;
        juce::Path hand; hand.addRectangle (-1.25f, -R * 0.86f, 2.5f, R * 0.8f); hand.addTriangle (-4.5f, -R * 0.62f, 4.5f, -R * 0.62f, 0.f, -R * 1.02f);
        g.setColour (c.chassis); g.fillPath (hand, juce::AffineTransform::rotation (s.angle).translated (o));
    }

    void well (Graphics& g, Rect r) const override { g.setColour (c.screen); g.fillRect (r); }
    Colour tileInk (bool lit, bool down) const override { return down ? c.hover : lit ? c.onLit : c.screenInk; }
    void tile (Graphics& g, Rect r, bool lit, float over, bool down) const override
    {
        g.setColour (lit || down ? c.lit : c.screen); g.fillRect (r); frame (g, r, 1.f, c.screenLine);
        if (over > 0 && ! down) frame (g, r, 4.f, c.hover.withAlpha (over));
    }
    Colour screenCapInk (bool down) const override { return down ? c.hover : c.screenInk; }
    void screenCap (Graphics& g, Rect r, float over, bool down) const override { g.setColour (down ? c.lit : c.screen.interpolatedWith (c.hover, over)); g.fillRect (r); frame (g, r, 1.f, c.screenLine); }

    void note (Graphics& g, juce::Point<float> o, float z, bool hollow) const override
    {
        z /= 2; juce::Path p; p.addQuadrilateral (o.x, o.y - z, o.x + z, o.y, o.x, o.y + z, o.x - z, o.y);
        if (hollow) g.strokePath (p, juce::PathStrokeType (1.5f)); else g.fillPath (p);
    }

    void whiteKey (Graphics& g, Rect r, bool down, bool over) const override
    {
        r = r.withTrimmedRight (3).withTrimmedBottom (1);
        g.setColour (down ? over ? c.hover : c.signal : c.chassis); g.fillRect (r); frame (g, r, over ? 2.f : 1.f, over ? c.hover : c.line);
    }
    void blackKey (Graphics& g, Rect r, bool down, bool over) const override
    {
        g.setColour (c.chassis); g.fillRect (r.expanded (3, 0).withBottom (r.getBottom() + 3));
        g.setColour (over ? c.hover : down ? c.chassis : c.keyDark); g.fillRect (r);
        if (down && ! over) frame (g, r, 2.f, c.line);
    }
    void panel (Graphics& g, Rect r) const override
    {
        g.setColour (c.chassis.withAlpha (0.8f)); g.fillRect (g.getClipBounds());
        g.setColour (c.surface); g.fillRect (r); frame (g, r, 1.f, c.line);
        for (auto q : { r.getTopLeft(), r.getTopRight(), r.getBottomLeft(), r.getBottomRight() }) dot (g, q, 3.f);
    }

private:
    Colour ink (const KnobState& s) const { return c.signal.interpolatedWith (c.hover, s.held ? 1.f : s.over); }
    static void frame (Graphics& g, Rect r, float width, Colour k) { g.setColour (k); g.drawRect (r, width); }
    static void dot (Graphics& g, juce::Point<float> o, float r) { g.fillEllipse (o.x - r, o.y - r, r * 2, r * 2); }
};
}

const Finish& finish() { static const Halftone halftone; return halftone; }
}
