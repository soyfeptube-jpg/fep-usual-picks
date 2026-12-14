// SNAP - real-time pitch correction (PSOLA, keeps formants).
#include "FupEditor.h"
#include "dsp/Pitch.h"

namespace fup
{
namespace
{
Info snapInfo()
{
    Info i;
    i.name = "SNAP";
    i.tagline = "pitch correction";
    i.palette = { 0xff2a2f3a, 0xff101318, 0xff38e8c6, 0xffff5d8f };
    i.params = {
        keep (cparam ("key", "Key", dsp::kKeyNames, 0, "KEY - the key of your song. Notes snap to this key's scale.")),
        keep (cparam ("scale", "Scale", dsp::kScaleNames, 0, "SCALE - which notes are allowed. Chromatic = every semitone (safe for any song).")),
        fparam ("speed", "Speed", 0.f, 400.f, 25.f, "ms", "SPEED - how fast a note gets pulled into tune. 0 = instant robot effect, 50+ = natural.", 0.45f),
        fparam ("amount", "Amount", 0.f, 1.f, 1.f, "%", "AMOUNT - how much correction is applied. 0% = untouched voice."),
        fparam ("natural", "Natural", 0.f, 1.f, 0.25f, "%", "NATURAL - keeps your own vibrato and small movements inside each note."),
        fparam ("vibrato", "Vibrato", 0.f, 1.f, 0.f, "st", "VIBRATO - adds a steady vibrato (depth in semitones)."),
        fparam ("mix", "Mix", 0.f, 1.f, 1.f, "%", "MIX - blend between the original (0%) and the tuned voice (100%)."),
        fparam ("out", "Volume", -24.f, 12.f, 0.f, "dB", "VOLUME - output level."),
        fparam ("transpose", "Transpose", -12.f, 12.f, 0.f, "st", "TRANSPOSE - shifts the whole voice in semitones.", 1.f, 1.f),
        fparam ("detune", "Detune", -100.f, 100.f, 0.f, "ct", "DETUNE - fine offset in cents (for songs not tuned to A440).", 1.f, 1.f),
        fparam ("formant", "Formant", 0.7f, 1.4f, 1.f, "x", "FORMANT - changes the voice character. Below 1 = bigger/darker, above 1 = smaller/brighter."),
        fparam ("vibrate", "Vib Rate", 3.f, 8.f, 5.5f, "Hz.", "VIB RATE - speed of the added vibrato."),
        fparam ("tolerance", "Tolerance", 0.f, 50.f, 0.f, "ct", "TOLERANCE - notes closer than this to the right pitch are left alone."),
        keep (bparam ("robot", "Robot", false, "ROBOT - instant hard-tune: speed 0, full amount, no natural movement.")),
    };
    i.layout.knobs = { "speed", "amount", "natural", "vibrato", "mix", "out" };
    i.layout.selectors = { "key", "scale" };
    i.layout.techKnobs = { "transpose", "detune", "formant", "vibrate", "tolerance" };
    i.layout.footId = "robot"; i.layout.footLabel = "ROBOT";
    i.layout.displayH = 132;
    i.presets = {
        { "Natural Polish", Factory, { { "speed", 60 }, { "amount", 0.8f }, { "natural", 0.6f } } },
        { "Studio Pop",     Factory, { { "speed", 25 }, { "amount", 1 }, { "natural", 0.3f } } },
        { "Tight Modern",   Factory, { { "speed", 10 }, { "amount", 1 }, { "natural", 0.1f } } },
        { "Hard Tune",      Factory, { { "speed", 0 }, { "amount", 1 }, { "natural", 0 } } },
        { "Gentle Helper",  Factory, { { "speed", 120 }, { "amount", 0.6f }, { "natural", 0.7f }, { "tolerance", 15 } } },
        { "Octave Down",    Factory, { { "speed", 20 }, { "transpose", -12 }, { "formant", 1.12f } } },
        { "Octave Up",      Factory, { { "speed", 20 }, { "transpose", 12 }, { "formant", 0.9f } } },
        { "Chipmunk",       Factory, { { "speed", 5 }, { "transpose", 7 }, { "formant", 1.35f } } },
        { "Giant",          Factory, { { "speed", 15 }, { "transpose", -5 }, { "formant", 0.75f } } },
        { "Wobble Pop",     Factory, { { "speed", 15 }, { "vibrato", 0.35f }, { "vibrate", 5.8f } } },
        { "Fep Hard Glow",  FepsPicks, { { "speed", 2 }, { "amount", 1 }, { "natural", 0 }, { "formant", 1.05f }, { "out", 1 } } },
        { "Fep Late Night", FepsPicks, { { "speed", 35 }, { "natural", 0.45f }, { "formant", 0.94f }, { "mix", 0.9f } } },
        { "Fep Trap Lead",  FepsPicks, { { "speed", 0 }, { "vibrato", 0.15f }, { "vibrate", 6.5f }, { "detune", 8 } } },
        { "Fep Duet Low",   FepsPicks, { { "speed", 20 }, { "transpose", -12 }, { "formant", 1.08f }, { "mix", 0.5f } } },
    };
    return i;
}

class SnapProcessor : public Processor
{
public:
    SnapProcessor() : Processor (snapInfo())
    {
        iKey = idx ("key"); iScale = idx ("scale"); iSpeed = idx ("speed"); iAmount = idx ("amount");
        iNatural = idx ("natural"); iVib = idx ("vibrato"); iMix = idx ("mix"); iOut = idx ("out");
        iTrans = idx ("transpose"); iDetune = idx ("detune"); iFormant = idx ("formant"); iVibRate = idx ("vibrate");
        iTol = idx ("tolerance"); iRobot = idx ("robot");
        for (auto& h : hist) h.store (-1.f);
    }

    void prepareFx (double sr, int) override
    {
        tracker.prepare (sr, 75.f, 1100.f);
        maxPeriod = (float) (sr / 75.0);
        const int L = PsolaVoiceL();
        for (int c = 0; c < 2; ++c) { ring[c].prepare (L * 4 + 8192); voice[c].prepare (L, sr); }
        setFxLatency (L);
        mixSm.reset (sr, 0.03); outSm.reset (sr, 0.03);
        fsr = sr;
    }

    void resetFx() override
    {
        tracker.reset();
        for (int c = 0; c < 2; ++c) { ring[c].reset(); voice[c].reset(); }
        corr = 0; mSlow = -1; vibPh = 0; ratio = 1; lastTarget = -1;
        inNote.store (-1.f); outNote.store (-1.f);
        mixSm.setCurrentAndTargetValue (p (iMix));
        outSm.setCurrentAndTargetValue (dsp::dbToGain (p (iOut)));
    }

    void processFx (juce::AudioBuffer<float>& b, int n, juce::MidiBuffer&) override
    {
        mixSm.setTargetValue (p (iMix));
        outSm.setTargetValue (dsp::dbToGain (p (iOut)));
        const float formant = p (iFormant);
        const int L = voice[0].latency();
        float* l = b.getWritePointer (0); float* r = b.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            ring[0].push (l[i]); ring[1].push (r[i]);
            if (tracker.push (0.5f * (l[i] + r[i]))) updateRatio();
            const int64_t now = ring[0].w - 1;
            const float per = tracker.period();
            const float wl = voice[0].process (ring[0], now, per, ratio, formant);
            const float wr = voice[1].process (ring[1], now, per, ratio, formant);
            const float dl = ring[0].at (now - L), dr = ring[1].at (now - L);
            const float m = mixSm.getNextValue(), g = outSm.getNextValue();
            l[i] = (dl + m * (wl - dl)) * g;
            r[i] = (dr + m * (wr - dr)) * g;
        }
    }

    std::unique_ptr<juce::Component> createDisplay() override;

    // telemetry for the screen
    std::atomic<float> inNote { -1.f }, outNote { -1.f };
    static constexpr int H = 512;
    std::array<std::atomic<float>, H> hist, histOut;
    std::atomic<int> histW { 0 };

private:
    int PsolaVoiceL() const { return dsp::PsolaVoice::latencyFor (maxPeriod, 1.4f); }

    void updateRatio()
    {
        const bool robot = p (iRobot) > 0.5f;
        const float speedMs = robot ? 0.f : p (iSpeed);
        const float amount = robot ? 1.f : p (iAmount);
        const float natural = robot ? 0.f : p (iNatural);
        const float tol = robot ? 0.f : p (iTol);
        const float hopSec = (float) tracker.analysisHop() / (float) fsr;
        const float f0 = tracker.f0();
        float shift = 0.f, target = -1.f, m = -1.f;
        if (f0 > 0.f)
        {
            m = dsp::hzToMidi (f0);
            mSlow = mSlow < 0 ? m : mSlow + (m - mSlow) * (1.f - std::exp (-hopSec / 0.15f));
            target = dsp::snapToScale (m, (int) p (iKey), (int) p (iScale));
            if (lastTarget >= 0 && std::abs (m - lastTarget) < 0.62f
                && std::abs (dsp::snapToScale (lastTarget, (int) p (iKey), (int) p (iScale)) - lastTarget) < 0.01f)
                target = lastTarget;   // hysteresis between notes (only if still in the scale)
            lastTarget = target;
            float desired = target + (m - mSlow) * natural;
            if (std::abs (m - target) * 100.f < tol) desired = m;
            const float want = amount * (desired - m);
            const float a = speedMs < 1.f ? 1.f : 1.f - std::exp (-hopSec / (speedMs * 0.001f));
            corr += (want - corr) * a;
            shift = corr;
        }
        else { corr *= 0.5f; mSlow = -1; lastTarget = -1; }

        const float vibDepth = p (iVib);
        vibPh += dsp::kTwoPi * p (iVibRate) * hopSec;
        if (vibPh > dsp::kTwoPi) vibPh -= dsp::kTwoPi;
        const float vib = f0 > 0 ? vibDepth * std::sin (vibPh) : 0.f;
        const float total = shift + p (iTrans) + p (iDetune) * 0.01f + vib;
        ratio = std::pow (2.f, total / 12.f);

        inNote.store (m);
        outNote.store (m < 0 ? -1.f : m + total);
        const int w = histW.load();
        hist[(size_t) w].store (m);
        histOut[(size_t) w].store (m < 0 ? -1.f : m + total);
        histW.store ((w + 1) % H);
    }

    int iKey, iScale, iSpeed, iAmount, iNatural, iVib, iMix, iOut, iTrans, iDetune, iFormant, iVibRate, iTol, iRobot;
    dsp::PitchTracker tracker;
    dsp::InputRing ring[2];
    dsp::PsolaVoice voice[2];
    float maxPeriod = 640.f, corr = 0, mSlow = -1, vibPh = 0, ratio = 1, lastTarget = -1;
    double fsr = 48000;
    juce::SmoothedValue<float> mixSm, outSm;
};

// Tuner screen: note in / note out, cents meter and a scrolling pitch trace.
class SnapScreen : public juce::Component, private juce::Timer
{
public:
    explicit SnapScreen (SnapProcessor& p) : proc (p) { startTimerHz (30); setInterceptsMouseClicks (false, false); }
    void timerCallback() override { repaint(); }
    void paint (juce::Graphics& g) override
    {
        const juce::Colour acc (proc.info.palette.accent), alt (proc.info.palette.ledAlt);
        auto r = getLocalBounds();
        ui::drawScreen (g, r.toFloat(), acc);
        r.reduce (16, 12);
        auto left = r.removeFromLeft (190);
        const float inN = proc.inNote.load(), outN = proc.outNote.load();
        g.setFont (ui::font (ui::Face::Mono, 11.f, 0.08f));
        g.setColour (acc.withAlpha (0.7f));
        g.drawText ("NOTE", left.removeFromTop (16), juce::Justification::centredLeft);
        g.setFont (ui::font (ui::Face::Mono, 44.f));
        g.setColour (outN >= 0 ? acc : acc.withAlpha (0.25f));
        const int on = (int) std::lround (outN);
        g.drawText (outN >= 0 ? juce::String (dsp::noteName (on)) + juce::String (on / 12 - 1) : juce::String ("--"),
                    left.removeFromTop (54), juce::Justification::centredLeft);
        // cents meter: how far the incoming voice is from the note it is pulled to
        const float cents = (inN >= 0 && outN >= 0) ? (inN - std::round (inN)) * 100.f : 0.f;
        auto meter = left.removeFromTop (26).reduced (0, 8).toFloat();
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillRoundedRectangle (meter, 3.f);
        g.setColour (acc.withAlpha (0.5f));
        g.fillRect (meter.getCentreX() - 0.5f, meter.getY() - 3.f, 1.f, meter.getHeight() + 6.f);
        if (inN >= 0)
        {
            const float x = meter.getCentreX() + juce::jlimit (-50.f, 50.f, cents) / 50.f * meter.getWidth() * 0.5f;
            g.setColour (std::abs (cents) < 10.f ? acc : alt);
            g.fillEllipse (x - 5.f, meter.getCentreY() - 5.f, 10.f, 10.f);
        }
        g.setFont (ui::font (ui::Face::Mono, 11.f));
        g.setColour (acc.withAlpha (0.7f));
        g.drawText (inN >= 0 ? juce::String ("IN ") + (cents >= 0 ? "+" : "") + juce::String (juce::roundToInt (cents)) + " ct" : juce::String ("IN --"),
                    left.removeFromTop (16), juce::Justification::centredLeft);

        // pitch trace
        r.removeFromLeft (12);
        auto graph = r.toFloat();
        g.setColour (juce::Colours::white.withAlpha (0.04f));
        for (int k = 1; k < 6; ++k) g.fillRect (graph.getX(), graph.getY() + graph.getHeight() * (float) k / 6.f, graph.getWidth(), 1.f);
        const int H = SnapProcessor::H, w = proc.histW.load();
        float centre = outN >= 0 ? outN : (inN >= 0 ? inN : lastCentre);
        lastCentre += (centre - lastCentre) * 0.1f;
        const float span = 12.f;
        auto yOf = [&] (float m) { return graph.getCentreY() - (m - lastCentre) / span * graph.getHeight(); };
        for (int pass = 0; pass < 2; ++pass)
        {
            juce::Path pth; bool pen = false;
            const int count = 240;
            for (int k = 0; k < count; ++k)
            {
                const int ix = (w - count + k + H) % H;
                const float m = pass == 0 ? proc.hist[(size_t) ix].load() : proc.histOut[(size_t) ix].load();
                const float x = graph.getX() + graph.getWidth() * (float) k / (float) (count - 1);
                if (m < 0) { pen = false; continue; }
                const float y = juce::jlimit (graph.getY(), graph.getBottom(), yOf (m));
                if (! pen) { pth.startNewSubPath (x, y); pen = true; } else pth.lineTo (x, y);
            }
            g.setColour (pass == 0 ? juce::Colours::white.withAlpha (0.35f) : acc);
            g.strokePath (pth, juce::PathStrokeType (pass == 0 ? 1.5f : 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setFont (ui::font (ui::Face::Mono, 10.5f));
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.drawText ("INPUT", graph.toNearestInt().removeFromBottom (14).removeFromRight (120), juce::Justification::centredLeft);
        g.setColour (acc);
        g.drawText ("TUNED", graph.toNearestInt().removeFromBottom (14).removeFromRight (60), juce::Justification::centredLeft);
    }
private:
    SnapProcessor& proc;
    float lastCentre = 60.f;
};

std::unique_ptr<juce::Component> SnapProcessor::createDisplay() { return std::make_unique<SnapScreen> (*this); }
} // namespace

juce::AudioProcessor* createSnap() { return new SnapProcessor(); }
} // namespace fup
