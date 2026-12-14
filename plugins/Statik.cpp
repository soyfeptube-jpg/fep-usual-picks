// STATIK - radio / walkie / phone / megaphone voice (same family as SQUAWK, pedal-pack version).
#include "FupEditor.h"
#include "dsp/Dsp.h"
#include <map>
#include <complex>

namespace fup
{
namespace
{
Info statikInfo()
{
    Info i;
    i.name = "STATIK";
    i.tagline = "radio & lo-fi voice";
    i.palette = { 0xff2c72bd, 0xff0e3a75, 0xff2ad4ff, 0xffffa31a };
    i.params = {
        fparam ("drive",   "Dirt",    0.f, 1.f, 0.f, "%", "DIRT - grit and distortion, like a cheap overdriven mic."),
        fparam ("noise",   "Static",  0.f, 1.f, 0.f, "%", "STATIC - radio hiss and crackle."),
        fparam ("squelch", "Squelch", 0.f, 1.f, 0.f, "%", "SQUELCH - the burst of noise when the radio opens and closes."),
        fparam ("mix",     "Mix",     0.f, 1.f, 1.f, "%", "MIX - blend between your clean voice (0%) and the radio voice (100%)."),
        fparam ("amount",  "Amount",  0.f, 1.f, 1.f, "%", "AMOUNT - one knob for the whole effect. 0% = clean, 100% = the full preset."),
        fparam ("out",     "Volume",  -24.f, 12.f, 0.f, "dB", "VOLUME - output level."),
        fparam ("in",      "Input",   -24.f, 24.f, 0.f, "dB", "INPUT - level into the effect. More input = more grit."),
        fparam ("hpf",     "Low Cut", 20.f, 1500.f, 20.f, "Hz", "LOW CUT - removes bass. Higher = thinner, more 'telephone'.", 0.4f),
        fparam ("lpf",     "High Cut", 1000.f, 20000.f, 20000.f, "Hz", "HIGH CUT - removes treble. Lower = more muffled.", 0.4f),
        fparam ("peakf",   "Honk Freq", 500.f, 4000.f, 1800.f, "Hz", "HONK FREQ - pitch of the nasal mic resonance.", 0.5f),
        fparam ("peakg",   "Honk",    0.f, 15.f, 0.f, "dB", "HONK - how strong the nasal resonance is."),
        fparam ("bits",    "Bits",    3.f, 16.f, 16.f, "", "BITS - lower = crunchier digital lo-fi.", 1.f, 1.f),
        fparam ("rate",    "Crush",   1.f, 32.f, 1.f, "x", "CRUSH - sample-rate reduction. Higher = more robotic.", 0.5f, 1.f),
        fparam ("comp",    "Squash",  0.f, 1.f, 0.f, "%", "SQUASH - heavy compression that flattens the dynamics."),
        fparam ("wobble",  "Fade",    0.f, 1.f, 0.f, "%", "FADE - the signal drifts in and out like a far-away station."),
        bparam ("mono",    "Mono", false, "MONO - sums your voice to mono like a real radio."),
        bparam ("beep",    "Roger Beep", false, "ROGER BEEP - a beep when you stop talking, like a walkie-talkie."),
    };
    i.layout.knobs = { "drive", "noise", "squelch", "mix", "amount", "out" };
    i.layout.selectors = { "mono" };
    i.layout.techKnobs = { "in", "hpf", "lpf", "peakf", "peakg", "bits", "rate", "comp", "wobble" };
    i.layout.footId = "beep"; i.layout.footLabel = "ROGER BEEP";
    i.layout.displayH = 110;
    auto P = [] (const char* n, Category c, float hpf, float lpf, float pf, float pg, float drive, float bits, float rate,
                 float comp, float noise, float sq, float beep, float wob, float mono, float mix, float out)
    {
        return Preset { n, c, { { "hpf", hpf }, { "lpf", lpf }, { "peakf", pf }, { "peakg", pg }, { "drive", drive }, { "bits", bits },
                                { "rate", rate }, { "comp", comp }, { "noise", noise }, { "squelch", sq }, { "beep", beep },
                                { "wobble", wob }, { "mono", mono }, { "mix", mix }, { "out", out } } };
    };
    i.presets = {
        P ("Walkie",          Factory, 350, 3200, 1800, 6, 0.25f, 12, 2, 0.4f, 0.25f, 0.6f, 0, 0.10f, 1, 1.00f, -3),
        P ("Over And Out",    Factory, 380, 3000, 1900, 7, 0.30f, 12, 2, 0.5f, 0.25f, 0.8f, 1, 0.10f, 1, 1.00f, 0),
        P ("AM Radio",        Factory, 220, 4200, 1100, 5, 0.20f, 16, 1, 0.5f, 0.08f, 0.0f, 0, 0.04f, 1, 1.00f, 0),
        P ("Phone Line",      Factory, 300, 3400, 1500, 4, 0.10f, 14, 1, 0.5f, 0.05f, 0.0f, 0, 0.05f, 1, 1.00f, 0),
        P ("Megaphone",       Factory, 500, 3800, 1600, 10, 0.70f, 12, 1, 0.8f, 0.10f, 0.0f, 0, 0.00f, 1, 1.00f, -3),
        P ("Tape Memo",       Factory, 150, 5200, 800, 3, 0.30f, 12, 2, 0.6f, 0.15f, 0.0f, 0, 0.30f, 0, 1.00f, 0),
        P ("Control Tower",   Factory, 420, 2900, 2200, 9, 0.40f, 10, 3, 0.7f, 0.35f, 0.9f, 1, 0.15f, 1, 1.00f, 0),
        P ("Toy Robot",       Factory, 300, 2800, 1500, 8, 0.60f, 6, 8, 0.5f, 0.40f, 0.4f, 0, 0.50f, 1, 1.00f, -2),
        P ("Deep Space",      Factory, 600, 2600, 2500, 7, 0.30f, 8, 4, 0.6f, 0.50f, 0.9f, 1, 0.60f, 1, 1.00f, -1),
        P ("Clean",           Factory,  20, 20000, 1800, 0, 0.00f, 16, 1, 0.0f, 0.00f, 0.0f, 0, 0.00f, 0, 1.00f, 0),
        P ("Fep Gorilla Mic", FepsPicks, 380, 3600, 1700, 8, 0.55f, 12, 1, 0.7f, 0.12f, 0.3f, 0, 0.05f, 1, 1.00f, -1),
        P ("Fep Backseat",    FepsPicks, 260, 4500, 1200, 5, 0.25f, 14, 1, 0.5f, 0.06f, 0.0f, 0, 0.10f, 0, 0.60f, 0),
        P ("Fep Night Shift", FepsPicks, 450, 3000, 2000, 8, 0.35f, 10, 2, 0.6f, 0.30f, 0.7f, 1, 0.20f, 1, 1.00f, 0),
    };
    return i;
}

class StatikProcessor : public Processor
{
public:
    StatikProcessor() : Processor (statikInfo())
    {
        for (const char* id : { "drive", "noise", "squelch", "mix", "amount", "out", "in", "hpf", "lpf", "peakf", "peakg",
                                "bits", "rate", "comp", "wobble", "mono", "beep" })
            ix[id] = idx (id);
    }
    float P (const char* id) const { return p (ix.at (id)); }

    void prepareFx (double sr, int) override
    {
        fs = sr;
        gainSm.reset (sr, 0.03); mixSm.reset (sr, 0.03); outSm.reset (sr, 0.03);
        atkDet = 1.f - std::exp (-1.f / (float) (sr * 0.002));
        relDet = 1.f - std::exp (-1.f / (float) (sr * 0.050));
        compAtk = 1.f - std::exp (-1.f / (float) (sr * 0.003));
        compRel = 1.f - std::exp (-1.f / (float) (sr * 0.120));
        burstDecay = std::exp (-1.f / (float) (sr * 0.030));
        holdSamples = (int) (0.18 * sr);
        beepLen = (int) (0.12 * sr);
    }

    void resetFx() override
    {
        for (int c = 0; c < 2; ++c) { hp[c][0].reset(); hp[c][1].reset(); lp[c][0].reset(); lp[c][1].reset(); pk[c].reset(); hissHP[c].reset(); holdVal[c] = 0; holdCnt[c] = 0; }
        env = compEnv = burstGain = hissGate = beepPhase = wobPh1 = wobPh2 = 0.f;
        holdCount = beepLeft = 0; gateOpen = false;
        gainSm.setCurrentAndTargetValue (dsp::dbToGain (P ("in")));
        mixSm.setCurrentAndTargetValue (P ("mix"));
        outSm.setCurrentAndTargetValue (dsp::dbToGain (P ("out")));
    }

    void processFx (juce::AudioBuffer<float>& buf, int n, juce::MidiBuffer&) override
    {
        const float amt = P ("amount");
        auto lerpLog = [amt] (float a, float b) { return a * std::pow (b / a, amt); };
        const float hpfF = lerpLog (20.f, P ("hpf")), lpfF = lerpLog (20000.f, P ("lpf"));
        const float peakG = P ("peakg") * amt, drive = P ("drive") * amt;
        const float bits = 16.f + (P ("bits") - 16.f) * amt;
        const int rateI = (int) std::round (1.f + (P ("rate") - 1.f) * amt);
        const float comp = P ("comp") * amt, noise = P ("noise") * amt, squelch = P ("squelch") * amt, wobble = P ("wobble") * amt;
        const bool beep = P ("beep") > 0.5f, mono = P ("mono") > 0.5f;
        gainSm.setTargetValue (dsp::dbToGain (P ("in")));
        mixSm.setTargetValue (P ("mix"));
        outSm.setTargetValue (dsp::dbToGain (P ("out")));

        const bool useHP = hpfF > 25.f, useLP = lpfF < 19000.f, usePeak = peakG > 0.05f, useDrive = drive > 0.001f;
        const bool useBits = bits < 15.9f, useRate = rateI > 1, useComp = comp > 0.001f;
        for (int c = 0; c < 2; ++c)
        {
            hp[c][0].highPass (fs, hpfF); hp[c][1].highPass (fs, hpfF);
            lp[c][0].lowPass (fs, lpfF); lp[c][1].lowPass (fs, lpfF);
            pk[c].peak (fs, P ("peakf"), 0.9, peakG);
            hissHP[c].highPass (fs, 1200.0);
        }
        const float gDrive = 1.f + drive * 24.f, normDrive = 1.f / std::pow (gDrive, 0.4f);
        const float levels = std::pow (2.f, bits - 1.f);
        const float compThr = -6.f - comp * 30.f, compRatio = 1.f + comp * 11.f, compMk = -compThr * (1.f - 1.f / compRatio) * 0.5f;
        const float fade = 0.005f * (float) fs;
        float* d[2] = { buf.getWritePointer (0), buf.getWritePointer (1) };
        const int chans = mono ? 1 : 2;

        for (int s = 0; s < n; ++s)
        {
            const float gin = gainSm.getNextValue(), mixV = mixSm.getNextValue(), outV = outSm.getNextValue();
            const float dry[2] = { d[0][s], d[1][s] };
            float x[2] = { 0.f, 0.f };
            if (mono) x[0] = 0.5f * (dry[0] + dry[1]) * gin;
            else { x[0] = dry[0] * gin; x[1] = dry[1] * gin; }

            float lvl = 0.f;
            for (int c = 0; c < chans; ++c) lvl = juce::jmax (lvl, std::abs (x[c]));
            env += (lvl > env ? atkDet : relDet) * (lvl - env);
            if (! gateOpen)
            {
                if (env > 0.01f) { gateOpen = true; holdCount = 0; burstGain = juce::jmax (burstGain, 0.10f * squelch); }
            }
            else if (env < 0.006f)
            {
                if (++holdCount > holdSamples)
                {
                    gateOpen = false;
                    burstGain = juce::jmax (burstGain, 0.35f * squelch);
                    if (beep) beepLeft = beepLen;
                }
            }
            else holdCount = 0;

            float w[2] = { 0.f, 0.f };
            for (int c = 0; c < chans; ++c)
            {
                float y = x[c];
                if (useHP) y = hp[c][1].process (hp[c][0].process (y));
                if (usePeak) y = pk[c].process (y);
                if (useDrive) y = std::tanh (gDrive * y) * normDrive;
                if (useBits) y = std::floor (y * levels + 0.5f) / levels;
                if (useRate) { if (holdCnt[c] == 0) holdVal[c] = y; if (++holdCnt[c] >= rateI) holdCnt[c] = 0; y = holdVal[c]; }
                w[c] = y;
            }
            if (useComp)
            {
                float pkv = 0.f;
                for (int c = 0; c < chans; ++c) pkv = juce::jmax (pkv, std::abs (w[c]));
                compEnv += (pkv > compEnv ? compAtk : compRel) * (pkv - compEnv);
                const float over = 20.f * std::log10 (juce::jmax (compEnv, 1.0e-5f)) - compThr;
                const float g = dsp::dbToGain ((over > 0.f ? -over * (1.f - 1.f / compRatio) : 0.f) + compMk);
                for (int c = 0; c < chans; ++c) w[c] *= g;
            }
            hissGate += 0.003f * (((squelch > 0.001f) ? (gateOpen ? 1.f : 0.f) : 1.f) - hissGate);
            burstGain *= burstDecay;
            float beepS = 0.f;
            if (beepLeft > 0)
            {
                const float pos = (float) (beepLen - beepLeft);
                beepS = 0.18f * std::sin (beepPhase) * juce::jmin (1.f, juce::jmin (pos, (float) beepLeft) / fade);
                beepPhase += dsp::kTwoPi * 1600.f / (float) fs;
                if (beepPhase > dsp::kTwoPi) beepPhase -= dsp::kTwoPi;
                --beepLeft;
            }
            for (int c = 0; c < chans; ++c)
            {
                const float hiss = hissHP[c].process (rng.next());
                float add = hiss * noise * 0.08f * hissGate + hiss * burstGain + beepS;
                if (noise > 0.001f && rng.uni() < noise * 0.0006f) add += rng.next() * 0.3f * noise;
                w[c] += add;
                if (useLP) w[c] = lp[c][1].process (lp[c][0].process (w[c]));
            }
            float wob = 1.f;
            if (wobble > 0.001f)
            {
                wobPh1 += dsp::kTwoPi * 0.7f / (float) fs; if (wobPh1 > dsp::kTwoPi) wobPh1 -= dsp::kTwoPi;
                wobPh2 += dsp::kTwoPi * 1.9f / (float) fs; if (wobPh2 > dsp::kTwoPi) wobPh2 -= dsp::kTwoPi;
                wob = 1.f - wobble * (0.35f * (0.5f + 0.5f * std::sin (wobPh1)) + 0.25f * (0.5f + 0.5f * std::sin (wobPh2)));
            }
            for (int c = 0; c < 2; ++c)
            {
                const float wet = (mono ? w[0] : w[c]) * wob;
                d[c][s] = (dry[c] * (1.f - mixV) + wet * mixV) * outV;
            }
        }
        tx.store (gateOpen);
    }

    std::unique_ptr<juce::Component> createDisplay() override;
    std::atomic<bool> tx { false };
    double fs = 48000;

private:
    std::map<std::string, int> ix;
    juce::SmoothedValue<float> gainSm, mixSm, outSm;
    dsp::Biquad hp[2][2], lp[2][2], pk[2], hissHP[2];
    float holdVal[2] {}; int holdCnt[2] {};
    float env = 0, compEnv = 0, burstGain = 0, hissGate = 0, beepPhase = 0, wobPh1 = 0, wobPh2 = 0;
    int holdCount = 0, beepLeft = 0, holdSamples = 0, beepLen = 0;
    bool gateOpen = false;
    float atkDet = 0, relDet = 0, compAtk = 0, compRel = 0, burstDecay = 0;
    dsp::Rng rng;
};

// Screen: frequency response of the radio band + TX light
class StatikScreen : public juce::Component, private juce::Timer
{
public:
    explicit StatikScreen (StatikProcessor& p) : proc (p) { startTimerHz (20); setInterceptsMouseClicks (false, false); }
    void timerCallback() override { repaint(); }
    void paint (juce::Graphics& g) override
    {
        const juce::Colour acc (proc.info.palette.accent);
        ui::drawScreen (g, getLocalBounds().toFloat(), acc);
        auto r = getLocalBounds().reduced (16, 12);
        auto left = r.removeFromLeft (120);
        const bool tx = proc.tx.load();
        g.setFont (ui::font (ui::Face::Mono, 11.f, 0.1f));
        g.setColour (acc.withAlpha (0.7f));
        g.drawText ("SIGNAL", left.removeFromTop (16), juce::Justification::centredLeft);
        auto led = left.removeFromTop (44);
        const auto red = juce::Colour (0xffff4a3d);
        if (tx) { g.setColour (red.withAlpha (0.3f)); g.fillEllipse (led.getX() - 2.f, (float) led.getCentreY() - 13.f, 26.f, 26.f); }
        g.setColour (tx ? red : red.withMultipliedBrightness (0.3f));
        g.fillEllipse ((float) led.getX() + 4.f, (float) led.getCentreY() - 7.f, 14.f, 14.f);
        g.setFont (ui::font (ui::Face::Mono, 22.f));
        g.setColour (tx ? acc : acc.withAlpha (0.3f));
        g.drawText (tx ? "TX" : "RX", led.withTrimmedLeft (30), juce::Justification::centredLeft);

        // band response (what the radio lets through)
        auto gr = r.toFloat();
        const float amt = proc.P ("amount");
        dsp::Biquad h, l, pk;
        const double fs = proc.fs;
        h.highPass (fs, 20.0 * std::pow (proc.P ("hpf") / 20.0, (double) amt));
        l.lowPass (fs, 20000.0 * std::pow (proc.P ("lpf") / 20000.0, (double) amt));
        pk.peak (fs, proc.P ("peakf"), 0.9, proc.P ("peakg") * amt);
        juce::Path path;
        for (int k = 0; k <= 120; ++k)
        {
            const double f = 30.0 * std::pow (18000.0 / 30.0, k / 120.0);
            const double db = mag (h, f, fs) * 2 + mag (l, f, fs) * 2 + mag (pk, f, fs);
            const float x = gr.getX() + gr.getWidth() * (float) k / 120.f;
            const float y = gr.getY() + gr.getHeight() * (float) juce::jlimit (0.0, 1.0, (18.0 - db) / 54.0);
            if (k == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        juce::Path fill (path);
        fill.lineTo (gr.getRight(), gr.getBottom()); fill.lineTo (gr.getX(), gr.getBottom()); fill.closeSubPath();
        g.setColour (acc.withAlpha (0.12f)); g.fillPath (fill);
        g.setColour (acc); g.strokePath (path, juce::PathStrokeType (2.f));
        g.setFont (ui::font (ui::Face::Mono, 10.f));
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        for (auto [f, t] : { std::pair<double, const char*> { 100, "100" }, { 1000, "1k" }, { 10000, "10k" } })
        {
            const float x = gr.getX() + gr.getWidth() * (float) (std::log (f / 30.0) / std::log (18000.0 / 30.0));
            g.fillRect (x, gr.getY(), 1.f, gr.getHeight() - 14.f);
            g.drawText (t, juce::Rectangle<float> (x - 20.f, gr.getBottom() - 12.f, 40.f, 12.f).toNearestInt(), juce::Justification::centred);
        }
    }
    static double mag (const dsp::Biquad& b, double f, double fs)
    {
        const std::complex<double> z = std::polar (1.0, -2.0 * juce::MathConstants<double>::pi * f / fs);
        const auto num = (double) b.b0 + (double) b.b1 * z + (double) b.b2 * z * z;
        const auto den = 1.0 + (double) b.a1 * z + (double) b.a2 * z * z;
        return 20.0 * std::log10 (std::max (1e-9, std::abs (num / den)));
    }
private:
    StatikProcessor& proc;
};

std::unique_ptr<juce::Component> StatikProcessor::createDisplay() { return std::make_unique<StatikScreen> (*this); }
} // namespace

juce::AudioProcessor* createStatik() { return new StatikProcessor(); }
} // namespace fup
