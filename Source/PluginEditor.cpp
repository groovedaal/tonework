#include "PluginEditor.h"
#include <array>

using namespace tw;

namespace ui
{
// Room that a cap leaves below and beside itself
static constexpr int kShade = 6, kSide = 3, kCap = 44, kHeader = 64, kName = 172, kGap = 10;

//==============================================================================
// 5x7 letters, one byte per column, lowest bit on top
static const juce::uint8* glyph (juce::juce_wchar c)
{
    static const juce::uint8 az[26][5] {
        { 126, 9, 9, 9, 126 }, { 127, 73, 73, 73, 54 }, { 62, 65, 65, 65, 34 }, { 127, 65, 65, 65, 62 }, { 127, 73, 73, 73, 65 }, { 127, 9, 9, 9, 1 }, { 62, 65, 73, 73, 58 },
        { 127, 8, 8, 8, 127 }, { 0, 65, 127, 65, 0 }, { 32, 64, 65, 63, 1 }, { 127, 8, 20, 34, 65 }, { 127, 64, 64, 64, 64 }, { 127, 2, 12, 2, 127 }, { 127, 4, 8, 16, 127 },
        { 62, 65, 65, 65, 62 }, { 127, 9, 9, 9, 6 }, { 62, 65, 81, 33, 94 }, { 127, 9, 25, 41, 70 }, { 38, 73, 73, 73, 50 }, { 1, 1, 127, 1, 1 }, { 63, 64, 64, 64, 63 },
        { 31, 32, 64, 32, 31 }, { 63, 64, 56, 64, 63 }, { 99, 20, 8, 20, 99 }, { 7, 8, 112, 8, 7 }, { 97, 81, 73, 69, 67 } };
    static const juce::uint8 num[10][5] { { 62, 81, 73, 69, 62 }, { 0, 66, 127, 64, 0 }, { 66, 97, 81, 73, 70 }, { 33, 65, 69, 75, 49 }, { 24, 20, 18, 127, 16 }, { 39, 69, 69, 69, 57 }, { 60, 74, 73, 73, 48 }, { 1, 113, 9, 5, 3 }, { 54, 73, 73, 73, 54 }, { 6, 73, 73, 41, 30 } };
    static const juce::uint8 space[5] {}, dash[5] { 8, 8, 8, 8, 8 }, dot[5] { 0, 96, 96, 0, 0 }, sharp[5] { 20, 127, 20, 127, 20 }, other[5] { 0, 28, 28, 28, 0 };
    c = juce::CharacterFunctions::toUpperCase (c);
    if (c >= 'A' && c <= 'Z') return az[c - 'A'];
    if (c >= '0' && c <= '9') return num[c - '0'];
    return c == ' ' ? space : c == '-' || c == '_' ? dash : c == '.' ? dot : c == '#' ? sharp : other;
}
float dotText (juce::Graphics& g, const juce::String& t, float x, float y, float pitch)
{
    juce::Path p; const float d = pitch * 1.18f;     // the dots melt together
    for (auto c = t.getCharPointer(); ! c.isEmpty(); ++c, x += pitch * 6)
    {
        const auto* col = glyph (*c);
        for (int i = 0; i < 5; ++i) for (int r = 0; r < 7; ++r) if (col[i] >> r & 1) p.addEllipse (x + (float) i * pitch, y + (float) r * pitch, d, d);
    }
    g.fillPath (p);
    return x;
}

static void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> r)
{
    const float w = r.getWidth(), x = r.getX(), y = r.getY(), m = r.getCentreY();
    switch (icon)
    {
        case Icon::Previous: { juce::Path p; p.addTriangle (x + w * 0.2f, m, x + w * 0.75f, y + w * 0.15f, x + w * 0.75f, y + w * 0.85f); g.fillPath (p); break; }
        case Icon::Next: case Icon::Play: { juce::Path p; p.addTriangle (x + w * 0.85f, m, x + w * 0.2f, y + w * 0.1f, x + w * 0.2f, y + w * 0.9f); g.fillPath (p); break; }
        case Icon::Stop: g.fillRect (r.reduced (w * 0.12f)); break;
        // One basic shape per source: a disc, a stack of bars, four squares, a field of dots
        case Icon::Disc: g.fillEllipse (r); break;
        case Icon::Bars: for (int i = 0; i < 3; ++i) g.fillRect (x + (float) i * w * 0.36f, y + (float) (2 - i) * w * 0.24f, w * 0.28f, w * (0.52f + (float) i * 0.24f)); break;
        case Icon::Squares: for (int i = 0; i < 4; ++i) g.fillRect (x + (float) (i % 2) * w * 0.56f, y + (float) (i / 2) * w * 0.56f, w * 0.44f, w * 0.44f); break;
        case Icon::Dots: for (int i = 0; i < 9; ++i) g.fillEllipse (x + (float) (i % 3) * w * 0.38f, y + (float) (i / 3) * w * 0.38f, w * 0.24f, w * 0.24f); break;
        case Icon::None: break;
    }
}
juce::Rectangle<int> Cap::face() const { return getLocalBounds().withTrimmedBottom (kShade).withTrimmedLeft (isConnectedOnLeft() ? 0 : kSide).withTrimmedRight (isConnectedOnRight() ? 0 : kSide); }
void Cap::paintButton (juce::Graphics& g, bool, bool down)
{
    const auto& f = finish(); CapState st; st.on = getToggleState(); st.over = fade.value; st.down = down; st.enabled = isEnabled(); st.primary = primary;
    st.joinLeft = isConnectedOnLeft(); st.joinRight = isConnectedOnRight();
    const auto r = face();
    f.cap (g, r.toFloat(), st); g.setColour (f.capInk (st).withMultipliedAlpha (isEnabled() ? 1.f : 0.45f));
    if (menu)
    {
        juce::Path p; const float x = (float) r.getRight() - 20, y = (float) r.getCentreY(); p.addTriangle (x - 5, y - 3, x + 5, y - 3, x, y + 3); g.fillPath (p);
        f.text (g, getButtonText(), r.withTrimmedLeft (14).withTrimmedRight (32), juce::Justification::centredLeft, Type::Preset); return;
    }
    const auto t = getButtonText().toUpperCase(); const float iw = icon == Icon::None ? 0.f : 14.f, gap = iw > 0 && t.isNotEmpty() ? 8.f : 0.f, tw = juce::jmin (f.width (t, Type::Label), (float) r.getWidth() - iw - gap - 8);
    const float x = (float) r.getCentreX() - (iw + gap + tw) / 2;
    if (iw > 0) drawIcon (g, icon, { x, (float) r.getCentreY() - iw / 2, iw, iw });
    f.text (g, t, juce::Rectangle<float> (x + iw + gap - 1, (float) r.getY(), tw + 3, (float) r.getHeight()).toNearestInt(), juce::Justification::centred, Type::Label);
}
void ScreenCap::paintButton (juce::Graphics& g, bool, bool down)
{
    const auto& f = finish(); f.screenCap (g, getLocalBounds().toFloat(), fade.value, down);
    g.setColour (f.screenCapInk (down)); f.text (g, getButtonText().toUpperCase(), getLocalBounds(), juce::Justification::centred, Type::Label);
}

void Keys::drawWhiteNote (int n, juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over, juce::Colour, juce::Colour)
{
    const auto& f = finish(); f.whiteKey (g, r, down, over);
    if (n % 12 == 0) { g.setColour (down ? f.c.onSignal : over ? f.c.hover : f.c.ink); f.text (g, juce::MidiMessage::getMidiNoteName (n, true, true, 3), r.withTrimmedBottom (6).withTrimmedRight (2).toNearestInt(), juce::Justification::centredBottom, Type::Value); }
}
void Keys::drawBlackNote (int, juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over, juce::Colour) { finish().blackKey (g, r, down, over); }

Look::Look()
{
    const auto& c = finish().c;
    setColour (juce::PopupMenu::backgroundColourId, c.key);
    setColour (juce::PopupMenu::textColourId, c.ink);
    setColour (juce::PopupMenu::headerTextColourId, c.ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, c.hover);
    setColour (juce::PopupMenu::highlightedTextColourId, c.onHover);
    setColour (juce::TextButton::buttonColourId, c.key);
    setColour (juce::TextButton::buttonOnColourId, c.ink);
    setColour (juce::TextButton::textColourOffId, c.ink);
    setColour (juce::TextButton::textColourOnId, c.onSignal);
    setColour (juce::TextEditor::backgroundColourId, c.key);
    setColour (juce::TextEditor::textColourId, c.ink);
    setColour (juce::TextEditor::outlineColourId, c.ink);
    setColour (juce::TextEditor::focusedOutlineColourId, c.signal);
    setColour (juce::TextEditor::highlightColourId, c.tick);
    setColour (juce::TextEditor::highlightedTextColourId, c.ink);
    setColour (juce::CaretComponent::caretColourId, c.signal);
    setColour (juce::AlertWindow::backgroundColourId, c.surface);
    setColour (juce::AlertWindow::textColourId, c.ink);
    setColour (juce::AlertWindow::outlineColourId, c.ink);
    setColour (juce::TooltipWindow::backgroundColourId, c.screen);
    setColour (juce::TooltipWindow::textColourId, c.screenInk);
    setColour (juce::TooltipWindow::outlineColourId, c.screenLine);
}
juce::Typeface::Ptr Look::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName()) return finish().type (f.isBold() ? Type::Label : Type::Value).face;
    return LookAndFeel_V4::getTypefaceForFont (f);
}
// Buttons that JUCE makes itself, in dialogs
void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool down)
{
    CapState st; st.over = over ? 1.f : 0.f; st.down = down; g.setColour (finish().capInk (st).withMultipliedAlpha (b.isEnabled() ? 1.f : 0.45f)); finish().text (g, b.getButtonText().toUpperCase(), b.getLocalBounds().withTrimmedBottom (kShade), juce::Justification::centred, Type::Label);
}
void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    CapState st; st.over = over ? 1.f : 0.f; st.down = down; st.enabled = b.isEnabled(); finish().cap (g, b.getLocalBounds().withTrimmedBottom (kShade).reduced (kSide, 0).toFloat(), st);
}

//==============================================================================
float Shared::shown (int param, bool& locked) const
{
    locked = false;
    if (locking (param))
    {
        const auto st = p.step (step);
        if (auto* l = st.lock (param)) { locked = true; return *l; }
    }
    return p.value (param);
}
void Shared::write (int param, float v)
{
    if (locking (param)) p.editPattern ([&] (Pattern& t) { t.steps[(size_t) step].setLock (param, v); });
    else p.setValue (param, v, false);
}

juce::String shortName (int p)
{
    switch (p)
    {
        case GAIN: return "Volume"; case LSTART: return "Loop start"; case XFADE: return "Crossfade"; case GPITCH: return "Pitch rnd"; case GREV: return "Reverse";
        case FENV: return "Env amt"; case FA: case MA: return "Attack"; case FD: case MD: return U ("Decay"); case FS: case MS: return U ("Sustain"); case FR: case MR: return "Release";
        case AR: return "Release"; case VELA: return "Vel to vol"; case VELF: return "Vel cutoff"; case DRIVE: return "Drive"; case DRVPOS: return "Drive point";
        case L1RATE: case L2RATE: case X1RATE: case X2RATE: case CRATE: return "Rate"; case L1SYNC: case L2SYNC: case X1SYNC: case X2SYNC: return U ("Sync");
        case L1WAVE: case L2WAVE: case X1WAVE: case X2WAVE: return "Wave"; case L1TRIG: case L2TRIG: return "Trigger"; case L1PH: case L2PH: return "Phase"; case L1FADE: case L2FADE: return "Fade in";
        case L1DEP: case L2DEP: case X1DEP: case X2DEP: case MDEP: return "Amount"; case L1DEST: case L2DEST: case X1DEST: case X2DEST: case MDEST: return "Dest";
        case WDEP: return "Wheel"; case WDEST: return "Wheel to"; case PDEP: return U ("Pressure"); case PDEST: return U ("Pressure to"); case BEND: return "Bend"; case KEYT: return "Key track";
        case F1T: case F2T: return "Type"; case F1M: case F2M: return "Mix"; case SCHO: return "To chorus"; case SDLY: return "To delay"; case SREV: return "To reverb";
        case CDEPTH: return "Depth"; case DTIME: return "Time"; case DFB: return "Feedback"; case DTONE: return "Tone"; case DPING: return "Ping-pong"; case DREV: return "To reverb";
        case RSIZE: return U ("Size"); case RDAMP: return "Damping"; case RPRE: return "Pre-delay"; case ARP: return "Mode"; case ARATE: return "Rate"; case ARANGE: return "Octaves"; case AGATE: return "Gate";
        case RES: return "Resonance"; case GSPRAY: return U ("Spray"); case BPM: return "Tempo"; case SEQ: return "Sequence";
        case GEN: return "Mode"; case GNDEN: return "Density"; case GNCHG: return "Change"; case GNSEED: return "Seed"; case GNROOT: return "Key"; case GNSCALE: return "Scale"; case GNRANGE: return "Octaves";
        default: break;
    }
    if (p >= kNumMain)
        switch ((p - kNumMain) % kNumPad) { case PDRV: return "Drive"; case PCHOKE: return "Choke"; default: return defs()[(size_t) p].name.fromFirstOccurrenceOf (" ", false, false).fromFirstOccurrenceOf (" ", false, false); }
    return defs()[(size_t) p].name;
}
static constexpr int kDial = 62, kAside = 56;      // knob with its dots
static int fxTypeOf (const ToneworkProcessor& p, int id) { return (int) p.value (id >= F2T ? F2T : F1T); }
static bool isFxKnob (int id) { return (id >= F1A && id <= F1D) || (id >= F2A && id <= F2D); }

Control::Control (Shared& x, int param, bool c) : s (x), id (param), compact (c) { setParam (param); }
void Control::setParam (int q) { id = q; setTitle (defs()[(size_t) q].name); setTooltip (defs()[(size_t) q].name); last = -1e9f; repaint(); }
bool Control::isMenu() const { return defs()[(size_t) id].kind == Choice; }
juce::String Control::label() const
{
    if (isFxKnob (id)) return U (fxLabels (fxTypeOf (s.p, id)).p[id - (id >= F2T ? F2A : F1A)]).toUpperCase();
    return shortName (id).toUpperCase();
}
juce::String Control::valueText (float v) const
{
    if (id == F1A || id == F2A)
    {
        const int t = fxTypeOf (s.p, id);
        static const char* bt[] { "1/32", "1/16T", "1/16", "1/8T", "1/16.", "1/8", "1/4T", "1/8.", "1/4" };
        if (t == 11) return bt[juce::jlimit (0, 8, (int) (v * 8.99f))];
        if (t == 14) return juce::String (juce::roundToInt ((v * 2 - 1) * 12.f)) + " st";
        if (t == 5) { const float b = v * 2 - 1; return juce::String (juce::roundToInt (b * std::abs (b) * 2000)) + " Hz"; }
    }
    const auto t = formatValue (id, v);
    return t;
}
bool Control::refresh()
{
    bool lk; const float v = s.shown (id, lk);
    const int extra = (isFxKnob (id) ? fxTypeOf (s.p, id) : 0) + (s.locking (id) ? 100 : 0);
    if (juce::exactlyEqual (v, last) && lk == lastLock && extra == lastExtra) return false;
    last = v; lastLock = lk; lastExtra = extra; repaint(); return true;
}

bool Control::isBox() const { return compact || isMenu() || defs()[(size_t) id].kind == Bool; }
juce::Rectangle<int> Control::box() const
{
    const auto r = getLocalBounds();
    return aside ? r.withTrimmedLeft (kAside + 6).withTrimmedBottom (kShade).withTrimmedRight (kSide) : compact ? r.withTrimmedTop (18).withTrimmedBottom (kShade).reduced (kSide, 0) : r.withHeight (40).withY (12).reduced (3, 0);
}
juce::Rectangle<int> Control::lit() const
{
    if (! isBox()) return {};
    bool lk; const float v = s.shown (id, lk);
    return lk || (defs()[(size_t) id].kind == Bool && v > 0.5f) ? box() : juce::Rectangle<int>();
}

void Control::paint (juce::Graphics& g)
{
    const auto& f = finish(); const auto& c = f.c;
    bool lk; const float v = s.shown (id, lk);
    const auto& d = defs()[(size_t) id];
    const bool dead = isFxKnob (id) && fxTypeOf (s.p, id) == 0, off = s.step >= 0 && ! compact && ! s.locking (id);
    const auto r = getLocalBounds(); const float faint = off ? 0.45f : 1.f, over = pressed ? 1.f : fade.value;
    const auto words = c.ink.interpolatedWith (c.hover, over).withMultipliedAlpha (faint);

    if (isBox())
    {
        CapState st; st.on = ! lit().isEmpty(); st.over = fade.value; st.down = pressed;
        const auto b = box(); f.cap (g, b.toFloat(), st); g.setColour (f.capInk (st)); f.text (g, valueText (v), b.reduced (4, 0), juce::Justification::centred, Type::Value);
        g.setColour (words);
        if (aside) f.text (g, label(), r.withWidth (kAside).withTrimmedBottom (kShade), juce::Justification::centredRight, Type::Small);
        else if (compact) f.text (g, label(), r.withHeight (16).withTrimmedLeft (kSide + 1), juce::Justification::centredLeft, Type::Small);
        else f.text (g, label(), r.withTop (kDial + 2).withHeight (17), juce::Justification::centred, Type::Small);
        return;
    }
    const auto k = juce::Rectangle<int> (r.getCentreX() - kDial / 2, 0, kDial, kDial).toFloat();
    const float n = toNorm (id, v), a0 = -2.4f, a1 = 2.4f, a = a0 + n * (a1 - a0);
    const bool bip = d.lo < 0 && d.unit != "dB";
    const float from = bip ? a0 + toNorm (id, 0) * (a1 - a0) : a0;
    KnobState ks; ks.angle = a; ks.over = dead ? 0.f : over; ks.held = pressed && ! dead; ks.locked = lk; ks.dead = dead;
    // Scale: 21 marks around the knob, lit up to the value, from the centre when the range crosses zero
    for (int i = 0; i <= 20; ++i)
    {
        const float t = a0 + (float) i * 0.05f * (a1 - a0); const bool in = ! dead && t >= juce::jmin (from, a) - 0.01f && t <= juce::jmax (from, a) + 0.01f;
        f.tick (g, k.getCentre(), kDial / 2 - 0.5f, t, in, ks);
    }
    f.knob (g, ball, k, getPosition().toFloat(), ks);
    if (dead) return;
    g.setColour (words); f.text (g, label(), r.withTop (kDial + 2).withHeight (17), juce::Justification::centred, Type::Small);
    g.setColour (c.ink.interpolatedWith (c.hover, over)); f.text (g, valueText (v), r.withTop (kDial + 19).withHeight (16), juce::Justification::centred, Type::Value);
}

void Control::mouseDown (const juce::MouseEvent& e)
{
    moved = false; dragging = false;
    if (e.mods.isPopupMenu()) { showOptions(); return; }
    bool lk; start = toNorm (id, s.shown (id, lk)); dragging = pressed = true; repaint();
}
void Control::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging || e.mods.isPopupMenu()) return;
    if (! moved && e.getDistanceFromDragStart() < 4) return;
    if (! moved) { moved = true; if (! s.locking (id)) { s.p.param (id)->beginChangeGesture(); gesture = true; } }
    const auto& d = defs()[(size_t) id];
    const float px = (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY());
    const float steps = d.kind == Float ? 0 : d.hi - d.lo;
    const float range = e.mods.isShiftDown() ? 1200.f : steps > 0 && steps < 16 ? 14.f * steps : 220.f;
    s.write (id, fromNorm (id, start + px / range)); refresh();
}
void Control::mouseUp (const juce::MouseEvent&)
{
    if (gesture) { s.p.param (id)->endChangeGesture(); gesture = false; }
    if (dragging && ! moved)
    {
        if (isMenu()) showChoices();
        else if (defs()[(size_t) id].kind == Bool) { bool lk; const float v = s.shown (id, lk); if (s.locking (id)) s.write (id, v > 0.5f ? 0.f : 1.f); else s.p.setValue (id, v > 0.5f ? 0.f : 1.f); }
    }
    dragging = pressed = false; repaint(); refresh();
}
void Control::resetValue()
{
    if (s.locking (id)) s.p.editPattern ([&] (Pattern& t) { t.steps[(size_t) s.step].clearLock (id); });
    else s.p.setValue (id, defs()[(size_t) id].def);
    refresh();
}
void Control::mouseDoubleClick (const juce::MouseEvent&) { if (! isMenu() && defs()[(size_t) id].kind != Bool) { dragging = false; resetValue(); } }
void Control::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    const auto& d = defs()[(size_t) id]; bool lk; const float v = s.shown (id, lk);
    const float dy = w.deltaY * (w.isReversed ? -1.f : 1.f);
    if (std::abs (dy) < 0.0001f) return;
    const float n = d.kind == Float ? fromNorm (id, toNorm (id, v) + dy * 0.15f) : juce::jlimit (d.lo, d.hi, v + (dy > 0 ? 1.f : -1.f));
    if (s.locking (id)) s.write (id, n); else s.p.setValue (id, n);
    refresh();
}
void Control::showChoices()
{
    juce::PopupMenu m; const auto& d = defs()[(size_t) id]; bool lk; const int cur = juce::roundToInt (s.shown (id, lk));
    for (int i = 0; i < d.choices.size(); ++i) m.addItem (i + 1, d.choices[i], true, i == cur);
    juce::Component::SafePointer<Control> self (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withStandardItemHeight (30).withMaximumNumColumns (2), [self] (int r)
    {
        if (self == nullptr || r == 0) return;
        if (self->s.locking (self->id)) self->s.write (self->id, (float) (r - 1)); else self->s.p.setValue (self->id, (float) (r - 1));
        self->refresh();
    });
}
void Control::showOptions()
{
    bool lk; s.shown (id, lk); juce::PopupMenu m;
    m.addSectionHeader (defs()[(size_t) id].name);
    if (defs()[(size_t) id].kind != Choice && defs()[(size_t) id].kind != Bool) m.addItem (1, "Type a value...");
    m.addItem (2, s.locking (id) ? "Clear this step's lock" : "Default value", ! s.locking (id) || lk);
    juce::Component::SafePointer<Control> self (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withStandardItemHeight (30), [self] (int r)
    {
        if (self == nullptr) return;
        if (r == 1) self->typeValue(); else if (r == 2) self->resetValue();
    });
}
void Control::typeValue()
{
    entry = std::make_unique<juce::TextEditor>(); addAndMakeVisible (*entry);
    entry->setBounds (getLocalBounds().withSizeKeepingCentre (getWidth() - 4, 26)); entry->setFont (finish().font (Type::Value));
    bool lk; entry->setText (valueText (s.shown (id, lk)), false); entry->selectAll(); entry->grabKeyboardFocus();
    auto finish = [this] (bool ok)
    {
        if (entry == nullptr) return;
        const auto t = entry->getText();
        if (ok && t.isNotEmpty())
        {
            const float v = fromNorm (id, s.p.param (id)->getValueForText (t));
            if (s.locking (id)) s.write (id, v); else s.p.setValue (id, v);
        }
        juce::Component::SafePointer<Control> self (this);
        juce::MessageManager::callAsync ([self] { if (self != nullptr) { self->entry.reset(); self->refresh(); } });
    };
    entry->onReturnKey = [finish] { finish (true); };
    entry->onEscapeKey = [finish] { finish (false); };
    entry->onFocusLost = [finish] { finish (true); };
}

//==============================================================================
SourceView::SourceView (Shared& x) : s (x)
{
    addAndMakeVisible (menu); menu.onClick = [this] { showMenu(); };
    setTitle ("Source");
}
void SourceView::resized() { menu.setBounds (getWidth() - 16 - 92, 10, 92, 38); }
juce::Rectangle<int> SourceView::padArea (int i) const
{
    auto r = waveArea(); const int w = r.getWidth() + 6;
    return juce::Rectangle<int>::leftTopRightBottom (r.getX() + i * w / 8, r.getY(), r.getX() + (i + 1) * w / 8 - 6, r.getBottom());
}

// A waveform is printed: solid in the middle, and falling apart towards its edge
void SourceView::wave (juce::Graphics& g, size_t slot, const Sample* smp, juce::Rectangle<float> r, juce::Colour ink)
{
    if (waves.size() <= slot) waves.resize (slot + 1);
    const auto at = r + getPosition().toFloat(); std::vector<float> up, dn;
    // Reading the peaks of a long sample takes a while: only when the picture is about to change
    auto levels = [&]
    {
        const int cols = juce::jmax (2, (int) (r.getWidth() / 3.f)); up.resize ((size_t) cols); dn.resize ((size_t) cols); float peak = 0.0001f; if (smp == nullptr) return;
        for (int x = 0; x < cols; ++x)
        {
            const auto n = (juce::int64) smp->length; const int a = (int) (x * n / cols), e = juce::jmax (a + 1, (int) ((x + 1) * n / cols));
            const auto m = smp->level[0].findMinMax (0, Sample::kGuard + a, e - a);
            up[(size_t) x] = juce::jmax (0.f, m.getEnd()); dn[(size_t) x] = juce::jmax (0.f, -m.getStart()); peak = juce::jmax (peak, up[(size_t) x], dn[(size_t) x]);
        }
        for (auto* v : { &up, &dn }) for (auto& q : *v) q = std::pow (q / peak, 0.7f);
    };
    finish().print (g, waves[slot], r, getPosition().toFloat(), ink, (juce::int64) (juce::pointer_sized_int) smp, [&] (float x, float y)
    {
        if (up.empty()) levels();
        const float u = (x - at.getX()) / at.getWidth() * (float) (up.size() - 1), d = std::abs (y - at.getCentreY()) / (at.getHeight() / 2); if (u < 0 || u > (float) (up.size() - 1) || d > 1) return 0.f;
        const auto& l = y < at.getCentreY() ? up : dn; const auto i = (size_t) u; const float next = l[juce::jmin (i + 1, l.size() - 1)], v = l[i] + (next - l[i]) * (u - (float) i);
        return d < v ? 0.2f + 0.76f * std::pow (1.f - d / v, 0.8f) : std::abs (y - at.getCentreY()) < 3.f ? 0.5f : 0.f;
    });
}
void SourceView::paintKit (juce::Graphics& g, const Bank& bank)
{
    const auto& f = finish();
    for (int i = 0; i < 8; ++i)
    {
        const auto b = padArea (i).toFloat(); const bool sel = i == s.pad, down = note == kPadBaseNote + i; const auto ink = f.tileInk (sel, down);
        f.tile (g, b, sel, i == hot ? fade.value : 0.f, down);
        wave (g, (size_t) i, bank.pads[i].get(), b.reduced (8, 28), ink);
        g.setColour (ink); f.text (g, bank.pads[i] != nullptr ? bank.pads[i]->name.toUpperCase() : "EMPTY", b.reduced (10, 0).withTop (b.getBottom() - 27).withHeight (18).toNearestInt(), juce::Justification::centredLeft, Type::Label);
        f.text (g, juce::MidiMessage::getMidiNoteName (kPadBaseNote + i, true, true, 3), b.reduced (10, 0).withHeight (18).translated (0, 7).toNearestInt(), juce::Justification::centredLeft, Type::Value);
    }
    f.bleed (g, edge, padArea (s.pad).toFloat(), getPosition().toFloat(), f.c.screenInk);
}
void SourceView::paintMulti (juce::Graphics& g, const Bank& bank)
{
    // A composition of blocks, keys across and velocity upwards
    const auto& f = finish(); const auto r = waveArea().toFloat(); const float kw = r.getWidth() / 128.f, vh = r.getHeight() / 128.f; size_t i = 0;
    for (auto& z : bank.multi)
    {
        const auto b = juce::Rectangle<float>::leftTopRightBottom (r.getX() + (float) z.lo * kw, r.getBottom() - (float) (z.vhi + 1) * vh, r.getX() + (float) (z.hi + 1) * kw, r.getBottom() - (float) z.vlo * vh).withTrimmedRight (3).withTrimmedTop (z.vhi < 127 ? 3.f : 0.f);
        const bool dark = (i * 5 + (z.vlo > 0 ? 2 : 0)) % 7 == 3; const auto ink = f.tileInk (dark, false); f.tile (g, b, dark, 0, false);
        if (b.getWidth() > 60) wave (g, i, z.sample.get(), b.reduced (5, 4), ink);
        else if (b.getWidth() > 24 && b.getHeight() > 20) { g.setColour (ink); f.text (g, juce::MidiMessage::getMidiNoteName (juce::roundToInt (z.root), true, true, 3), b.reduced (4, 3).toNearestInt(), juce::Justification::bottomLeft, Type::Value); }
        ++i;
    }
}

void SourceView::paint (juce::Graphics& g)
{
    const auto& f = finish(); const auto& c = f.c; f.well (g, getLocalBounds().toFloat());
    const int m = mode(); const auto bank = s.p.bank(); if (bank == nullptr) return;
    const auto r = waveArea(); auto& en = s.p.engine;
    const juce::String title = m == ModeKit ? bank->kitName : m == ModeMulti ? bank->multiName : bank->single != nullptr ? bank->single->name : juce::String ("No sample");
    juce::String info;
    if (m == ModeMulti) info = juce::String (bank->multi.size()) + (bank->multi.size() == 1 ? " zone" : " zones");
    else if (m == ModeKit) info = "Pad " + juce::String (s.pad + 1) + (bank->pads[s.pad] != nullptr ? ": " + bank->pads[s.pad]->name : juce::String());
    else if (bank->single != nullptr) info = juce::String (bank->single->length / bank->single->sampleRate, 2) + " s, root " + juce::MidiMessage::getMidiNoteName (juce::roundToInt (bank->single->root), true, true, 3);
    g.setColour (c.screenInk); const float tx = dotText (g, title.substring (0, 32), 17, 15, 3.5f) + 10;
    f.text (g, s.p.loading ? "Loading..." : info, { (int) tx, 14, 420, 24 }, juce::Justification::centredLeft, Type::Value);

    if (m == ModeSingle || m == ModeGrain)
    {
        wave (g, 0, bank->single.get(), r.toFloat(), c.screenInk);
        bool lk; auto xOf = [&] (float v) { return (float) r.getX() + v * (float) r.getWidth(); };
        const float st = s.shown (START, lk), e = s.shown (END, lk), y = (float) r.getY(), h = (float) r.getHeight();
        auto veil = [&] (float a, float b, float alpha) { g.setColour (c.screen.withAlpha (alpha)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (a) - (a <= 0 ? 4.f : 0.f), y, xOf (b) + (b >= 1 ? 4.f : 0.f), y + h)); };
        veil (0, st, 0.8f); veil (e, 1, 0.8f);
        auto handle = [&] (float v, int id, bool top)
        {
            const float x = xOf (v); g.setColour (c.screenInk.interpolatedWith (c.hover, grab == id ? 1.f : hot == id ? fade.value : 0.f)); g.fillRect (x - 1, y, 2.f, h);
            if (top) g.fillRect (x - 6, y, 12.f, 9.f); else g.fillRect (x - 6, y + h - 9, 12.f, 9.f);
        };
        if (m == ModeGrain)
        {
            // What the grains read stays dark; the rest of the sound steps back
            const float gp = st + s.shown (GPOS, lk) * (e - st), sp = s.shown (GSPRAY, lk) * 0.5f * (e - st);
            veil (st, juce::jmax (st, gp - sp), 0.55f); veil (juce::jmin (e, gp + sp), e, 0.55f); handle (gp, GPOS, false);
        }
        handle (st, START, true); handle (e, END, true);
        if (m == ModeSingle && s.shown (LOOP, lk) > 0.5f) handle (s.shown (LSTART, lk), LSTART, false);
        g.setColour (c.screenInk);
        for (auto& v : en.shown) { const float x = v.load(); if (x >= 0) g.fillRect (xOf (juce::jmin (1.f, x)) - 1.5f, y, 3.f, h); }
    }
    else if (m == ModeMulti)
    {
        paintMulti (g, *bank); const float kw = (float) r.getWidth() / 128.f;
        g.setColour (c.screenInk);
        for (auto& v : en.shownNote) if (const int n = v.load(); n >= 0) g.fillRect ((float) r.getX() + (float) n * kw, (float) r.getY(), 4.f, (float) r.getHeight());
        if (bank->multi.empty()) f.text (g, "Drop a folder of samples with the note in each name", r, juce::Justification::centred, Type::Body);
    }
    else
    {
        paintKit (g, *bank);
        for (int i = 0; i < 8; ++i)
            if (const float light = en.padLight[(size_t) i].load(); light > 0.02f) { const auto b = padArea (i).toFloat(); const float z = 34 * light; g.setColour (f.tileInk (i == s.pad, note == kPadBaseNote + i)); g.fillEllipse (b.getRight() - 9 - z, b.getY() + 8, z, z); }
    }
    if (over) { g.setColour (c.hover); g.drawRect (getLocalBounds().toFloat(), 4.f); }
}

int SourceView::handleAt (juce::Point<int> q) const
{
    const auto r = waveArea(); const int m = mode(); if ((m != ModeSingle && m != ModeGrain) || ! r.expanded (10, 0).contains (q)) return 0;
    bool lk; int id = 0; const float x = (float) (q.x - r.getX()) / (float) r.getWidth(); float best = 14.f / (float) r.getWidth();
    auto test = [&] (float v, int k) { if (std::abs (v - x) < best) { best = std::abs (v - x); id = k; } };
    test (s.shown (START, lk), START); test (s.shown (END, lk), END);
    if (m == ModeSingle && s.shown (LOOP, lk) > 0.5f && q.y > r.getCentreY()) test (s.shown (LSTART, lk), LSTART);
    return m == ModeGrain && id == 0 ? (int) GPOS : id;
}
int SourceView::spotAt (juce::Point<int> q) const
{
    if (mode() == ModeKit) { for (int i = 0; i < 8; ++i) if (padArea (i).contains (q)) return i; return -1; }
    const int id = handleAt (q); return id == 0 ? -1 : id;
}
void SourceView::mouseMove (const juce::MouseEvent& e)
{
    const int n = spotAt (e.getPosition()); if (n >= 0 && n != hot) { hot = n; repaint(); }
    fade.to (n >= 0 && ! e.source.isTouch());
}
void SourceView::mouseDown (const juce::MouseEvent& e)
{
    grab = 0; const int m = mode(); const auto r = waveArea();
    if (m == ModeKit)
    {
        for (int i = 0; i < 8; ++i)
            if (padArea (i).contains (e.getPosition()))
            {
                if (e.mods.isPopupMenu()) { s.pad = i; showMenu(); return; }
                s.pad = i; note = kPadBaseNote + i;
                s.p.keyboard.noteOn (1, note, juce::jlimit (0.3f, 1.f, 0.4f + 0.7f * (float) (e.y - r.getY()) / (float) r.getHeight()));
                if (s.changed) s.changed();
                repaint();
            }
        return;
    }
    if (m == ModeMulti)
    {
        if (r.contains (e.getPosition())) { note = juce::jlimit (0, 127, (e.x - r.getX()) * 128 / r.getWidth()); s.p.keyboard.noteOn (1, note, juce::jlimit (0.05f, 1.f, (float) (r.getBottom() - e.y) / (float) r.getHeight())); }
        return;
    }
    grab = handleAt (e.getPosition());
    if (grab != 0 && ! s.locking (grab)) s.p.param (grab)->beginChangeGesture();
    if (grab != 0) drag (e);
}
void SourceView::drag (const juce::MouseEvent& e)
{
    if (grab == 0) return;
    const auto r = waveArea(); bool lk; float x = juce::jlimit (0.f, 1.f, (float) (e.x - r.getX()) / (float) r.getWidth());
    const float st = s.shown (START, lk), en = s.shown (END, lk);
    if (grab == START) x = juce::jmin (x, en - 0.002f);
    if (grab == END) x = juce::jmax (x, st + 0.002f);
    if (grab == GPOS) x = juce::jlimit (0.f, 1.f, (x - st) / juce::jmax (0.001f, en - st));
    s.write (grab, x); repaint();
}
void SourceView::mouseDrag (const juce::MouseEvent& e) { drag (e); }
void SourceView::mouseUp (const juce::MouseEvent&)
{
    if (note >= 0) { s.p.keyboard.noteOff (1, note, 0); note = -1; }
    if (grab != 0 && ! s.locking (grab)) s.p.param (grab)->endChangeGesture();
    grab = 0; repaint();
}
void SourceView::filesDropped (const juce::StringArray& f, int x, int y)
{
    over = false; juce::Array<juce::File> a; for (auto& q : f) a.add (juce::File (q));
    int pad = s.pad;
    if (mode() == ModeKit) for (int i = 0; i < 8; ++i) if (padArea (i).contains (x, y)) pad = i;
    s.pad = pad; s.p.loadFiles (a, pad); repaint();
}
void SourceView::showMenu()
{
    juce::PopupMenu m; const int md = mode();
    const auto& items = md == ModeKit ? factoryKits() : md == ModeMulti ? factoryMultis() : factorySingles();
    m.addItem (1, md == ModeKit ? "Load into pad " + juce::String (s.pad + 1) + "..." : md == ModeMulti ? "Load samples..." : "Load file...");
   #if ! JUCE_IOS
    if (md == ModeMulti || md == ModeKit) m.addItem (2, "Load folder...");
   #endif
    m.addSeparator(); m.addSectionHeader (U ("Factory"));
    for (int i = 0; i < (int) items.size(); ++i) m.addItem (100 + i, U (items[(size_t) i].name));
    juce::Component::SafePointer<SourceView> self (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (menu).withStandardItemHeight (30), [self, md] (int r)
    {
        if (self == nullptr || r == 0) return;
        if (r < 3) { self->openFiles (r == 2); return; }
        const auto& it = md == ModeKit ? factoryKits() : md == ModeMulti ? factoryMultis() : factorySingles();
        self->s.p.useFactory (md, it[(size_t) (r - 100)].id); self->repaint();
    });
}
void SourceView::openFiles (bool folder)
{
    const int md = mode(), pad = s.pad;
    chooser = std::make_unique<juce::FileChooser> (folder ? "Choose a folder" : "Choose audio", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.caf;*.m4a;*.mp3");
    int fl = juce::FileBrowserComponent::openMode | (folder ? juce::FileBrowserComponent::canSelectDirectories : juce::FileBrowserComponent::canSelectFiles);
    if (! folder && (md == ModeMulti || md == ModeKit)) fl |= juce::FileBrowserComponent::canSelectMultipleItems;
    juce::Component::SafePointer<SourceView> self (this);
    chooser->launchAsync (fl, [self, pad] (const juce::FileChooser& c)
    {
        if (self == nullptr) return;
        juce::Array<juce::File> files;
       #if JUCE_IOS
        // On iPadOS permission travels with the URL: copy to the temp folder before reading
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Tonework"); dir.deleteRecursively(); dir.createDirectory();
        for (auto& u : c.getURLResults())
            if (auto in = u.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)))
            {
                auto f = dir.getChildFile (juce::URL::removeEscapeChars (u.getFileName()));
                juce::FileOutputStream o (f); if (o.openedOk()) { o.writeFromInputStream (*in, -1); files.add (f); }
            }
       #else
        files = c.getResults();
       #endif
        if (! files.isEmpty()) self->s.p.loadFiles (files, pad);
        self->repaint();
    });
}
void SourceView::tick()
{
    bool active = s.p.loading; for (auto& v : s.p.engine.shown) active |= v.load() >= 0; for (auto& v : s.p.engine.padLight) active |= v.load() > 0.01f;
    float h = (float) mode() + (float) s.pad * 7.f + (float) (s.step + 1) * 100.f; bool lk;
    for (int q : { (int) START, (int) END, (int) LSTART, (int) LOOP, (int) GPOS, (int) GSPRAY }) h = h * 1.37f + s.shown (q, lk);
    juce::uint32 hv; std::memcpy (&hv, &h, 4);
    if (active || wasActive || hv != lastHash || lastBank != s.p.bank().get()) { lastBank = s.p.bank().get(); repaint(); }
    lastHash = hv; wasActive = active;
}

//==============================================================================
juce::Rectangle<int> StepGrid::cell (int i) const
{
    // Groups of four, a little apart
    const float gap = 5, group = 7, w = ((float) getWidth() - 2.f * kSide - 15 * gap - 3 * group) / 16.f, x = kSide + (float) i * (w + gap) + (float) (i / 4) * group;
    return juce::Rectangle<float> (x, 3, w, (float) (getHeight() - 3 - kShade)).toNearestInt();
}
int StepGrid::at (juce::Point<int> q) const { for (int i = 0; i < 15; ++i) if (q.x < cell (i).getRight() + 2) return i + s.page * 16; return 15 + s.page * 16; }
void StepGrid::lit (juce::Array<juce::Rectangle<int>>& out) const
{
    const auto pat = s.p.heardPattern(); const bool kit = (int) s.p.value (MODE) == ModeKit; const int len = (int) s.p.value (SLEN);
    for (int i = 0; i < 16; ++i)
    {
        const int n = i + s.page * 16; const auto& st = pat.steps[(size_t) n];
        if (n < len && (n == lastPlay || (kit ? st.has (kPadBaseNote + s.pad) : st.numNotes > 0))) out.add (cell (i) + getPosition());
    }
}
void StepGrid::paint (juce::Graphics& g)
{
    const auto pat = s.p.heardPattern(); const bool kit = (int) s.p.value (MODE) == ModeKit; const int len = (int) s.p.value (SLEN); const auto& f = finish(); const auto& c = f.c;
    for (int i = 0; i < 16; ++i)
    {
        const int n = i + s.page * 16; const auto& st = pat.steps[(size_t) n]; const auto r = cell (i);
        const bool on = kit ? st.has (kPadBaseNote + s.pad) : st.numNotes > 0, other = kit && ! on && st.numNotes > 0;
        CapState cs; cs.playing = n == lastPlay; cs.selected = n == s.step; cs.enabled = n < len; cs.down = n == down; cs.over = i == hot ? fade.value : 0.f; const float a = cs.enabled ? 1.f : 0.45f;
        f.cap (g, r.toFloat(), cs); const auto front = f.capInk (cs).withMultipliedAlpha (a); const bool filled = cs.playing || cs.down;
        g.setColour (front); f.text (g, juce::String (n + 1), r.reduced (8, 6).withHeight (14), juce::Justification::centredLeft, Type::Value);
        // A note is a diamond: the harder, the larger. An outline: another pad plays here.
        const auto o = juce::Point<float> ((float) r.getCentreX(), (float) r.getY() + (float) r.getHeight() * 0.56f); const float z = on ? 26.f + 14.f * (float) st.vel / 127.f : other ? 14.f : 11.f;
        g.setColour (filled || on || other || cs.over > 0 ? front : c.tick.withMultipliedAlpha (a)); f.note (g, o, z, other);
        if (on && ! kit) { g.setColour (filled ? cs.down ? c.hover : c.signal : c.onSignal); f.text (g, juce::MidiMessage::getMidiNoteName (st.notes[0], true, true, 3), juce::Rectangle<float> (34, 16).withCentre (o).toNearestInt(), juce::Justification::centred, Type::Value); }
        g.setColour (front);
        if (st.numNotes > 0)
        {
            juce::String info;
            if (st.cond) info << condNames()[st.cond] << " ";
            if (st.retrig > 1) info << "x" << (int) st.retrig << " ";
            if (on && ! kit && st.numNotes > 1) info << "+" << st.numNotes - 1;
            f.text (g, info.trim(), r.reduced (6, 3).removeFromBottom (14), juce::Justification::centredLeft, Type::Value);
        }
        if (st.numLocks > 0) g.fillRect (r.getRight() - 16, r.getY() + 8, 9, 9);
    }
}
bool StepGrid::canEdit()
{
    const int gen = (int) s.p.value (GEN); if (gen != GenBeats && gen != GenAll) return true;
    s.p.notify ("The rhythm is being generated. Write it to the pattern to edit it."); return false;
}
void StepGrid::select (int n) { if (s.step < 0 && ! canEdit()) return; s.step = s.step == n ? -1 : n; if (s.changed) s.changed(); repaint(); }
void StepGrid::toggle (int n)
{
    if (! canEdit()) return;
    const bool kit = (int) s.p.value (MODE) == ModeKit; const int pn = kPadBaseNote + s.pad;
    s.p.editPattern ([&] (Pattern& t)
    {
        auto& st = t.steps[(size_t) n];
        if (kit) { if (st.has (pn)) st.remove (pn); else st.add (pn); }
        else if (st.numNotes > 0) st.numNotes = 0;
        else { int nn = 60; for (int i = n - 1; i >= 0; --i) if (t.steps[(size_t) i].numNotes > 0) { nn = t.steps[(size_t) i].notes[0]; break; } st.add (nn); }
        if (st.numNotes == 0) st = {};
    });
    if (s.p.value (SEQ) < 0.5f) s.p.setValue (SEQ, 1);
    repaint();
}
void StepGrid::mouseDown (const juce::MouseEvent& e) { down = at (e.getPosition()); held = false; if (e.mods.isPopupMenu()) { select (down); down = -1; } else { startTimer (380); repaint(); } }
void StepGrid::timerCallback() { stopTimer(); if (down >= 0) { held = true; if (s.step != down) select (down); } }
void StepGrid::mouseUp (const juce::MouseEvent& e)
{
    stopTimer(); repaint(); if (down < 0 || held || at (e.getPosition()) != down) { down = -1; return; }
    if (editMode || s.step >= 0) select (down); else toggle (down);
    down = -1;
}

//==============================================================================
void StepField::paint (juce::Graphics& g)
{
    if (s.step < 0) return;
    const auto st = s.p.step (s.step); juce::String t, l; const bool kit = (int) s.p.value (MODE) == ModeKit;
    switch (kind)
    {
        case Note: l = "Note"; for (int i = 0; i < juce::jmin (4, st.numNotes); ++i) t << juce::MidiMessage::getMidiNoteName (st.notes[i], true, true, 3) << " "; if (st.numNotes == 0) t = "-"; if (kit) t = juce::String (st.numNotes) + (st.numNotes == 1 ? " pad" : " pads"); break;
        case Vel: l = "Velocity"; t = juce::String ((int) st.vel); break;
        case Len: l = "Length"; t = juce::String (st.length, 2); break;
        case Cond: l = U ("Condition"); t = condNames()[st.cond]; break;
        case Retrig: l = "Retrigs"; t = "x" + juce::String ((int) st.retrig); break;
        case Micro: l = "Microtiming"; t = (st.micro > 0 ? "+" : "") + juce::String (juce::roundToInt (st.micro * 100)) + " %"; break;
    }
    const auto& f = finish(); const auto r = getLocalBounds(), b = r.withTrimmedTop (18).withTrimmedBottom (kShade).reduced (kSide, 0); CapState cs; cs.over = fade.value; cs.down = pressed;
    g.setColour (f.c.ink.interpolatedWith (f.c.hover, pressed ? 1.f : fade.value)); f.text (g, l.toUpperCase(), r.withHeight (16).withTrimmedLeft (kSide + 1), juce::Justification::centredLeft, Type::Small);
    f.cap (g, b.toFloat(), cs); g.setColour (f.capInk (cs)); f.text (g, t.trim(), b.reduced (6, 0), juce::Justification::centred, Type::Value);
}
void StepField::mouseDown (const juce::MouseEvent&)
{
    if (s.step < 0) return;
    const auto st = s.p.step (s.step);
    start = kind == Vel ? st.vel : kind == Len ? st.length : kind == Retrig ? st.retrig : kind == Micro ? st.micro : 0;
    for (int i = 0; i < kMaxNotes; ++i) startNotes[i] = st.notes[i];
    if (kind != Cond) { pressed = true; repaint(); return; }
    juce::PopupMenu m; for (int i = 0; i < condNames().size(); ++i) m.addItem (i + 1, condNames()[i], true, i == st.cond);
    juce::Component::SafePointer<StepField> self (this); const int step = s.step;
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withStandardItemHeight (28).withMaximumNumColumns (2), [self, step] (int r)
    { if (self != nullptr && r > 0) { self->s.p.editPattern ([&] (Pattern& t) { t.steps[(size_t) step].cond = (juce::uint8) (r - 1); }); if (self->s.changed) self->s.changed(); } });
}
void StepField::mouseDrag (const juce::MouseEvent& e)
{
    if (s.step < 0 || kind == Cond) return;
    const float px = (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY());
    s.p.editPattern ([&] (Pattern& t)
    {
        auto& st = t.steps[(size_t) s.step];
        switch (kind)
        {
            case Vel: st.vel = (juce::uint8) juce::jlimit (1, 127, (int) (start + px * 0.6f)); break;
            case Len: st.length = juce::jlimit (0.05f, 16.f, start * std::pow (2.f, px / 60.f)); break;
            case Retrig: st.retrig = (juce::uint8) juce::jlimit (1, 8, (int) (start + px / 18.f)); break;
            case Micro: st.micro = juce::jlimit (-0.45f, 0.45f, start + px * 0.004f); break;
            case Note: if ((int) s.p.value (MODE) != ModeKit) for (int i = 0; i < st.numNotes; ++i) st.notes[i] = (juce::uint8) juce::jlimit (0, 127, startNotes[i] + (int) (px / 9.f)); break;
            case Cond: break;
        }
    });
    repaint();
    if (s.changed) s.changed();
}

//==============================================================================
void InfoButton::paintButton (juce::Graphics& g, bool, bool down)
{
    // The last thing in the header, and the quietest
    const auto& c = finish().c; const auto o = getLocalBounds().toFloat().getCentre(); g.setColour (c.ink.withAlpha (0.55f).interpolatedWith (c.hover, down ? 1.f : fade.value));
    g.fillRect (o.x - 1.5f, o.y - 6, 3.f, 3.f); g.fillRect (o.x - 3, o.y - 1, 4.5f, 2.f); g.fillRect (o.x - 1.f, o.y - 1, 2.5f, 7.f); g.fillRect (o.x - 3, o.y + 4.5f, 6.5f, 2.f);
}

AboutPanel::AboutPanel() { setWantsKeyboardFocus (true); setTitle ("About Tonework"); }
bool AboutPanel::keyPressed (const juce::KeyPress& k)
{
    if (k != juce::KeyPress::escapeKey) return false;
    setVisible (false); return true;
}
void AboutPanel::paint (juce::Graphics& g)
{
    const auto& f = finish(); const juce::Rectangle<int> box (kX, kY, kW, kH); f.panel (g, box.toFloat());
    auto r = box.reduced (24, 22);
    g.setColour (f.c.ink); dotText (g, "Groovedaal", (float) r.getX(), (float) r.getY(), 3.f); r.removeFromTop (40);
    f.text (g, "TONEWORK " TW_VERSION, r.removeFromTop (20), juce::Justification::centredLeft, Type::Title);
    r.removeFromTop (10); 
    f.text (g, f.credits(), r, juce::Justification::topLeft, Type::Body, 9);
}

Content::Content (ToneworkProcessor& x)
    : shared { x, -1, 0, 0, {} }, p (x), gain (shared, GAIN, true), warm (shared, WARM, true), source (shared), keys (x.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard),
      seqMode (shared, SEQ, true), len (shared, SLEN, true), rate (shared, SRATE, true), swing (shared, SWING, true), bpm (shared, BPM, true), grid (shared)
{
    const char* mn[] { "Sample", "Multi", "Kit", "Grain" };
    for (int i = 0; i < 5; ++i)
    {
        addAndMakeVisible (tabs[i]); tabs[i].setButtonText (U (i == 0 ? "Sound" : i == 1 ? "Modulation" : i == 2 ? "Effects" : i == 3 ? "Sends & arp" : "Generate")); tabs[i].onClick = [this, i] { showPage (i); };
        if (i == 4) break;
        modes[i].icon = std::array { Icon::Disc, Icon::Bars, Icon::Squares, Icon::Dots }[(size_t) i]; addAndMakeVisible (modes[i]); modes[i].setButtonText (mn[i]); modes[i].onClick = [this, i] { p.setValue (MODE, (float) i); };
        addAndMakeVisible (pages[i]); pages[i].setButtonText (juce::String (i * 16 + 1) + "-" + juce::String (i * 16 + 16)); pages[i].onClick = [this, i] { shared.page = i; shared.step = -1; updateSeqRow(); };
    }
    for (auto* c : std::initializer_list<juce::Component*> { &prev, &next, &name, &gain, &warm, &source, &keys, &play, &edit, &clearLocks, &done, &seqMode, &len, &rate, &swing, &bpm, &grid }) addAndMakeVisible (c);
    for (int i = 0; i < 6; ++i) addAndMakeVisible (fields.add (new StepField (shared, (StepField::K) i)));
    auto join = [] (Cap* b, int n) { for (int i = 0; i < n; ++i) b[i].setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < n - 1 ? juce::Button::ConnectedOnRight : 0)); };
    join (modes, 4); join (tabs, 5); join (pages, 4);
    prev.icon = Icon::Previous; prev.setTitle ("Previous preset"); next.icon = Icon::Next; next.setTitle ("Next preset"); name.menu = true; play.primary = true; fresh.setButtonText ("New idea");
    prev.onClick = [this] { const int n = (int) ToneworkProcessor::factoryPresets().size(); p.loadFactoryPreset ((juce::jmax (0, p.getPresetIndex()) + n - 1) % n); };
    next.onClick = [this] { p.loadFactoryPreset ((p.getPresetIndex() + 1) % (int) ToneworkProcessor::factoryPresets().size()); };
    name.onClick = [this] { presetMenu(); };
    addChildComponent (fresh); fresh.onClick = [this] { newIdea(); }; addChildComponent (write); write.onClick = [this] { writeOrUndo(); };
    addAndMakeVisible (info); info.onClick = [this] { showAbout (true); };
    addChildComponent (about);
    play.onClick = [this] { p.internalPlay = ! p.internalPlay; };
    edit.setButtonText ("Edit steps"); edit.onClick = [this] { grid.editMode = ! grid.editMode; if (! grid.editMode) shared.step = -1; updateSeqRow(); };
    clearLocks.setButtonText ("Clear locks"); clearLocks.onClick = [this] { if (shared.step >= 0) p.editPattern ([this] (Pattern& t) { t.steps[(size_t) shared.step].numLocks = 0; }); updateSeqRow(); };
    done.setButtonText ("Done"); done.onClick = [this] { shared.step = -1; grid.editMode = false; updateSeqRow(); };
    shared.changed = [this] { updateSeqRow(); };
    keys.setAvailableRange (24, 108); keys.setLowestVisibleKey (24); keys.setScrollButtonsVisible (false); keys.setOctaveForMiddleC (3);
    // Keys draws itself on the bare chassis
    for (int id : { juce::MidiKeyboardComponent::whiteNoteColourId, juce::MidiKeyboardComponent::blackNoteColourId, juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::MidiKeyboardComponent::shadowColourId,
                    juce::MidiKeyboardComponent::keyDownOverlayColourId, juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId }) keys.setColour (id, juce::Colours::transparentBlack);
    keys.setBlackNoteLengthProportion (0.6f); keys.setBlackNoteWidthProportion (0.6f); keys.setOpaque (false);
    setSize (W, H); showPage (0); updateSeqRow(); timerCallback(); startTimerHz (30);
}
Content::~Content() { stopTimer(); }

void Content::showAbout (bool on)
{
    about.setVisible (on);
    if (on) { about.toFront (false); about.grabKeyboardFocus(); }
}

void Content::resized()
{
    // Header, display, keys, pages, controls, playing surface. Caps are 44 high; the extra is their shadow.
    constexpr int m = 16, ch = kCap + kShade; auto r = getLocalBounds(); about.setBounds (r);
    auto top = r.removeFromTop (kHeader).withTrimmedTop (10).withHeight (ch); top.removeFromLeft (kHeader + 16 + kName + 14);
    prev.setBounds (top.removeFromLeft (46)); name.setBounds (top.removeFromLeft (226)); next.setBounds (top.removeFromLeft (46)); top.removeFromLeft (6);
    for (auto& b : modes) b.setBounds (top.removeFromLeft (&b == &modes[0] || &b == &modes[3] ? 108 : &b == &modes[2] ? 88 : 100));
    top.removeFromRight (8); info.setBounds (top.removeFromRight (32).withHeight (kCap)); top.removeFromRight (4); meterArea = top.removeFromRight (14).withHeight (kCap); top.removeFromRight (10);
    play.setBounds (top.removeFromRight (110).translated (0, -4).withHeight (kCap + 8 + kShade));
    r.reduce (m, 0); r.removeFromTop (10); source.setBounds (r.removeFromTop (214)); r.removeFromTop (8);
    keys.setBounds (r.removeFromTop (58)); keys.setKeyWidth ((float) keys.getWidth() / 50.f); r.removeFromTop (8);
    r = r.expanded (kSide, 0);
    auto tr = r.removeFromTop (ch + 4).withHeight (ch); gain.setBounds (tr.removeFromRight (136)); warm.setBounds (tr.removeFromRight (136)); gain.aside = warm.aside = true;
    for (auto& t : tabs) t.setBounds (tr.removeFromLeft (113));
    messageArea = tr.withTrimmedLeft (14).withTrimmedRight (6).withHeight (kCap);
    r.removeFromBottom (m - kShade); grid.setBounds (r.removeFromBottom (80 + 3 + kShade));
    seqArea = r.removeFromBottom (18 + 40 + kShade + 4).withTrimmedBottom (4).translated (0, 2); pageArea = r.reduced (kSide, 0).withTrimmedBottom (4);
    auto a = seqArea; const auto caps = [] (juce::Rectangle<int> q) { return q.withTrimmedTop (18); };
    for (auto* c : { &seqMode, &len, &rate, &swing, &bpm }) c->setBounds (a.removeFromLeft (c == &seqMode ? 124 : 100));
    edit.setBounds (caps (a.removeFromRight (124))); a.removeFromRight (12);
    for (int i = 3; i >= 0; --i) pages[i].setBounds (caps (a.removeFromRight (74)));
    auto b = seqArea; done.setBounds (caps (b.removeFromRight (90))); b.removeFromRight (4); clearLocks.setBounds (caps (b.removeFromRight (140))); b.removeFromLeft (116);
    for (auto* q : fields) q->setBounds (b.removeFromLeft (124));
    layoutPage();
}

void Content::showPage (int i) { page = i; rebuild(); }
void Content::rebuild()
{
    const int m = (int) p.value (MODE); lastMode = m; lastPad = shared.pad; groups.clear();
    if (page == 0)
    {
        if (m == ModeKit) { Group g { "Pad " + juce::String (shared.pad + 1), 5, {} }; for (int i = 0; i < kNumPad; ++i) g.params.push_back (padParam (shared.pad, i)); groups.push_back (g); }
        else if (m == ModeGrain) groups.push_back ({ "Grain", 6, { GPOS, GSCAN, GSIZE, GDENS, GSPRAY, GSHAPE, GPITCH, GWIDTH, GREV, TUNE, DRIVE, DRVPOS } });
        else if (m == ModeMulti) groups.push_back ({ "Multi", 6, { TUNE, FINE, START, LOOP, REV, DRIVE, DRVPOS } });
        else groups.push_back ({ "Sample", 6, { TUNE, FINE, START, END, REV, DRIVE, LOOP, LSTART, XFADE, GLIDE, BEND, DRVPOS } });
        groups.push_back ({ "Filter", 5, { CUT, RES, MORPH, BASE, SLOPE, FENV, FA, FD, FS, FR } });
        if (m == ModeKit) groups.push_back ({ "Output", 5, { LEVEL, PAN, VELA, DRIFT, TUNE, FINE, DRIVE, DRVPOS } });
        else groups.push_back ({ "Amp", 5, { AA, AD, AS, AR, LEVEL, PAN, VELA, POLY, m == ModeSingle ? (int) VELF : (int) GLIDE, DRIFT } });
    }
    else if (page == 1)
        groups = { { "LFO 1", 4, { L1WAVE, L1RATE, L1DEP, L1DEST, L1SYNC, L1TRIG, L1PH, L1FADE } }, { "LFO 2", 4, { L2WAVE, L2RATE, L2DEP, L2DEST, L2SYNC, L2TRIG, L2PH, L2FADE } },
                   { "Envelope", 3, { MA, MD, MS, MR, MDEP, MDEST } }, { U ("Expression"), 4, { WDEST, WDEP, PDEST, PDEP, KEYT, VELF, BEND } } };
    else if (page == 2)
        groups = { { "Insert 1", 3, { F1T, F1A, F1B, F1M, F1C, F1D } }, { "Insert 2", 3, { F2T, F2A, F2B, F2M, F2C, F2D } },
                   { "Effects LFO 1", 3, { X1WAVE, X1RATE, X1DEP, X1SYNC, X1DEST } }, { "Effects LFO 2", 3, { X2WAVE, X2RATE, X2DEP, X2SYNC, X2DEST } } };
    else if (page == 3)
        groups = { { U ("Sends"), 2, { SCHO, SDLY, SREV } }, { "Chorus", 1, { CRATE, CDEPTH } }, { "Delay", 3, { DTIME, DFB, DTONE, DPING, DREV } }, { "Reverb", 2, { RSIZE, RDAMP, RPRE } }, { "Arpeggiator", 2, { ARP, ARATE, ARANGE, AGATE } } };
    else
        groups = { { "Generator", 4, { GEN, GNDEN, GNCHG, GNSEED } }, { "Scale", 3, { GNROOT, GNSCALE, GNRANGE } }, { "Pattern", 3, {} } };
    fresh.setVisible (page == 4); write.setVisible (page == 4);
    controls.clear();
    for (auto& g : groups) for (int id : g.params) { controls.push_back (std::make_unique<Control> (shared, id)); addAndMakeVisible (*controls.back()); }
    for (int i = 0; i < 5; ++i) tabs[i].setToggleState (i == page, juce::dontSendNotification);
    for (int i = 0; i < 4; ++i) { modes[i].setToggleState (i == m, juce::dontSendNotification); }
    layoutPage(); repaint();
}
void Content::layoutPage()
{
    frames.clear(); if (groups.empty() || pageArea.isEmpty()) return;
    int cols = 0; for (auto& g : groups) cols += g.cols;
    const float cw = (float) (pageArea.getWidth() - kGap * ((int) groups.size() - 1)) / (float) cols; float x = (float) pageArea.getX(); size_t k = 0; constexpr int head = 34; const int rh = (pageArea.getHeight() - head) / 2;
    for (auto& g : groups)
    {
        const float w = cw * (float) g.cols, iw = (w - 10) / (float) g.cols; frames.push_back (juce::Rectangle<float> (x, (float) pageArea.getY(), w, (float) pageArea.getHeight()).toNearestInt());
        for (size_t i = 0; i < g.params.size(); ++i)
            controls[k++]->setBounds ((int) (x + 5 + iw * (float) ((int) i % g.cols)), pageArea.getY() + head + rh * ((int) i / g.cols), (int) iw, juce::jmin (rh, 100));
        x += w + kGap;
    }
    if (page == 4) { auto f = frames[2].withTrimmedTop (head + 4).reduced (12, 0).withHeight (kCap + kShade); fresh.setBounds (f.removeFromLeft (f.getWidth() / 2 - 2)); write.setBounds (f.withTrimmedLeft (4)); }
}
void Content::newIdea()
{
    if ((int) p.value (GEN) == GenOff) p.setValue (GEN, (float) GenAll);
    if ((int) p.value (SEQ) == 0) p.setValue (SEQ, 1);
    const int old = (int) p.value (GNSEED); p.setValue (GNSEED, (float) (1 + (old + 6 + juce::Random::getSystemRandom().nextInt (980)) % 999));
}
void Content::writeOrUndo()
{
    if ((int) p.value (GEN) != GenOff) { p.writeGenerated(); toast = "Written to the pattern. Every step is yours to edit."; toastTicks = 150; repaint(); }
    else p.undoWrite();
}
void Content::updateSeqRow()
{
    const bool st = shared.step >= 0;
    for (auto* c : std::initializer_list<juce::Component*> { &seqMode, &len, &rate, &swing, &bpm, &edit }) c->setVisible (! st);
    for (auto& b : pages) b.setVisible (! st);
    for (auto* f : fields) { f->setVisible (st); f->repaint(); }
    clearLocks.setVisible (st); done.setVisible (st);
    edit.setToggleState (grid.editMode, juce::dontSendNotification);
    for (int i = 0; i < 4; ++i) pages[i].setToggleState (i == shared.page, juce::dontSendNotification);
    if (lastPad != shared.pad && page == 0 && (int) p.value (MODE) == ModeKit) rebuild();
    for (auto& c : controls) c->refresh();
    grid.repaint(); repaint (seqArea.expanded (4)); repaint (pageArea); repaint (messageArea);
}

static juce::String generatorHelp (int mode, bool kit)
{
    switch (mode)
    {
        case GenNotes: return kit ? "Keeps your rhythm and moves it to other pads. With an empty pattern it makes the rhythm too." : "Keeps your rhythm and writes the melody, in the scale. With an empty pattern it makes the rhythm too.";
        case GenBeats: return kit ? "Plays the eight pads, each one in its usual places of the bar." : "Writes the rhythm and keeps your notes.";
        case GenSteps: return "Keeps your pattern and varies accents, repeats, lengths, timing, cutoff, pan and delay.";
        case GenAll: return "Rhythm, notes and variations at once.";
        default: return "Choose what to generate, or press New idea to do it all.";
    }
}

void Content::paint (juce::Graphics& g)
{
    const auto& f = finish(); const auto& c = f.c;
    f.chassis (g, getLocalBounds());
    g.setColour (c.line); g.fillRect (0, kHeader - 1, getWidth(), 1);
    // Mark: a square within a square
    g.setColour (c.signal); g.fillRect (0, 0, kHeader, kHeader); g.setColour (c.onSignal); g.fillRect (kHeader / 4, kHeader / 4, kHeader / 2, kHeader / 2);
    g.setColour (c.signal); f.text (g, "TONEWORK", { kHeader + 16, 0, kName, kHeader }, juce::Justification::centredLeft, Type::Name);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 9; ++i)
        {
            const float level = 1.f + juce::Decibels::gainToDecibels (meter[ch], -48.f) / 48.f; const bool on = level * 9.f > (float) i + 0.3f;
            g.setColour (on ? (i == 8 ? c.ink : c.signal) : c.tick); g.fillRect (meterArea.getX() + ch * 8, meterArea.getBottom() - 5 * i - 3, 6, 3);
        }
    for (size_t i = 0; i < frames.size(); ++i)
    {
        const auto title = groups[i].title.toUpperCase(); f.section (g, frames[i], f.width (title, Type::Title));
        g.setColour (c.ink); f.text (g, title, frames[i].reduced (14, 8).withHeight (20), juce::Justification::centredLeft, Type::Title);
    }
    if (page == 4 && frames.size() > 2)
    {
        g.setColour (c.ink); f.text (g, generatorHelp ((int) p.value (GEN), (int) p.value (MODE) == ModeKit) + "\n\nChange sets how many steps are new on each pass: at 0 % the pattern stays, at 100 % it never repeats.\n\nThe same seed always plays the same.",
                                          frames[2].withTrimmedTop (96).reduced (16, 0).withTrimmedBottom (8), juce::Justification::topLeft, Type::Body, 9);
    }
    if (shared.step >= 0) { g.setColour (c.signal); f.text (g, "STEP " + juce::String (shared.step + 1), { seqArea.getX() + 4, seqArea.getY() + 18, 110, 40 }, juce::Justification::centredLeft, Type::Title); }
    const auto msg = toastTicks > 0 ? toast : shared.step >= 0 ? juce::String ((int) p.value (MODE) == ModeKit ? "Move a control to lock it on this step." : "Move a control to lock it on this step. Play a key to change the note.") : juce::String();
    if (msg.isNotEmpty()) { g.setColour (c.signal); f.text (g, msg, messageArea, juce::Justification::centredLeft, Type::Small, 2); }
    else
    {
        // The free space beside the page buttons: a crescendo, which swells while the sequencer runs
        const auto r = messageArea.toFloat().withTrimmedLeft (16).withTrimmedRight (6); const float t = (float) (swell % 6283) * 0.33f;
        f.print (g, strip, r, {}, c.signal, swell, [r, t] (float x, float y)
        {
            const float u = (x - r.getX()) / r.getWidth(), d = std::abs (y - r.getCentreY()) / (r.getHeight() / 2), e = juce::jlimit (0.f, 1.f, (u - d) * r.getHeight() / 10 + 0.3f);
            return u <= 0 || u > 1 || d > 1 ? 0.f : e * e * (3 - 2 * e) * juce::jlimit (0.f, 0.95f, (0.1f + 0.72f * u) * (1.f - 0.55f * (d / u) * (d / u)) * (t > 0 ? 1.f + 0.3f * std::sin (u * 16 - t) : 1.f));
        });
    }
}

juce::Array<juce::Rectangle<int>> Content::lit() const
{
    juce::Array<juce::Rectangle<int>> out;
    auto add = [&] (const Cap& b) { if (b.isVisible() && b.isEnabled() && b.getToggleState()) out.add (b.face() + b.getPosition()); };
    for (auto& b : modes) add (b);
    for (auto& b : tabs) add (b);
    for (auto& b : pages) add (b);
    add (play); add (edit); grid.lit (out);
    for (auto& k : controls) if (const auto b = k->lit(); ! b.isEmpty()) out.add (b + k->getPosition());
    return out;
}
void Content::paintOverChildren (juce::Graphics& g)
{
    if (about.isVisible()) return;
    const auto& f = finish(); if (edges.size() > 200) edges.clear();
    for (const auto& r : lit()) f.bleed (g, edges[((juce::int64) r.getX() << 36) | ((juce::int64) r.getY() << 24) | (r.getWidth() << 12) | r.getHeight()], r.toFloat(), {}, f.c.signal);
}

void Content::timerCallback()
{
    if ((int) p.value (MODE) != lastMode) { shared.step = -1; rebuild(); updateSeqRow(); }
    if (lastPad != shared.pad && (int) p.value (MODE) == ModeKit && page == 0) rebuild();
    for (auto& c : controls) c->refresh();
    bool grd = false; for (auto* c : { &gain, &warm, &seqMode, &len, &rate, &swing, &bpm }) grd |= c->refresh();
    source.tick();
    const int cur = p.engine.seq.currentStep; if (cur != grid.lastPlay || grd) { grid.lastPlay = cur; grid.repaint(); }
    int gen = p.canUndoWrite() ? 1 : 0; for (int id : { GEN, GNDEN, GNCHG, GNSEED, GNROOT, GNSCALE, GNRANGE, MODE }) gen = gen * 31 + juce::roundToInt (p.value (id) * 1000);
    if (gen != lastGen)
    {
        const bool on = (int) p.value (GEN) != GenOff; lastGen = gen; grid.repaint(); if (page == 4) repaint (pageArea);
        write.setButtonText (! on && p.canUndoWrite() ? "Undo" : "Write to pattern"); write.setEnabled (on || p.canUndoWrite());
    }
    if (const auto now = p.getPresetName(); now != lastName) { lastName = now; name.setButtonText (lastName); shared.step = -1; updateSeqRow(); }
    const bool pl = p.internalPlay; play.setToggleState (pl, juce::dontSendNotification); play.setButtonText (pl ? "Stop" : "Play"); play.icon = pl ? Icon::Stop : Icon::Play;
    for (int c = 0; c < 2; ++c) meter[c] = juce::jmax (p.engine.peak[c].load(), meter[c] * 0.85f);
    repaint (meterArea.expanded (2));
    if (auto m = p.takeMessage(); m.isNotEmpty()) { toast = m; toastTicks = 150; repaint(); }
    if (toastTicks > 0 && --toastTicks == 0) repaint();
    if (const int wave = grid.lastPlay < 0 ? 0 : 1 + (int) (juce::Time::getMillisecondCounter() / 66) % 6282; wave != swell) { swell = wave; repaint (messageArea); }
    // The dots around a lit control fall outside its own area
    if (const auto now = lit(); now != glow) { for (auto& r : glow) if (! now.contains (r)) repaint (r.expanded (8)); for (auto& r : now) if (! glow.contains (r)) repaint (r.expanded (8)); glow = now; }

    // With a step selected, the keys you play become its notes
    const auto rd = p.noteFifo.read (p.noteFifo.getNumReady());
    bool ch = false;
    rd.forEach ([&] (int i)
    {
        const int v = p.noteData[(size_t) i];
        if (v < 0) { heldNotes = juce::jmax (0, heldNotes - 1); return; }
        if (shared.step >= 0 && (int) p.value (MODE) != ModeKit)
            p.editPattern ([&] (Pattern& t) { auto& st = t.steps[(size_t) shared.step]; if (heldNotes == 0) st.numNotes = 0; st.add (v - 1); });
        ++heldNotes; ch = true;
    });
    if (ch && shared.step >= 0) updateSeqRow();
}

void Content::presetMenu()
{
    juce::PopupMenu m, user; const auto& f = ToneworkProcessor::factoryPresets(); m.addSectionHeader (U ("Factory"));
    for (int i = 0; i < (int) f.size(); ++i) m.addItem (i + 1, U (f[(size_t) i].name), true, i == p.getPresetIndex());
    auto files = p.presetFolder().findChildFiles (juce::File::findFiles, false, "*.tonework"); files.sort();
    m.addSeparator(); m.addSectionHeader ("Your presets");
    for (int i = 0; i < files.size(); ++i) m.addItem (1000 + i, files[i].getFileNameWithoutExtension());
    m.addItem (900, "Save as..."); m.addItem (901, "Start from scratch");
    juce::Component::SafePointer<Content> self (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (name).withStandardItemHeight (30), [self, files] (int r)
    {
        if (self == nullptr || r == 0) return;
        auto& q = self->p;
        if (r == 900) self->askName();
        else if (r == 901) { q.initPatch(); q.setPresetInfo ("Init", -1); }
        else if (r >= 1000) { if (! q.loadPreset (files[r - 1000])) { self->toast = "Couldn't open that preset"; self->toastTicks = 150; self->repaint(); } }
        else q.loadFactoryPreset (r - 1);
    });
}
void Content::askName()
{
    dialog = std::make_unique<juce::AlertWindow> ("Save preset", "Give it a name", juce::MessageBoxIconType::NoIcon, this);
    dialog->addTextEditor ("n", p.getPresetName()); dialog->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey)); dialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    dialog->setLookAndFeel (&getLookAndFeel());
    juce::Component::SafePointer<Content> self (this);
    dialog->enterModalState (true, juce::ModalCallbackFunction::create ([self] (int r)
    {
        if (self == nullptr) return;
        if (r == 1) { const bool ok = self->p.savePreset (self->dialog->getTextEditorContents ("n")); self->toast = ok ? "Preset saved" : "Couldn't save the preset"; self->toastTicks = 120; self->repaint(); }
        self->dialog->setLookAndFeel (nullptr); self->dialog->setVisible (false);
        juce::MessageManager::callAsync ([self] { if (self != nullptr) self->dialog.reset(); });
    }));
}
}

//==============================================================================
ToneworkEditor::ToneworkEditor (ToneworkProcessor& p) : AudioProcessorEditor (p), content (p)
{
    setLookAndFeel (&look); addAndMakeVisible (content);
    setResizable (true, ! juce::JUCEApplicationBase::isStandaloneApp());
    setResizeLimits (605, 417, 2420, 1668);
   #if ! JUCE_IOS
    getConstrainer()->setFixedAspectRatio ((double) ui::Content::W / ui::Content::H);
   #endif
    setSize (ui::Content::W, ui::Content::H);
}
void ToneworkEditor::resized()
{
    const float s = juce::jmin ((float) getWidth() / ui::Content::W, (float) getHeight() / ui::Content::H);
    content.setTransform (juce::AffineTransform::scale (s).translated (((float) getWidth() - ui::Content::W * s) / 2, ((float) getHeight() - ui::Content::H * s) / 2));
}
