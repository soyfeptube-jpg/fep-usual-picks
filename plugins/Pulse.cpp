// PULSE - tempo-synced LFO: tremolo / sidechain pump, auto-filter, auto-pan or vibrato.
#include "FupEditor.h"
#include "dsp/Dsp.h"

namespace fup
{
namespace
{
const char* kShapeNames = "Sine|Triangle|Saw Up|Saw Down|Square|Pump|Random Steps|Smooth Random";

Info pulseInfo()
{
    Info i;
    i.name = "PULSE";
    i.tagline = "tempo LFO modulator";
    i.palette = { 0xff3a2a52, 0xff140e20, 0xffb98cff, 0xff5cf2c5 };
    i.params = {
        cparam ("shape", "Shape", kShapeNames, 0, "SHAPE - the wave that moves the sound. Pump = sidechain-style ducking."),
        cparam ("target", "Target", "Volume|Filter|Pan|Pitch", 0, "TARGET - what the LFO moves: volume (tremolo/pump), a filter, left-right position or pitch (vibrato)."),
        cparam ("rate", "Rate", dsp::kDivNames, 7, "RATE - speed in note values of your song (when SYNC is on)."),
        fparam ("depth", "Depth", 0.f, 1.f, 0.6f, "%", "DEPTH - how strong the movement is."),
        fparam ("smooth", "Smooth", 0.f, 1.f, 0.1f, "%", "SMOOTH - rounds off sharp edges of the wave (fewer clicks)."),
        fparam ("stereo", "Stereo", 0.f, 180.f, 0.f, "", "STEREO - offsets the right channel's wave (degrees). 180 = opposite movement.", 1.f, 1.f),
        fparam ("cutoff", "Cutoff", 80.f, 16000.f, 1200.f, "Hz", "CUTOFF - centre of the filter sweep (Filter target).", 0.3f),
        fparam ("mix", "Mix", 0.f, 1.f, 1.f, "%", "MIX - blend between the dry and the modulated signal."),
        fparam ("out", "Volume", -24.f, 12.f, 0.f, "dB", "VOLUME - output level."),
        cparam ("sync", "Sync", "On|Off", 0, "SYNC - On = locked to the song tempo. Off = free speed in Hz."),
        fparam ("hz", "Free Rate", 0.05f, 20.f, 2.f, "Hz.", "FREE RATE - LFO speed when SYNC is off.", 0.35f),
        fparam ("phase", "Phase", 0.f, 360.f, 0.f, "", "PHASE - shifts where the wave starts relative to the beat (degrees).", 1.f, 1.f),
        fparam ("reso", "Resonance", 0.5f, 8.f, 1.f, "", "RESONANCE - filter peak (Filter target).", 0.5f),
        fparam ("range", "Pitch Range", 0.f, 2.f, 0.5f, "st", "PITCH RANGE - maximum vibrato width in semitones (Pitch target)."),
        fparam ("sweep", "Filter Range", 0.5f, 6.f, 3.f, "", "FILTER RANGE - how many octaves the filter moves at full depth."),
        bparam ("half", "Half Time", false, "HALF TIME - instantly halves the LFO speed."),
    };
    i.layout.knobs = { "depth", "smooth", "stereo", "cutoff", "mix", "out" };
    i.layout.selectors = { "shape", "target", "rate" };
    i.layout.techKnobs = { "hz", "phase", "reso", "range", "sweep" };
    i.layout.techSelectors = { "sync" };
    i.layout.footId = "half"; i.layout.footLabel = "HALF TIME";
    i.layout.displayH = 100;
    i.presets = {
        { "Sidechain Pump",  Factory, { { "shape", 5 }, { "target", 0 }, { "rate", 4 }, { "depth", 0.8f }, { "smooth", 0.05f } } },
        { "Soft Tremolo",    Factory, { { "shape", 0 }, { "target", 0 }, { "rate", 7 }, { "depth", 0.45f } } },
        { "Hard Gate 16th",  Factory, { { "shape", 4 }, { "target", 0 }, { "rate", 10 }, { "depth", 1 }, { "smooth", 0.08f } } },
        { "Filter Wobble",   Factory, { { "shape", 0 }, { "target", 1 }, { "rate", 7 }, { "depth", 0.8f }, { "cutoff", 900 }, { "reso", 3 } } },
        { "Dub Sweep",       Factory, { { "shape", 1 }, { "target", 1 }, { "rate", 0 }, { "depth", 0.9f }, { "cutoff", 1500 }, { "reso", 2 } } },
        { "Auto Pan",        Factory, { { "shape", 0 }, { "target", 2 }, { "rate", 4 }, { "depth", 0.8f } } },
        { "Ping Pong 8th",   Factory, { { "shape", 4 }, { "target", 2 }, { "rate", 7 }, { "depth", 0.9f }, { "smooth", 0.25f } } },
        { "Tape Vibrato",    Factory, { { "shape", 7 }, { "target", 3 }, { "sync", 1 }, { "hz", 4.5f }, { "depth", 0.4f }, { "range", 0.4f } } },
        { "Random Filter",   Factory, { { "shape", 6 }, { "target", 1 }, { "rate", 10 }, { "depth", 0.7f }, { "smooth", 0.3f }, { "reso", 2.5f } } },
        { "Wide Tremolo",    Factory, { { "shape", 0 }, { "target", 0 }, { "rate", 7 }, { "depth", 0.6f }, { "stereo", 180 } } },
        { "Fep Pump Pro",    FepsPicks, { { "shape", 5 }, { "target", 0 }, { "rate", 4 }, { "depth", 0.95f }, { "smooth", 0.03f }, { "phase", 8 } } },
        { "Fep Underwater",  FepsPicks, { { "shape", 7 }, { "target", 1 }, { "rate", 1 }, { "depth", 0.7f }, { "cutoff", 700 }, { "reso", 1.8f }, { "stereo", 90 } } },
        { "Fep Seasick",     FepsPicks, { { "shape", 0 }, { "target", 3 }, { "sync", 1 }, { "hz", 0.6f }, { "depth", 0.6f }, { "range", 0.6f }, { "stereo", 120 } } },
        { "Fep Stutter Pan", FepsPicks, { { "shape", 4 }, { "target", 2 }, { "rate", 10 }, { "depth", 1 }, { "smooth", 0.15f } } },
    };
    return i;
}

// Zero-delay-feedback state variable low-pass (smooth under fast modulation)
struct Svf
{
    float ic1 = 0, ic2 = 0;
    void reset() { ic1 = ic2 = 0; }
    inline float lp (float x, float g, float k)
    {
        const float a1 = 1.f / (1.f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.f * v1 - ic1; ic2 = 2.f * v2 - ic2;
        return v2;
    }
};

class PulseProcessor : public Processor
{
public:
    PulseProcessor() : Processor (pulseInfo())
    {
        iShape = idx ("shape"); iTarget = idx ("target"); iRate = idx ("rate"); iDepth = idx ("depth"); iSmooth = idx ("smooth");
        iStereo = idx ("stereo"); iCut = idx ("cutoff"); iMix = idx ("mix"); iOut = idx ("out"); iSync = idx ("sync"); iHz = idx ("hz");
        iPhase = idx ("phase"); iReso = idx ("reso"); iRange = idx ("range"); iSweep = idx ("sweep"); iHalf = idx ("half");
    }

    void prepareFx (double sr, int) override
    {
        fs = sr;
        for (auto& d : vib) d.prepare ((int) (sr * 0.05));
        mixSm.reset (sr, 0.02); outSm.reset (sr, 0.02); depthSm.reset (sr, 0.02);
        clock = 0;
    }
    void resetFx() override
    {
        for (auto& f : svf) f.reset();
        for (auto& d : vib) d.reset();
        for (int c = 0; c < 2; ++c) { slew[c] = 0.5f; lastCycle[c] = -1; rnd[c][0] = rnd[c][1] = 0.5f; }
        freePh = 0;
        mixSm.setCurrentAndTargetValue (p (iMix)); outSm.setCurrentAndTargetValue (dsp::dbToGain (p (iOut))); depthSm.setCurrentAndTargetValue (p (iDepth));
    }
    double tailSeconds() const override { return 0.05; }

    // unipolar wave value 0..1 for phase 0..1
    float wave (int shape, float ph, int c, juce::int64 cycle)
    {
        if (cycle != lastCycle[c]) { lastCycle[c] = cycle; rnd[c][0] = rnd[c][1]; rnd[c][1] = rng.uni(); }
        switch (shape)
        {
            case 0: return 0.5f + 0.5f * std::sin (dsp::kTwoPi * ph - dsp::kPi * 0.5f);
            case 1: return ph < 0.5f ? ph * 2.f : 2.f - ph * 2.f;
            case 2: return ph;
            case 3: return 1.f - ph;
            case 4: return ph < 0.5f ? 1.f : 0.f;
            case 5: return 1.f - std::exp (-ph * 7.f) * (1.f - ph);   // ducks on the beat, recovers
            case 6: return rnd[c][1];
            default: { const float t = 0.5f - 0.5f * std::cos (dsp::kPi * ph); return rnd[c][0] + (rnd[c][1] - rnd[c][0]) * t; }
        }
    }

    void processFx (juce::AudioBuffer<float>& b, int n, juce::MidiBuffer&) override
    {
        const auto& t = transport();
        const int shape = (int) p (iShape), target = (int) p (iTarget);
        const bool sync = p (iSync) < 0.5f, half = p (iHalf) > 0.5f;
        const double div = dsp::divBeats ((int) p (iRate)) * (half ? 2.0 : 1.0);
        const double bpm = t.valid ? t.bpm : 120.0, spb = 60.0 / bpm * fs;
        const float hz = p (iHz) * (half ? 0.5f : 1.f);
        const float stereo = p (iStereo) / 360.f, phOff = p (iPhase) / 360.f;
        const float slewA = 1.f - std::exp (-1.f / (float) (fs * (0.0005 + 0.06 * p (iSmooth))));
        const float cut = p (iCut), k = 1.f / p (iReso), oct = p (iSweep);
        const float range = p (iRange);
        mixSm.setTargetValue (p (iMix)); outSm.setTargetValue (dsp::dbToGain (p (iOut))); depthSm.setTargetValue (p (iDepth));
        const double beat0 = t.valid ? t.ppq : (double) clock / spb;
        clock += n;
        float* ch[2] = { b.getWritePointer (0), b.getWritePointer (1) };
        for (int i = 0; i < n; ++i)
        {
            const float depth = depthSm.getNextValue(), m = mixSm.getNextValue(), g = outSm.getNextValue();
            double base;
            if (sync) base = (beat0 + (double) i / spb) / div;
            else { freePh += hz / fs; base = freePh; }
            float u[2];
            for (int c = 0; c < 2; ++c)
            {
                const double x = base + phOff + (c == 1 ? stereo : 0.f);
                const juce::int64 cyc = (juce::int64) std::floor (x);
                const float ph = (float) (x - (double) cyc);
                slew[c] += slewA * (wave (shape, ph, c, cyc) - slew[c]);
                u[c] = slew[c];
            }
            const float dl = ch[0][i], dr = ch[1][i];
            float wl = dl, wr = dr;
            switch (target)
            {
                case 0: wl *= 1.f - depth * (1.f - u[0]); wr *= 1.f - depth * (1.f - u[1]); break;
                case 1:
                {
                    for (int c = 0; c < 2; ++c)
                    {
                        const float fc = juce::jlimit (30.f, (float) fs * 0.45f, cut * std::pow (2.f, (u[c] - 0.5f) * depth * oct * 2.f));
                        const float gg = std::tan (dsp::kPi * fc / (float) fs);
                        (c == 0 ? wl : wr) = svf[c].lp (c == 0 ? dl : dr, gg, k);
                    }
                    break;
                }
                case 2:
                {
                    const float pan = (u[0] - 0.5f) * 2.f * depth;   // -1..1
                    const float gl = std::sqrt (0.5f * (1.f - pan)) * 1.4142f, gr = std::sqrt (0.5f * (1.f + pan)) * 1.4142f;
                    wl = dl * juce::jmin (1.f, gl); wr = dr * juce::jmin (1.f, gr);
                    break;
                }
                default:
                {
                    const float f = sync ? (float) (1.0 / (div * 60.0 / bpm)) : hz;
                    const float dev = std::pow (2.f, range * depth / 12.f) - 1.f;
                    const float A = juce::jmin ((float) fs * 0.02f, dev * (float) fs / (dsp::kTwoPi * juce::jmax (0.05f, f)));
                    for (int c = 0; c < 2; ++c)
                    {
                        vib[c].push (c == 0 ? dl : dr);
                        (c == 0 ? wl : wr) = vib[c].read (1.f + A * u[c]);
                    }
                }
            }
            ch[0][i] = (dl + m * (wl - dl)) * g;
            ch[1][i] = (dr + m * (wr - dr)) * g;
            lfoNow.store (u[0]);
            phaseNow.store ((float) (base + phOff - std::floor (base + phOff)));
        }
    }

    std::unique_ptr<juce::Component> createDisplay() override;
    std::atomic<float> lfoNow { 0.5f }, phaseNow { 0 };
    float previewWave (float ph) { const int s = (int) p (iShape); if (s >= 6) return 0.5f + 0.35f * std::sin (dsp::kTwoPi * ph * 2.f) * std::cos (dsp::kTwoPi * ph); return waveStatic (s, ph); }
    static float waveStatic (int shape, float ph)
    {
        switch (shape)
        {
            case 0: return 0.5f + 0.5f * std::sin (dsp::kTwoPi * ph - dsp::kPi * 0.5f);
            case 1: return ph < 0.5f ? ph * 2.f : 2.f - ph * 2.f;
            case 2: return ph;
            case 3: return 1.f - ph;
            case 4: return ph < 0.5f ? 1.f : 0.f;
            default: return 1.f - std::exp (-ph * 7.f) * (1.f - ph);
        }
    }

private:
    int iShape, iTarget, iRate, iDepth, iSmooth, iStereo, iCut, iMix, iOut, iSync, iHz, iPhase, iReso, iRange, iSweep, iHalf;
    double fs = 48000, freePh = 0; juce::int64 clock = 0;
    float slew[2] { 0.5f, 0.5f };
    juce::int64 lastCycle[2] { -1, -1 };
    float rnd[2][2] { { 0.5f, 0.5f }, { 0.5f, 0.5f } };
    Svf svf[2];
    dsp::DelayLine vib[2];
    dsp::Rng rng { 99 };
    juce::SmoothedValue<float> mixSm, outSm, depthSm;
};

class PulseScreen : public juce::Component, private juce::Timer
{
public:
    explicit PulseScreen (PulseProcessor& p) : proc (p) { startTimerHz (40); setInterceptsMouseClicks (false, false); }
    void timerCallback() override { repaint(); }
    void paint (juce::Graphics& g) override
    {
        const juce::Colour acc (proc.info.palette.accent), alt (proc.info.palette.ledAlt);
        ui::drawScreen (g, getLocalBounds().toFloat(), acc);
        auto r = getLocalBounds().reduced (16, 12);
        auto left = r.removeFromLeft (160);
        const char* tg[] = { "VOLUME", "FILTER", "PAN", "PITCH" };
        g.setFont (ui::font (ui::Face::Mono, 11.f, 0.08f));
        g.setColour (acc.withAlpha (0.7f));
        g.drawText ("TARGET", left.removeFromTop (16), juce::Justification::centredLeft);
        g.setFont (ui::font (ui::Face::Mono, 24.f));
        g.setColour (acc);
        g.drawText (tg[juce::jlimit (0, 3, (int) proc.p (proc.idx ("target")))], left.removeFromTop (34), juce::Justification::centredLeft);
        auto bar = left.removeFromTop (10).toFloat();
        g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (bar, 3.f);
        g.setColour (alt); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * proc.lfoNow.load()), 3.f);

        auto gr = r.toFloat().reduced (8.f, 4.f);
        juce::Path pth;
        for (int k = 0; k <= 200; ++k)
        {
            const float ph = (float) k / 200.f * 2.f;   // two cycles
            const float v = proc.previewWave (ph - std::floor (ph));
            const float x = gr.getX() + gr.getWidth() * (float) k / 200.f, y = gr.getBottom() - v * gr.getHeight();
            if (k == 0) pth.startNewSubPath (x, y); else pth.lineTo (x, y);
        }
        g.setColour (acc.withAlpha (0.2f));
        g.strokePath (pth, juce::PathStrokeType (5.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (acc);
        g.strokePath (pth, juce::PathStrokeType (2.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float ph = proc.phaseNow.load();
        const float x = gr.getX() + gr.getWidth() * ph * 0.5f, y = gr.getBottom() - proc.lfoNow.load() * gr.getHeight();
        g.setColour (alt.withAlpha (0.3f)); g.fillEllipse (x - 9.f, y - 9.f, 18.f, 18.f);
        g.setColour (alt); g.fillEllipse (x - 5.f, y - 5.f, 10.f, 10.f);
    }
private:
    PulseProcessor& proc;
};

std::unique_ptr<juce::Component> PulseProcessor::createDisplay() { return std::make_unique<PulseScreen> (*this); }
} // namespace

juce::AudioProcessor* createPulse() { return new PulseProcessor(); }
} // namespace fup
