#include "Finish.h"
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

namespace
{
juce::Path rounded (Rect r, float radius, bool tl = true, bool tr = true, bool bl = true, bool br = true)
{
    juce::Path p; p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), radius, radius, tl, tr, bl, br); return p;
}

// Painted metal, moulded caps and engraved lines, lit from above
class Metal : public Finish
{
public:
    Metal()
    {
        const auto& p = groovedaal::panel; auto k = [] (std::uint32_t v) { return Colour (v); };
        c = { k (p.chassis), k (p.surface), k (p.key), k (p.keyDark), k (p.ink), k (p.inkMuted), k (p.onKey), k (p.line), k (p.rule), k (p.tick), k (p.screen), k (p.screenRaised), k (p.screenLine), k (p.screenOff),
              k (p.screenInk), k (p.screenMuted), k (p.tonework), k (p.onSignal), k (p.toneworkLit), k (p.onLit) };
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

    Colour nameInk() const override { return c.signal; }
    juce::String credits() const override
    {
        return "Acoustic sounds: public domain recordings (CC0) from the Versilian Community Sample Library and VSCO 2 Community Edition.\n\n"
               "Typeface: FifteenTwenty by Stewart C. Russell (CC0).\nBuilt with JUCE.";
    }

    void chassis (Graphics& g, juce::Rectangle<int> r) const override
    {
        // The seamless grain of the design system (tools/textures.py): white and black specks, up to 24 of 255
        static const juce::Image tile = []
        {
            constexpr int n = 160; juce::Random rnd (7); std::vector<float> h ((size_t) (n * n));
            auto normal = [&] { return std::sqrt (-2.f * std::log (1.f - rnd.nextFloat())) * std::cos (juce::MathConstants<float>::twoPi * rnd.nextFloat()); };
            for (auto& x : h) x = normal();
            juce::Image im (juce::Image::ARGB, n, n, true); juce::Image::BitmapData d (im, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x)
            {
                const float v = h[(size_t) (y * n + x)] * 0.8f + h[(size_t) (y * n + (x + n - 1) % n)] * 0.35f;
                d.setPixelColour (x, y, (v > 0 ? juce::Colours::white : juce::Colours::black).withAlpha ((juce::uint8) juce::jmin (24.f, std::abs (v) * 9)));
            }
            return im;
        }();
        g.setColour (c.chassis); g.fillRect (r);
        Graphics::ScopedSaveState save (g); g.setFillType (juce::FillType (tile, {})); g.fillRect (r);
    }

    void section (Graphics& g, juce::Rectangle<int> r) const override
    {
        // An engraved frame: light catches the inside of the upper edge
        g.setColour (juce::Colours::white); g.fillRect (r.getX(), r.getY(), r.getWidth(), 1); g.fillRect (r.getX(), r.getY(), 1, r.getHeight());
        g.setColour (c.rule); g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1); g.fillRect (r.getRight() - 1, r.getY(), 1, r.getHeight());
    }

    Colour capInk (const CapState& s) const override { return s.on ? c.onSignal : s.primary || s.playing ? c.chassis : c.onKey; }
    void cap (Graphics& g, Rect r, const CapState& s) const override
    {
        const bool in = s.on || s.down; const bool l = ! s.joinLeft, t = ! s.joinRight;
        const auto body = rounded (r, radius, l, t, l, t);
        g.setOpacity (1.f);
        if (s.enabled && ! in)
        {
            shadow (g, r, radius, 1.f, 1.f, 0.35f); shadow (g, r, radius, 3.f, 4.f, 0.18f);
        }
        auto fill = s.on ? c.signal : s.primary || s.playing ? c.ink : c.key;
        if (s.down && ! s.on) fill = fill.interpolatedWith (c.tick, 0.35f); else if (s.over && ! s.on) fill = fill.interpolatedWith (s.primary || s.playing ? c.inkMuted : c.surface, 0.7f);
        g.setColour (fill.withMultipliedAlpha (s.enabled ? 1.f : 0.45f)); g.fillPath (body);
        if (in) sunk (g, r, body);
        else if (s.enabled) { g.setColour (juce::Colours::white.withAlpha (s.primary || s.playing ? 0.18f : 1.f)); g.fillRect (r.getX() + radius, r.getY(), r.getWidth() - 2 * radius, 1.f); }
        if (s.selected) { g.setColour (c.signal); g.drawRoundedRectangle (r.reduced (1.5f), radius - 1, 3.f); }
    }
    void roundCap (Graphics& g, Rect r, const CapState& s) const override
    {
        const float z = r.getWidth() / 2; if (! s.down) { shadow (g, r, z, 1.f, 1.f, 0.35f); shadow (g, r, z, 3.f, 4.f, 0.18f); }
        g.setColour (s.down ? c.signal : s.over ? c.surface : c.key); g.fillEllipse (r);
    }

    void knob (Graphics& g, Rect dial, float angle, bool locked, bool dead) const override
    {
        const auto k = dial.reduced (dial.getWidth() * 0.16f); const float z = k.getWidth() / 2;
        if (! dead) { shadow (g, k, z, 2.f, 2.f, 0.35f); shadow (g, k, z, 7.f, 10.f, 0.28f); }
        const float a = dead ? 0.45f : 1.f;
        const auto face = k.reduced (k.getWidth() * 0.11f);
        if (locked) { g.setColour (c.signal); g.fillEllipse (k); g.setColour (c.onSignal.withAlpha (0.16f)); g.fillEllipse (face); }
        else
        {
            g.setGradientFill ({ Colour (0xffffffff).withAlpha (a), 0, k.getY(), Colour (0xffd3dbe1).withAlpha (a), 0, k.getBottom(), false }); g.fillEllipse (k);
            g.setGradientFill ({ Colour (0xffdfe5ea).withAlpha (a), 0, face.getY(), Colour (0xfffbfdfe).withAlpha (a), 0, face.getBottom(), false }); g.fillEllipse (face);
        }
        juce::Path tick; tick.addRoundedRectangle (-1.5f, -z * 0.92f, 3.f, z * 0.72f, 1.5f);
        g.setColour (locked ? c.onSignal : c.ink.withAlpha (a)); g.fillPath (tick, juce::AffineTransform::rotation (angle).translated (k.getCentre()));
    }

    void well (Graphics& g, Rect r) const override
    {
        g.setColour (juce::Colours::white); g.fillRoundedRectangle (r.translated (0, 1), 8.f);
        g.setColour (c.screen); g.fillRoundedRectangle (r, 8.f);
        for (int i = 0; i < 4; ++i) { g.setColour (juce::Colours::black.withAlpha (0.22f)); g.drawRoundedRectangle (r.reduced (0.5f + (float) i).withTrimmedTop ((float) i * 0.5f), 8.f - (float) i, 1.f); }
    }
    void tile (Graphics& g, Rect r, bool lit) const override { g.setColour (lit ? c.lit : c.screenRaised); g.fillRoundedRectangle (r, 8.f); }
    void screenCap (Graphics& g, Rect r, bool over, bool down) const override
    {
        g.setColour (down ? c.screenLine : over ? c.screenOff : c.screenRaised); g.fillRoundedRectangle (r, radius);
        g.setColour (c.screenLine); g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.f);
    }

    void whiteKey (Graphics& g, Rect r, bool down, bool over) const override
    {
        r = r.withTrimmedRight (2).withTrimmedBottom (3);
        if (! down) { g.setColour (c.ink.withAlpha (0.35f)); g.fillPath (rounded (r.translated (0, 1.5f), radius, false, false)); }
        g.setColour (down ? c.signal : over ? c.surface : c.key); g.fillPath (rounded (r, radius, false, false));
    }
    void blackKey (Graphics& g, Rect r, bool down, bool over) const override
    {
        g.setColour (c.ink.withAlpha (0.3f)); g.fillPath (rounded (r.translated (0, 3).expanded (1, 0), radius, false, false));
        g.setColour (down ? c.signal : c.keyDark); g.fillPath (rounded (r, radius, false, false));
        if (! down) { g.setColour (over ? c.inkMuted : c.keyDark.brighter (0.18f)); g.fillPath (rounded (r.withTop (r.getBottom() - 5), radius, false, false)); }
    }
    void panel (Graphics& g, Rect r) const override
    {
        g.setColour (c.ink.withAlpha (0.45f)); g.fillRect (g.getClipBounds());
        shadow (g, r, 8.f, 14.f, 26.f, 0.4f); g.setColour (c.surface); g.fillRoundedRectangle (r, 8.f); g.setColour (c.line); g.drawRoundedRectangle (r, 8.f, 1.f);
    }

private:
    static constexpr float radius = 4.f;
    // A soft shadow made of stacked shapes: cheap, and sharp at any scale
    void shadow (Graphics& g, Rect r, float rad, float dy, float blur, float alpha) const
    {
        const int n = juce::jmax (1, juce::roundToInt (blur * 0.8f)); const float each = 1.f - std::pow (1.f - alpha, 1.f / (float) n);
        g.setColour (c.ink.withAlpha (each));
        for (int i = 0; i < n; ++i) { const float e = n == 1 ? 0.f : blur * 0.5f * (1.f - 2.f * (float) i / (float) (n - 1)); g.fillRoundedRectangle (r.translated (0, dy).expanded (e), juce::jmax (0.f, rad + e)); }
    }
    void sunk (Graphics& g, Rect r, const juce::Path& body) const
    {
        Graphics::ScopedSaveState save (g); g.reduceClipRegion (body);
        for (int i = 0; i < 4; ++i) { g.setColour (juce::Colours::black.withAlpha (0.14f - 0.03f * (float) i)); g.fillRect (r.getX(), r.getY() + (float) i, r.getWidth(), 1.f); }
    }
};
}

const Finish& finish() { static const Metal metal; return metal; }
}
