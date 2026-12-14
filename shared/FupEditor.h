#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <functional>
#include "FupProcessor.h"

namespace fup
{
// ---------------------------------------------------------------------------
// Shared look: fonts, colours and drawing helpers (also used by plugin screens)
// ---------------------------------------------------------------------------
namespace ui
{
    enum class Face { Logo, Label, Mono };
    juce::Font font (Face, float size, float kerning = 0.f);

    const juce::Colour cream  { 0xfff4efe6 };
    const juce::Colour ink    { 0xff0b0c0f };
    const juce::Colour glass  { 0xff07090c };

    juce::String formatValue (const ParamDef&, float v);
    // Dark glass screen (LCD material) with accent-tinted rim.
    void drawScreen (juce::Graphics&, juce::Rectangle<float>, juce::Colour accent, float radius = 12.f);
    void shadowText (juce::Graphics&, const juce::String&, juce::Rectangle<int>, juce::Justification,
                     juce::Colour c = cream, float shadowAlpha = 0.55f);
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    explicit LookAndFeel (juce::Colour accent);
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    juce::Font getPopupMenuFont() override { return ui::font (ui::Face::Label, 15.f); }
    void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;
    juce::Colour accent;
};

class ChevronButton : public juce::Button
{
public:
    ChevronButton (bool right, juce::Colour c) : juce::Button (right ? "next" : "prev"), isRight (right), col (c) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    bool isRight; juce::Colour col;
};

// Small rounded text button used on plugin screens (CAPTURE, SNAP NOTES, SAVE WAV...)
class PillButton : public juce::Button
{
public:
    PillButton (const juce::String& label, juce::Colour accent) : juce::Button (label), acc (accent) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
    bool lit = false;
private:
    juce::Colour acc;
};

// Knob with its label above and value below.
class KnobUnit : public juce::Component
{
public:
    KnobUnit (Processor&, int paramIndex, bool small);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::Slider slider;
    int index;
    bool small;
private:
    Processor& proc;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// Pill switch for choice / bool parameters: < VALUE >   (click arrows to step, centre for a list)
class Selector : public juce::Component, public juce::SettableTooltipClient
{
public:
    Selector (Processor&, int paramIndex);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int index;
private:
    void step (int d);
    Processor& proc;
    const ParamDef& def;
    juce::ParameterAttachment att;
    float value = 0.f;
};

// Preset screen: category + number, preset name, value readout while turning a knob, output meter.
class Lcd : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Lcd (Processor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void update (float level, int touchedParam, const juce::String& touchedValue);
private:
    Processor& proc;
    int program = -1, touched = -1;
    bool edited = false;
    float level = 0.f;
    juce::String value;
};

class Pedal : public juce::Component, private juce::Timer
{
public:
    explicit Pedal (Processor&);
    ~Pedal() override;
    static constexpr int W = 880;
    int logicalHeight() const;
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onModeChanged;
    bool tech = false;
private:
    void timerCallback() override;
    void layoutAll();
    void buildBody();

    Processor& proc;
    LookAndFeel laf;
    Lcd lcd;
    ChevronButton prevBtn { false, juce::Colour (proc.info.palette.accent) }, nextBtn { true, juce::Colour (proc.info.palette.accent) };
    std::vector<std::unique_ptr<KnobUnit>> knobs, techKnobs;
    std::vector<std::unique_ptr<Selector>> selectors, techSelectors;
    juce::ToggleButton bypassBtn, footBtn, techBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt, footAtt;
    std::unique_ptr<juce::Component> display;

    juce::Image body;
    int bodyH = 0, footY = 0, bodyFootY = -1;
    juce::Rectangle<int> techPanel;
    float level = 0.f;
    int touched = -1;
    juce::uint32 touchMs = 0;
};

class Editor : public juce::AudioProcessorEditor
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
private:
    void applySize (bool keepScale);
    Processor& proc;
    Pedal pedal;
    juce::TooltipWindow tips { this, 500 };
    float scale = 1.f;
};
} // namespace fup
