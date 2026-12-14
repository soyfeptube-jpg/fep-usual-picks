#include "FupEditor.h"
#include "FupBinary.h"

namespace fup
{
// ===========================================================================
// ui helpers
// ===========================================================================
namespace ui
{
    struct Faces
    {
        juce::Typeface::Ptr logo  = juce::Typeface::createSystemTypefaceFor (FupBinary::ArchivoExtraBold_ttf, FupBinary::ArchivoExtraBold_ttfSize);
        juce::Typeface::Ptr label = juce::Typeface::createSystemTypefaceFor (FupBinary::ArchivoSemiBold_ttf,  FupBinary::ArchivoSemiBold_ttfSize);
        juce::Typeface::Ptr mono  = juce::Typeface::createSystemTypefaceFor (FupBinary::JetBrainsMonoBold_ttf, FupBinary::JetBrainsMonoBold_ttfSize);
    };

    juce::Font font (Face f, float size, float kerning)
    {
        static juce::SharedResourcePointer<Faces> faces;
        auto& tf = f == Face::Logo ? faces->logo : f == Face::Label ? faces->label : faces->mono;
        return juce::Font (juce::FontOptions (tf).withHeight (size).withKerningFactor (kerning));
    }

    juce::String formatValue (const ParamDef& d, float v)
    {
        if (d.kind == Kind::Bool)   return v > 0.5f ? "ON" : "OFF";
        if (d.kind == Kind::Choice) return d.choiceList()[juce::jlimit (0, d.choiceList().size() - 1, juce::roundToInt (v))];
        const auto& u = d.unit;
        if (u == "%")  return juce::String (juce::roundToInt (v * 100.f)) + "%";
        if (u == "Hz") return v >= 1000.f ? juce::String (v / 1000.f, v >= 10000.f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
        if (u == "dB") { const float r = std::round (v * 10.f) / 10.f; return (r > 0.f ? "+" : "") + juce::String (r, 1) + " dB"; }
        if (u == "ms") return v >= 1000.f ? juce::String (v / 1000.f, 2) + " s" : juce::String (juce::roundToInt (v)) + " ms";
        if (u == "s")  return juce::String (v, v < 10.f ? 2 : 1) + " s";
        if (u == "st") { const float r = std::round (v * 10.f) / 10.f; return (r > 0.f ? "+" : "") + juce::String (r, std::abs (r - std::round (r)) < 0.05f ? 0 : 1) + " st"; }
        if (u == "ct") { const int r = juce::roundToInt (v); return (r > 0 ? "+" : "") + juce::String (r) + " ct"; }
        if (u == "x")  return juce::String (v, 2) + "x";
        if (u == "Hz.") return juce::String (v, 2) + " Hz";
        if (d.step >= 1.f) return juce::String (juce::roundToInt (v));
        return juce::String (v, 2);
    }

    void drawScreen (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour accent, float radius)
    {
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (r.translated (0.f, 2.f), radius);
        g.setColour (juce::Colour (0xff030405));
        g.fillRoundedRectangle (r, radius);
        auto in = r.reduced (3.f);
        g.setGradientFill (juce::ColourGradient (accent.withMultipliedSaturation (0.6f).withBrightness (0.13f), in.getCentreX(), in.getY(),
                                                 glass, in.getCentreX(), in.getBottom(), false));
        g.fillRoundedRectangle (in, radius - 2.f);
        g.setColour (accent.withAlpha (0.22f));
        g.drawRoundedRectangle (in, radius - 2.f, 1.f);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.drawLine (in.getX() + radius, in.getY() + 1.5f, in.getRight() - radius, in.getY() + 1.5f, 1.f);
    }

    void shadowText (juce::Graphics& g, const juce::String& t, juce::Rectangle<int> r, juce::Justification j, juce::Colour c, float sa)
    {
        g.setColour (juce::Colours::black.withAlpha (sa));
        g.drawText (t, r.translated (0, 1), j, false);
        g.setColour (c);
        g.drawText (t, r, j, false);
    }
}

// ===========================================================================
// LookAndFeel
// ===========================================================================
LookAndFeel::LookAndFeel (juce::Colour a) : accent (a)
{
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff111318));
    setColour (juce::PopupMenu::textColourId, ui::cream);
    setColour (juce::PopupMenu::headerTextColourId, accent);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour (juce::PopupMenu::highlightedTextColourId, ui::ink);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff111318));
    setColour (juce::TooltipWindow::textColourId, ui::cream);
    setColour (juce::TooltipWindow::outlineColourId, accent.withAlpha (0.6f));
}

void LookAndFeel::drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name)
{
    g.setFont (ui::font (ui::Face::Mono, 12.f, 0.08f));
    g.setColour (accent);
    g.drawFittedText (name, area.reduced (12, 0), juce::Justification::bottomLeft, 1);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const auto c = b.getCentre();
    const float dia = juce::jmin (b.getWidth(), b.getHeight());
    const float ring = dia * 0.5f - 2.f;
    const float R = ring - juce::jmax (6.f, dia * 0.085f);
    const float ang = a0 + pos * (a1 - a0);
    const double originVal = (double) s.getProperties().getWithDefault ("origin", s.getMinimum());
    const float originPos = (float) s.valueToProportionOfLength (originVal);

    // track + value arc
    const float th = juce::jmax (2.5f, dia * 0.04f);
    juce::Path track;
    track.addCentredArc (c.x, c.y, ring - th, ring - th, 0.f, a0, a1, true);
    g.setColour (juce::Colours::black.withAlpha (0.38f));
    g.strokePath (track, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float from = a0 + originPos * (a1 - a0);
    if (std::abs (ang - from) > 0.01f)
    {
        juce::Path val;
        val.addCentredArc (c.x, c.y, ring - th, ring - th, 0.f, juce::jmin (from, ang), juce::jmax (from, ang), true);
        g.setColour (accent.withAlpha (0.25f));
        g.strokePath (val, juce::PathStrokeType (th + 3.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accent);
        g.strokePath (val, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // knob shadow + body
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (c.x - R, c.y - R + 3.f, R * 2.f, R * 2.f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3c43), c.x, c.y - R,
                                             juce::Colour (0xff101114), c.x, c.y + R, false));
    g.fillEllipse (c.x - R, c.y - R, R * 2.f, R * 2.f);
    const float cap = R * 0.84f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2c31), c.x - cap * 0.5f, c.y - cap,
                                             juce::Colour (0xff15161a), c.x + cap * 0.5f, c.y + cap, false));
    g.fillEllipse (c.x - cap, c.y - cap, cap * 2.f, cap * 2.f);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawEllipse (c.x - R + 0.5f, c.y - R + 0.5f, R * 2.f - 1.f, R * 2.f - 1.f, 1.f);

    // pointer
    auto pt = [&] (float r) { return juce::Point<float> (c.x + std::sin (ang) * r, c.y - std::cos (ang) * r); };
    g.setColour (ui::cream);
    g.drawLine (juce::Line<float> (pt (cap * 0.30f), pt (cap * 0.92f)), juce::jmax (2.2f, dia * 0.032f));
    if (s.isMouseOverOrDragging())
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillEllipse (c.x - R, c.y - R, R * 2.f, R * 2.f);
    }
}

void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool down)
{
    const auto kind = b.getProperties()["kind"].toString();
    const bool on = b.getToggleState();
    const auto r = b.getLocalBounds().toFloat();

    if (kind == "foot")
    {
        const bool inverted = (bool) b.getProperties()["inverted"];
        const bool led = inverted ? ! on : on;
        const juce::Colour lc (static_cast<juce::uint32> ((juce::int64) b.getProperties()["led"]));
        const float cx = r.getCentreX();
        const float ly = r.getY() + 10.f;
        if (led)
        {
            g.setColour (lc.withAlpha (0.25f)); g.fillEllipse (cx - 13.f, ly - 13.f, 26.f, 26.f);
            g.setColour (lc.withAlpha (0.35f)); g.fillEllipse (cx - 9.f, ly - 9.f, 18.f, 18.f);
        }
        g.setColour (led ? lc.brighter (0.4f) : lc.withMultipliedBrightness (0.22f));
        g.fillEllipse (cx - 5.5f, ly - 5.5f, 11.f, 11.f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawEllipse (cx - 5.5f, ly - 5.5f, 11.f, 11.f, 1.2f);

        const float sy = r.getY() + 56.f, rr = 30.f;
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (cx - rr, sy - rr + 4.f, rr * 2.f, rr * 2.f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd9dade), cx, sy - rr, juce::Colour (0xff5a5c62), cx, sy + rr, false));
        g.fillEllipse (cx - rr, sy - rr, rr * 2.f, rr * 2.f);
        const float off = down ? 1.5f : 0.f, ir = 21.f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff76787e), cx, sy - ir + off, juce::Colour (0xffe8e9ec), cx, sy + ir + off, false));
        g.fillEllipse (cx - ir, sy - ir + off, ir * 2.f, ir * 2.f);
        for (int i = 1; i < 5; ++i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.05f));
            const float q = ir - (float) i * 4.f;
            g.drawEllipse (cx - q, sy - q + off, q * 2.f, q * 2.f, 0.8f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawEllipse (cx - rr, sy - rr, rr * 2.f, rr * 2.f, 1.2f);
        if (highlighted) { g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillEllipse (cx - rr, sy - rr, rr * 2.f, rr * 2.f); }

        g.setFont (ui::font (ui::Face::Label, 13.f, 0.12f));
        ui::shadowText (g, b.getButtonText(), b.getLocalBounds().withTop ((int) (sy + rr + 8.f)).withHeight (18), juce::Justification::centredTop);
        return;
    }

    // "mini" pill switch
    const float cy = r.getCentreY();
    const juce::Rectangle<float> trk (r.getX() + 2.f, cy - 11.f, 44.f, 22.f);
    g.setColour (juce::Colour (0xff06070a));
    g.fillRoundedRectangle (trk, 11.f);
    g.setColour (on ? accent : juce::Colours::white.withAlpha (0.18f));
    g.drawRoundedRectangle (trk, 11.f, 1.4f);
    const float kx = on ? trk.getRight() - 19.f : trk.getX() + 3.f;
    if (on) { g.setColour (accent.withAlpha (0.3f)); g.fillEllipse (kx - 3.f, cy - 11.f, 22.f, 22.f); }
    g.setColour (on ? accent : juce::Colour (0xff9a9ca3));
    g.fillEllipse (kx, cy - 8.f, 16.f, 16.f);
    g.setFont (ui::font (ui::Face::Label, 13.f, 0.12f));
    ui::shadowText (g, b.getButtonText(), b.getLocalBounds().withTrimmedLeft (56), juce::Justification::centredLeft,
                    highlighted ? juce::Colours::white : ui::cream);
}

void LookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool drag)
{
    g.setColour (accent.withAlpha (over || drag ? 0.8f : 0.3f));
    for (float k = 0.3f; k < 1.f; k += 0.3f)
        g.drawLine ((float) w * k, (float) h - 2.f, (float) w - 2.f, (float) h * k, 1.4f);
}

void PillButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.f);
    const bool on = lit || getToggleState();
    g.setColour (on ? acc : juce::Colours::white.withAlpha (down ? 0.22f : over ? 0.14f : 0.08f));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (on ? acc.brighter (0.3f) : acc.withAlpha (isEnabled() ? 0.55f : 0.2f));
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.f);
    g.setFont (ui::font (ui::Face::Mono, 11.f, 0.06f));
    g.setColour (on ? ui::ink : isEnabled() ? ui::cream : ui::cream.withAlpha (0.35f));
    g.drawFittedText (getButtonText(), getLocalBounds().reduced (8, 0), juce::Justification::centred, 1, 0.7f);
}

void ChevronButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (6.f, 8.f);
    juce::Path p;
    if (isRight) { p.startNewSubPath (r.getX(), r.getY()); p.lineTo (r.getRight(), r.getCentreY()); p.lineTo (r.getX(), r.getBottom()); }
    else         { p.startNewSubPath (r.getRight(), r.getY()); p.lineTo (r.getX(), r.getCentreY()); p.lineTo (r.getRight(), r.getBottom()); }
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.strokePath (p, juce::PathStrokeType (3.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation (0.f, 1.f));
    g.setColour (down ? col : over ? juce::Colours::white : ui::cream);
    g.strokePath (p, juce::PathStrokeType (3.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// ===========================================================================
// KnobUnit
// ===========================================================================
KnobUnit::KnobUnit (Processor& p, int i, bool sm) : index (i), small (sm), proc (p)
{
    const auto& d = proc.info.params[(size_t) i];
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.22f, juce::MathConstants<float>::pi * 2.78f, true);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (240);
    slider.setTooltip (d.tip);
    slider.getProperties().set ("origin", d.mn < 0.f && d.mx > 0.f ? 0.0 : (d.unit == "x" && d.mn < 1.f && d.mx > 1.f) ? 1.0 : (double) d.mn);
    addAndMakeVisible (slider);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, d.id, slider);
    slider.setDoubleClickReturnValue (true, d.def);
    slider.onValueChange = [this] { repaint(); };
}

void KnobUnit::resized()
{
    const int lab = small ? 16 : 18, val = small ? 15 : 17;
    auto r = getLocalBounds();
    r.removeFromTop (lab + 2);
    r.removeFromBottom (val + 2);
    const int d = juce::jmin (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (d, d));
}

void KnobUnit::paint (juce::Graphics& g)
{
    const auto& d = proc.info.params[(size_t) index];
    const int lab = small ? 16 : 18, val = small ? 15 : 17;
    auto r = getLocalBounds();
    g.setFont (ui::font (ui::Face::Label, small ? 12.f : 13.5f, 0.1f));
    ui::shadowText (g, juce::String (d.name).toUpperCase(), r.removeFromTop (lab), juce::Justification::centred);
    g.setFont (ui::font (ui::Face::Mono, small ? 11.f : 12.f));
    const juce::Colour acc (proc.info.palette.accent);
    ui::shadowText (g, ui::formatValue (d, (float) slider.getValue()), r.removeFromBottom (val), juce::Justification::centred,
                    acc.brighter (0.25f), 0.7f);
}

// ===========================================================================
// Selector
// ===========================================================================
Selector::Selector (Processor& p, int i)
    : index (i), proc (p), def (p.info.params[(size_t) i]),
      att (*p.apvts.getParameter (def.id), [this] (float v) { value = v; repaint(); }, nullptr)
{
    setTooltip (def.tip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    att.sendInitialUpdate();
}

void Selector::step (int d)
{
    const int n = def.kind == Kind::Bool ? 2 : def.choiceList().size();
    int v = juce::roundToInt (value) + d;
    v = (v % n + n) % n;
    att.setValueAsCompleteGesture ((float) v);
}

void Selector::mouseDown (const juce::MouseEvent& e)
{
    if (def.kind == Kind::Bool) { step (1); return; }
    const int w = getWidth();
    if (e.x < 34) { step (-1); return; }
    if (e.x > w - 34) { step (1); return; }
    juce::PopupMenu m;
    const auto list = def.choiceList();
    for (int k = 0; k < list.size(); ++k) m.addItem (k + 1, list[k], true, k == juce::roundToInt (value));
    juce::Component::SafePointer<Selector> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (w),
                     [safe] (int res) { if (safe != nullptr && res > 0) safe->att.setValueAsCompleteGesture ((float) (res - 1)); });
}

void Selector::paint (juce::Graphics& g)
{
    const juce::Colour acc (proc.info.palette.accent);
    auto r = getLocalBounds();
    g.setFont (ui::font (ui::Face::Label, 12.5f, 0.1f));
    ui::shadowText (g, juce::String (def.name).toUpperCase(), r.removeFromTop (18), juce::Justification::centred);
    r.removeFromTop (3);
    const auto pill = r.toFloat().reduced (1.f);
    ui::drawScreen (g, pill, acc, pill.getHeight() * 0.5f);
    const juce::String txt = ui::formatValue (def, value);
    g.setFont (ui::font (ui::Face::Mono, 14.f, 0.04f));
    const bool lit = def.kind != Kind::Bool || value > 0.5f;
    g.setColour (lit ? acc : ui::cream.withAlpha (0.45f));
    g.drawFittedText (txt.toUpperCase(), pill.toNearestInt().reduced (30, 0), juce::Justification::centred, 1, 0.7f);
    if (def.kind != Kind::Bool)
    {
        g.setColour (ui::cream.withAlpha (0.7f));
        g.setFont (ui::font (ui::Face::Mono, 14.f));
        g.drawText (juce::String::fromUTF8 ("\xe2\x80\xb9"), pill.toNearestInt().withWidth (28), juce::Justification::centred);
        g.drawText (juce::String::fromUTF8 ("\xe2\x80\xba"), pill.toNearestInt().removeFromRight (28), juce::Justification::centred);
    }
    else
    {
        g.setColour (lit ? acc : juce::Colours::white.withAlpha (0.15f));
        g.fillEllipse (pill.getX() + 12.f, pill.getCentreY() - 4.f, 8.f, 8.f);
    }
}

// ===========================================================================
// Lcd
// ===========================================================================
Lcd::Lcd (Processor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip ("Click to pick a preset"); }

void Lcd::update (float lv, int t, const juce::String& v)
{
    const int prg = proc.getCurrentProgram();
    const bool ed = proc.isEditedFromPreset();
    if (prg != program || ed != edited || t != touched || v != value || std::abs (lv - level) > 0.003f)
    {
        program = prg; edited = ed; touched = t; value = v; level = lv; repaint();
    }
}

void Lcd::paint (juce::Graphics& g)
{
    const juce::Colour acc (proc.info.palette.accent);
    const auto r = getLocalBounds().toFloat();
    ui::drawScreen (g, r, acc);
    auto in = getLocalBounds().reduced (14, 9);

    const auto& presets = proc.info.presets;
    const int prog = proc.getCurrentProgram();
    const bool isEdited = proc.isEditedFromPreset();
    auto top = in.removeFromTop (16);
    g.setFont (ui::font (ui::Face::Mono, 11.f, 0.06f));
    g.setColour (acc.withAlpha (0.75f));
    if (touched >= 0)
        g.drawText (juce::String (proc.info.params[(size_t) touched].name).toUpperCase(), top, juce::Justification::centredLeft);
    else if (juce::isPositiveAndBelow (prog, (int) presets.size()))
    {
        const auto cat = presets[(size_t) prog].category;
        int n = 0, pos = 0;
        for (size_t i = 0; i < presets.size(); ++i)
            if (presets[i].category == cat) { ++n; if ((int) i == prog) pos = n; }
        g.drawText ((cat == FepsPicks ? juce::String ("FEP'S PICKS ") : juce::String ("FACTORY ")) + juce::String (pos).paddedLeft ('0', 2) + "/" + juce::String (n).paddedLeft ('0', 2),
                    top, juce::Justification::centredLeft);
        if (isEdited) { g.setColour (juce::Colour (0xffffb347)); g.drawText ("EDITED", top, juce::Justification::centredRight); }
    }

    auto meter = in.removeFromBottom (6);
    auto mid = in.reduced (0, 2);
    if (touched >= 0)
    {
        g.setFont (ui::font (ui::Face::Mono, 28.f));
        g.setColour (acc);
        g.drawFittedText (value, mid, juce::Justification::centred, 1, 0.6f);
    }
    else
    {
        const juce::String name = proc.getProgramName (prog).toUpperCase();
        g.setFont (ui::font (ui::Face::Mono, 21.f, 0.02f));
        g.setColour (acc.withAlpha (0.18f));
        g.drawFittedText (name, mid.translated (0, 1), juce::Justification::centred, 2, 0.55f);
        g.setColour (acc);
        g.drawFittedText (name, mid, juce::Justification::centred, 2, 0.55f);
    }

    const int segs = 28;
    const float gap = 2.f, sw = ((float) meter.getWidth() - gap * (segs - 1)) / (float) segs;
    const float db = juce::Decibels::gainToDecibels (level, -60.f);
    const int lit = juce::jlimit (0, segs, juce::roundToInt ((db + 48.f) / 48.f * (float) segs));
    for (int i = 0; i < segs; ++i)
    {
        const auto col = i < segs - 4 ? acc : juce::Colour (0xffff5a4e);
        g.setColour (i < lit ? col : col.withAlpha (0.12f));
        g.fillRoundedRectangle ((float) meter.getX() + (float) i * (sw + gap), (float) meter.getY(), sw, 5.f, 1.f);
    }
}

void Lcd::mouseDown (const juce::MouseEvent&)
{
    juce::PopupMenu m;
    const auto& presets = proc.info.presets;
    for (int cat = 0; cat < 2; ++cat)
    {
        m.addSectionHeader (cat == 0 ? "FACTORY" : "FEP'S PICKS");
        for (size_t i = 0; i < presets.size(); ++i)
            if ((int) presets[i].category == cat)
                m.addItem ((int) i + 1, presets[i].name, true, (int) i == proc.getCurrentProgram());
    }
    juce::Component::SafePointer<Lcd> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                     [safe] (int res) { if (safe != nullptr && res > 0) safe->proc.setCurrentProgram (res - 1); });
}

// ===========================================================================
// Pedal
// ===========================================================================
namespace
{
    constexpr int M = 40, kHeaderY = 30, kHeaderH = 96, kGap = 22;
    constexpr int kSelH = 60, kKnobRowH = 132, kFootH = 112, kBottom = 26;
    constexpr int kTechTitle = 34, kTechRowH = 108, kTechSelH = 60;

    int techRows (const Layout& l) { return ((int) l.techKnobs.size() + 4) / 5; }
    int techHeight (const Layout& l)
    {
        return kTechTitle + (l.techSelectors.empty() ? 0 : kTechSelH + 12) + techRows (l) * kTechRowH + 14;
    }
}

Pedal::Pedal (Processor& p) : proc (p), laf (juce::Colour (p.info.palette.accent)), lcd (p)
{
    setLookAndFeel (&laf);
    const auto& L = proc.info.layout;
    tech = (bool) proc.apvts.state.getProperty ("tech", false);

    auto addKnobs = [this] (const std::vector<std::string>& ids, std::vector<std::unique_ptr<KnobUnit>>& dst, bool small)
    {
        for (auto& id : ids)
        {
            const int i = proc.info.indexOf (id);
            jassert (i >= 0);
            if (i < 0) continue;
            dst.push_back (std::make_unique<KnobUnit> (proc, i, small));
            addAndMakeVisible (*dst.back());
            const int pi = i;
            dst.back()->slider.onDragStart = [this, pi] { touched = pi; touchMs = juce::Time::getMillisecondCounter(); };
            auto* k = dst.back().get();
            dst.back()->slider.onValueChange = [this, k, pi] { k->repaint(); if (k->slider.isMouseButtonDown()) { touched = pi; touchMs = juce::Time::getMillisecondCounter(); } };
        }
    };
    auto addSel = [this] (const std::vector<std::string>& ids, std::vector<std::unique_ptr<Selector>>& dst)
    {
        for (auto& id : ids)
        {
            const int i = proc.info.indexOf (id);
            jassert (i >= 0);
            if (i < 0) continue;
            dst.push_back (std::make_unique<Selector> (proc, i));
            addAndMakeVisible (*dst.back());
        }
    };
    addKnobs (L.knobs, knobs, false);
    addKnobs (L.techKnobs, techKnobs, true);
    addSel (L.selectors, selectors);
    addSel (L.techSelectors, techSelectors);

    const auto acc = proc.info.palette.accent;
    auto setupFoot = [] (juce::ToggleButton& b, const juce::String& text, juce::uint32 led, bool inverted)
    {
        b.setButtonText (text);
        b.getProperties().set ("kind", "foot");
        b.getProperties().set ("led", (juce::int64) led);
        b.getProperties().set ("inverted", inverted);
    };
    setupFoot (bypassBtn, "BYPASS", acc, true);
    bypassBtn.setTooltip (proc.info.params[(size_t) proc.bypassIndex].tip);
    addAndMakeVisible (bypassBtn);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "bypass", bypassBtn);
    if (! L.footId.empty())
    {
        setupFoot (footBtn, L.footLabel, proc.info.palette.ledAlt, false);
        footBtn.setTooltip (proc.info.params[(size_t) proc.info.indexOf (L.footId)].tip);
        addAndMakeVisible (footBtn);
        footAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, L.footId, footBtn);
    }

    techBtn.setButtonText ("TECH MODE");
    techBtn.getProperties().set ("kind", "mini");
    techBtn.setClickingTogglesState (true);
    techBtn.setToggleState (tech, juce::dontSendNotification);
    techBtn.setTooltip ("TECH MODE - show every advanced control.");
    techBtn.onClick = [this]
    {
        tech = techBtn.getToggleState();
        proc.apvts.state.setProperty ("tech", tech, nullptr);
        layoutAll();
        if (onModeChanged) onModeChanged();
    };
    addAndMakeVisible (techBtn);
    if (techKnobs.empty() && techSelectors.empty()) techBtn.setVisible (false);

    addAndMakeVisible (lcd);
    auto step = [this] (int d)
    {
        const int n = proc.getNumPrograms();
        proc.setCurrentProgram ((proc.getCurrentProgram() + d + n) % n);
    };
    prevBtn.onClick = [step] { step (-1); };
    nextBtn.onClick = [step] { step (+1); };
    prevBtn.setTooltip ("Previous preset");
    nextBtn.setTooltip ("Next preset");
    addAndMakeVisible (prevBtn);
    addAndMakeVisible (nextBtn);

    display = proc.createDisplay();
    if (display != nullptr) addAndMakeVisible (*display);

    setSize (W, logicalHeight());
    layoutAll();
    startTimerHz (30);
}

Pedal::~Pedal() { setLookAndFeel (nullptr); }

int Pedal::logicalHeight() const
{
    const auto& L = proc.info.layout;
    int h = kHeaderY + kHeaderH + kGap;
    if (L.displayH > 0) h += L.displayH + kGap;
    if (! L.selectors.empty()) h += kSelH + 14;
    h += kKnobRowH + 14 + kFootH + kBottom;
    if (tech && (! techKnobs.empty() || ! techSelectors.empty())) h += techHeight (L) + kGap;
    return h;
}

void Pedal::resized() { layoutAll(); }

void Pedal::layoutAll()
{
    const auto& L = proc.info.layout;
    const int w = W;

    // header
    const int lcdW = 252, lcdX = w - M - 30 - lcdW;
    lcd.setBounds (lcdX, kHeaderY, lcdW, kHeaderH);
    prevBtn.setBounds (lcdX - 34, kHeaderY + kHeaderH / 2 - 17, 30, 34);
    nextBtn.setBounds (lcdX + lcdW + 4, kHeaderY + kHeaderH / 2 - 17, 30, 34);

    int y = kHeaderY + kHeaderH + kGap;
    if (display != nullptr)
    {
        display->setBounds (M, y, w - 2 * M, L.displayH);
        y += L.displayH + kGap;
    }
    if (! selectors.empty())
    {
        const int sw = 210, gap = 26;
        const int total = (int) selectors.size() * sw + ((int) selectors.size() - 1) * gap;
        int x = (w - total) / 2;
        for (auto& s : selectors) { s->setBounds (x, y, sw, kSelH - 4); x += sw + gap; }
        y += kSelH + 14;
    }
    {
        const int n = (int) knobs.size();
        const int slot = juce::jmin (134, (w - 2 * M) / juce::jmax (1, n));
        int x = (w - slot * n) / 2;
        for (auto& k : knobs) { k->setBounds (x + 3, y, slot - 6, kKnobRowH); x += slot; }
        y += kKnobRowH + 14;
    }
    footY = y;
    bypassBtn.setBounds (M + 6, y, 110, kFootH);
    footBtn.setBounds (w - M - 116, y, 110, kFootH);
    techBtn.setBounds (w / 2 - 66, y + 20, 150, 28);
    y += kFootH + kBottom;

    const bool showTech = tech && (! techKnobs.empty() || ! techSelectors.empty());
    for (auto& k : techKnobs) k->setVisible (showTech);
    for (auto& s : techSelectors) s->setVisible (showTech);
    techPanel = {};
    if (showTech)
    {
        techPanel = { M - 10, y - 8, w - 2 * (M - 10), techHeight (L) };
        int ty = techPanel.getY() + kTechTitle;
        if (! techSelectors.empty())
        {
            const int n = (int) techSelectors.size();
            const int sw = juce::jmin (190, (techPanel.getWidth() - 40) / n - 16);
            const int total = n * sw + (n - 1) * 20;
            int x = techPanel.getCentreX() - total / 2;
            for (auto& s : techSelectors) { s->setBounds (x, ty, sw, kTechSelH - 4); x += sw + 20; }
            ty += kTechSelH + 12;
        }
        const int perRow = 5, slot = (techPanel.getWidth() - 40) / perRow;
        for (size_t i = 0; i < techKnobs.size(); ++i)
        {
            const int row = (int) i / perRow, col = (int) i % perRow;
            const int inRow = juce::jmin (perRow, (int) techKnobs.size() - row * perRow);
            const int x0 = techPanel.getCentreX() - inRow * slot / 2;
            techKnobs[i]->setBounds (x0 + col * slot + 8, ty + row * kTechRowH, slot - 16, kTechRowH - 8);
        }
    }

    const int h = logicalHeight();
    if (getHeight() != h) setSize (W, h);
    repaint();
}

void Pedal::buildBody()
{
    const int w = W, h = getHeight();
    const float sc = 2.f;   // drawn at 2x so it stays crisp when the window is scaled up
    body = juce::Image (juce::Image::ARGB, (int) (w * sc), (int) (h * sc), true);
    bodyH = h;
    juce::Graphics g (body);
    g.addTransform (juce::AffineTransform::scale (sc));
    const auto& pal = proc.info.palette;
    const juce::Colour hi (pal.bodyHi), lo (pal.bodyLo), acc (pal.accent);

    g.fillAll (juce::Colour (0xff050607));
    const juce::Rectangle<float> b (6.f, 6.f, (float) w - 12.f, (float) h - 12.f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (b.translated (0.f, 4.f), 30.f);
    g.setGradientFill (juce::ColourGradient (hi, b.getX(), b.getY(), lo, b.getRight(), b.getBottom(), false));
    g.fillRoundedRectangle (b, 30.f);
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addRoundedRectangle (b, 30.f);
        g.reduceClipRegion (clip);
        juce::Random rnd (7);
        for (int yy = 0; yy < h; yy += 2)   // brushed metal
        {
            g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.012f + rnd.nextFloat() * 0.022f));
            g.fillRect (b.getX(), (float) yy, b.getWidth(), 1.f);
        }
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.10f), 0.f, b.getY(),
                                                 juce::Colours::transparentWhite, 0.f, b.getY() + 140.f, false));
        g.fillRect (b);
    }
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.drawRoundedRectangle (b.reduced (1.5f), 28.5f, 1.2f);
    g.setColour (juce::Colours::black.withAlpha (0.65f));
    g.drawRoundedRectangle (b, 30.f, 1.5f);

    // wordmark
    {
        const juce::String name (proc.info.name);
        auto f = ui::font (ui::Face::Logo, 58.f, 0.04f);
        g.setFont (f);
        const juce::Rectangle<int> nr (M + 4, kHeaderY - 4, 420, 64);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawText (name, nr.translated (0, 3), juce::Justification::bottomLeft);
        g.setColour (ui::cream);
        g.drawText (name, nr, juce::Justification::bottomLeft);
        const int nw = juce::roundToInt (juce::GlyphArrangement::getStringWidth (f, name));
        g.setColour (acc);
        g.fillRoundedRectangle ((float) M + 6.f, (float) kHeaderY + 66.f, (float) juce::jmin (nw, 300), 3.f, 1.5f);
        g.setFont (ui::font (ui::Face::Label, 13.f, 0.16f));
        ui::shadowText (g, juce::String (proc.info.tagline).toUpperCase(), { M + 6, kHeaderY + 74, 360, 18 }, juce::Justification::centredLeft,
                        ui::cream.withAlpha (0.8f), 0.4f);
        g.setFont (ui::font (ui::Face::Label, 13.f, 0.06f));
        ui::shadowText (g, "by Fep", { M + 6 + juce::jmin (nw, 300) + 10, kHeaderY + 54, 120, 18 }, juce::Justification::centredLeft,
                        acc.brighter (0.3f), 0.5f);
    }

    // footer badge
    {
        const int fy = footY + 64;
        g.setFont (ui::font (ui::Face::Mono, 11.f, 0.1f));
        const juce::Rectangle<float> badge ((float) w * 0.5f - 66.f, (float) fy, 34.f, 18.f);
        g.setColour (ui::cream.withAlpha (0.75f));
        g.drawRoundedRectangle (badge, 4.f, 1.f);
        g.drawText (kPackShort, badge.toNearestInt(), juce::Justification::centred);
        g.setFont (ui::font (ui::Face::Label, 12.5f, 0.05f));
        g.drawText (kPackName, juce::Rectangle<int> ((int) badge.getRight() + 8, fy, 140, 18), juce::Justification::centredLeft);
    }

    // screws
    auto screw = [&] (float cx, float cy)
    {
        g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillEllipse (cx - 8.f, cy - 7.f, 16.f, 16.f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc9cad0), cx, cy - 7.f, juce::Colour (0xff4b4d53), cx, cy + 7.f, false));
        g.fillEllipse (cx - 7.f, cy - 7.f, 14.f, 14.f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawLine (cx - 4.f, cy - 4.f, cx + 4.f, cy + 4.f, 1.6f);
    };
    screw (24.f, 24.f); screw ((float) w - 24.f, 24.f); screw (24.f, (float) h - 24.f); screw ((float) w - 24.f, (float) h - 24.f);
}

void Pedal::paint (juce::Graphics& g)
{
    if (! body.isValid() || bodyH != getHeight() || bodyFootY != footY) { buildBody(); bodyFootY = footY; }
    g.drawImage (body, getLocalBounds().toFloat());
    if (! techPanel.isEmpty())
    {
        const juce::Colour acc (proc.info.palette.accent);
        auto r = techPanel.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.42f));
        g.fillRoundedRectangle (r, 16.f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (r.reduced (0.5f), 16.f, 1.f);
        g.setFont (ui::font (ui::Face::Mono, 11.5f, 0.14f));
        g.setColour (acc);
        g.drawText ("TECH", techPanel.withHeight (kTechTitle).reduced (18, 0), juce::Justification::centredLeft);
        g.setColour (acc.withAlpha (0.25f));
        g.fillRect ((float) techPanel.getX() + 60.f, (float) techPanel.getY() + kTechTitle * 0.5f, r.getWidth() - 78.f, 1.f);
    }
}

void Pedal::timerCallback()
{
    const float pk = proc.outPeak.exchange (0.f);
    level = pk > level ? pk : level * 0.88f + pk * 0.12f;
    if (touched >= 0 && juce::Time::getMillisecondCounter() - touchMs > 1400)
    {
        bool held = false;
        for (auto* v : { &knobs, &techKnobs }) for (auto& k : *v) if (k->index == touched && k->slider.isMouseButtonDown()) held = true;
        if (! held) touched = -1;
    }
    juce::String v;
    if (touched >= 0) v = ui::formatValue (proc.info.params[(size_t) touched], proc.p (touched));
    lcd.update (level, touched, v);
}

// ===========================================================================
// Editor (scales the pedal, keeps aspect ratio)
// ===========================================================================
Editor::Editor (Processor& p) : AudioProcessorEditor (&p), proc (p), pedal (p)
{
    addAndMakeVisible (pedal);
    scale = (float) proc.apvts.state.getProperty ("uiScale", 0.f);
    if (scale < 0.5f || scale > 2.f) scale = juce::jmin (1.f, 780.f / (float) pedal.logicalHeight());
    pedal.onModeChanged = [this] { applySize (true); };
    setResizable (true, true);
    applySize (true);
}

Editor::~Editor() = default;

void Editor::applySize (bool keepScale)
{
    const int lh = pedal.logicalHeight();
    const float want = scale;   // setResizeLimits can trigger resized(), which overwrites scale
    pedal.setSize (Pedal::W, lh);
    setResizeLimits ((int) (Pedal::W * 0.5f), (int) (lh * 0.5f), (int) (Pedal::W * 2.f), (int) (lh * 2.f));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) Pedal::W / (double) lh);
    scale = want;
    if (keepScale) setSize (juce::roundToInt (Pedal::W * scale), juce::roundToInt ((float) lh * scale));
    resized();
}

void Editor::resized()
{
    scale = (float) getWidth() / (float) Pedal::W;
    pedal.setTransform (juce::AffineTransform::scale (scale));
    proc.apvts.state.setProperty ("uiScale", scale, nullptr);
}
} // namespace fup
