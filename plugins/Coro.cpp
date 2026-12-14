// CORO - turns one voice (or synth) into a choir, a stadium crowd or a kids' choir.
#include "FupEditor.h"
#include "dsp/Pitch.h"
#include "dsp/Reverb.h"

namespace fup
{
namespace
{
Info coroInfo()
{
    Info i;
    i.name = "CORO";
    i.tagline = "choir & crowd maker";
    i.palette = { 0xff3b3f2a, 0xff171a10, 0xffd8f25c, 0xff7ad1ff };
    i.params = {
        cparam ("source", "Source", "Voice|Synth", 0, "SOURCE - Voice for singing/talking (one note at a time). Synth for chords, pads and instruments."),
        cparam ("mode", "Mode", "Choir|Stadium|Kids", 0, "MODE - Choir = church/gospel group, Stadium = a crowd singing in the stands, Kids = children's choir."),
        fparam ("voices", "Voices", 2.f, 16.f, 8.f, "", "VOICES - how many singers.", 1.f, 1.f),
        fparam ("spread", "Spread", 0.f, 1.f, 0.7f, "%", "SPREAD - how wide the group sounds in stereo."),
        fparam ("loose", "Loose", 0.f, 1.f, 0.4f, "%", "LOOSE - how un-tight the singers are (timing and tuning). Higher = more real, less 'effect'."),
        fparam ("air", "Air", 0.f, 1.f, 0.35f, "%", "AIR - room / hall around the group."),
        fparam ("mix", "Mix", 0.f, 1.f, 0.8f, "%", "MIX - blend between your original (0%) and the group (100%)."),
        fparam ("out", "Volume", -24.f, 12.f, 0.f, "dB", "VOLUME - output level."),
        fparam ("low", "Low Octave", 0.f, 1.f, 0.f, "%", "LOW OCTAVE - adds singers one octave below."),
        fparam ("high", "High Octave", 0.f, 1.f, 0.f, "%", "HIGH OCTAVE - adds singers one octave above."),
        fparam ("formant", "Formant", 0.7f, 1.4f, 1.f, "x", "FORMANT - character of the singers. Below 1 = bigger/deeper bodies, above 1 = smaller/brighter."),
        fparam ("detune", "Detune", 0.f, 40.f, 12.f, "ct", "DETUNE - how far each singer drifts from the note, in cents."),
        fparam ("delay", "Spread Time", 5.f, 120.f, 35.f, "ms", "SPREAD TIME - how late the slowest singer comes in."),
        fparam ("vibrato", "Vibrato", 0.f, 1.f, 0.3f, "%", "VIBRATO - natural vibrato on each singer."),
        fparam ("tone", "Tone", 2000.f, 20000.f, 12000.f, "Hz", "TONE - high cut of the group. Lower = warmer, farther away.", 0.4f),
        fparam ("room", "Room Size", 0.f, 1.f, 0.6f, "%", "ROOM SIZE - size of the space around the group."),
        bparam ("big", "Big", false, "BIG - instantly a bigger group: adds low and high octave singers and more room."),
    };
    i.layout.knobs = { "voices", "spread", "loose", "air", "mix", "out" };
    i.layout.selectors = { "source", "mode" };
    i.layout.techKnobs = { "low", "high", "formant", "detune", "delay", "vibrato", "tone", "room" };
    i.layout.footId = "big"; i.layout.footLabel = "BIG";
    i.layout.displayH = 110;
    i.presets = {
        { "Gospel Choir",      Factory, { { "mode", 0 }, { "voices", 10 }, { "low", 0.35f }, { "air", 0.4f } } },
        { "Small Group",       Factory, { { "mode", 0 }, { "voices", 4 }, { "spread", 0.5f }, { "loose", 0.3f }, { "air", 0.2f }, { "mix", 0.6f }, { "out", 3 } } },
        { "Cathedral",         Factory, { { "mode", 0 }, { "voices", 14 }, { "air", 0.75f }, { "room", 0.95f }, { "tone", 8000 }, { "low", 0.3f }, { "high", 0.2f }, { "out", -5 } } },
        { "Stadium Chant",     Factory, { { "mode", 1 }, { "voices", 16 }, { "loose", 0.8f }, { "air", 0.5f }, { "mix", 1 } } },
        { "Terrace Anthem",    Factory, { { "mode", 1 }, { "voices", 16 }, { "loose", 0.65f }, { "low", 0.4f }, { "air", 0.45f }, { "mix", 0.9f } } },
        { "Away End",          Factory, { { "mode", 1 }, { "voices", 12 }, { "loose", 0.9f }, { "air", 0.6f }, { "tone", 6000 } } },
        { "Kids Choir",        Factory, { { "mode", 2 }, { "voices", 10 }, { "loose", 0.45f }, { "air", 0.35f } } },
        { "School Hall",       Factory, { { "mode", 2 }, { "voices", 14 }, { "loose", 0.6f }, { "air", 0.55f }, { "room", 0.5f } } },
        { "Synth Ensemble",    Factory, { { "source", 1 }, { "voices", 6 }, { "loose", 0.3f }, { "detune", 15 }, { "air", 0.3f } } },
        { "Synth Octaves",     Factory, { { "source", 1 }, { "voices", 6 }, { "low", 0.6f }, { "high", 0.4f }, { "air", 0.35f } } },
        { "Fep Angels",        FepsPicks, { { "mode", 0 }, { "voices", 12 }, { "high", 0.45f }, { "formant", 1.06f }, { "air", 0.6f }, { "tone", 15000 } } },
        { "Fep Cancha",        FepsPicks, { { "mode", 1 }, { "voices", 16 }, { "loose", 0.85f }, { "low", 0.3f }, { "air", 0.55f }, { "mix", 1 }, { "out", 1 } } },
        { "Fep Nenes",         FepsPicks, { { "mode", 2 }, { "voices", 12 }, { "loose", 0.55f }, { "air", 0.4f }, { "mix", 0.9f } } },
        { "Fep Pad Choir",     FepsPicks, { { "source", 1 }, { "voices", 8 }, { "detune", 22 }, { "low", 0.3f }, { "air", 0.7f }, { "room", 0.85f } } },
    };
    return i;
}

class CoroProcessor : public Processor
{
public:
    static constexpr int kMain = 16, kLayer = 2, kTotal = kMain + 2 * kLayer;

    CoroProcessor() : Processor (coroInfo())
    {
        iSource = idx ("source"); iMode = idx ("mode"); iVoices = idx ("voices"); iSpread = idx ("spread"); iLoose = idx ("loose");
        iAir = idx ("air"); iMix = idx ("mix"); iOut = idx ("out"); iLow = idx ("low"); iHigh = idx ("high"); iFormant = idx ("formant");
        iDetune = idx ("detune"); iDelay = idx ("delay"); iVib = idx ("vibrato"); iTone = idx ("tone"); iRoom = idx ("room"); iBig = idx ("big");
        for (auto& l : levels) l.store (0.f);
    }

    void prepareFx (double sr, int) override
    {
        fs = sr;
        tracker.prepare (sr, 75.f, 1100.f);
        L = dsp::PsolaVoice::latencyFor ((float) (sr / 75.0), 2.f);
        ring.prepare (L * 4 + 8192);
        for (auto& d : dryRing) d.prepare (L * 2 + 8192);
        for (auto& c : crowdBp) c.bandPass (sr, 1400.0, 0.6);
        dsp::Rng r (1234);
        for (int v = 0; v < kTotal; ++v)
        {
            auto& s = vs[v];
            s.psola.prepare (L, sr);
            s.grain.prepare (sr, 45.f + 10.f * r.uni());
            s.dly.prepare ((int) (sr * 0.4));
            s.delayRand = 0.15f + 0.85f * r.uni();
            s.detRand = r.next();
            s.panRand = (v % 2 ? 1.f : -1.f) * (0.25f + 0.75f * r.uni());
            s.vibRate = 4.6f + 1.6f * r.uni();
            s.vibPh = dsp::kTwoPi * r.uni();
            s.wobRate = 0.08f + 0.3f * r.uni();
            s.wobPh = dsp::kTwoPi * r.uni();
            s.formRand = r.next();
            s.timingRand = r.uni();
        }
        verb.prepare (sr);
        pre.prepare ((int) (sr * 0.5));
        slap.prepare ((int) (sr * 0.5));
        setFxLatency (L);
        mixSm.reset (sr, 0.05); outSm.reset (sr, 0.05);
        for (auto& c : lpOut) c.reset();
        for (auto& c : hpOut) c.reset();
        for (auto& g : layerGain) g.reset (sr, 0.05);
        voiceGainSm.reset (sr, 0.08);
    }

    void resetFx() override
    {
        tracker.reset(); ring.reset();
        for (auto& d : dryRing) d.reset();
        for (auto& c : crowdBp) c.reset();
        for (auto& s : vs) { s.psola.reset(); s.grain.reset(); s.dly.reset(); }
        verb.reset(); pre.reset(); slap.reset();
        crowdEnv = 0;
        mixSm.setCurrentAndTargetValue (p (iMix));
        outSm.setCurrentAndTargetValue (dsp::dbToGain (p (iOut)));
    }

    void processFx (juce::AudioBuffer<float>& b, int n, juce::MidiBuffer&) override
    {
        const bool synth = p (iSource) > 0.5f;
        const int mode = (int) p (iMode);
        const int N = juce::jlimit (2, kMain, (int) p (iVoices));
        const bool big = p (iBig) > 0.5f;
        const float spread = p (iSpread), loose = p (iLoose), air = juce::jmin (1.f, p (iAir) + (big ? 0.2f : 0.f)), vibAmt = p (iVib);
        // mode character
        float detMul = 1, dlyMul = 1, vibMul = 1, form = p (iFormant), pitch = 0, decay = 3.2f, preMs = 20, hpHz = 110, slapAmt = 0, crowd = 0;
        float tone = p (iTone);
        if (mode == 1) { detMul = 2.3f; dlyMul = 2.4f; vibMul = 0.35f; decay = 4.8f; preMs = 70; hpHz = 220; slapAmt = 0.35f; crowd = 0.5f; tone = juce::jmin (tone, 9000.f); }
        if (mode == 2) { detMul = 0.8f; dlyMul = 0.8f; vibMul = 0.6f; form *= 1.22f; pitch = 12; decay = 1.9f; preMs = 12; hpHz = 260; }
        const float detune = p (iDetune) * detMul * (0.4f + 0.6f * loose + (mode == 1 ? 0.3f : 0.f));
        const float maxDelay = p (iDelay) * dlyMul * (0.35f + 0.65f * loose) * 0.001f * (float) fs;
        verb.setParams (0.25f + 0.75f * p (iRoom), decay * (0.4f + 0.8f * p (iRoom)), mode == 2 ? 9000.f : 6500.f, 0.5f, 0.7f, 0.75f);
        for (int c = 0; c < 2; ++c) { lpOut[c].lowPass (fs, tone, 0.7071); hpOut[c].highPass (fs, hpHz, 0.7071); }
        mixSm.setTargetValue (p (iMix));
        outSm.setTargetValue (dsp::dbToGain (p (iOut)));
        const float lowG = juce::jmax (p (iLow), big ? 0.45f : 0.f), highG = juce::jmax (p (iHigh), big ? 0.3f : 0.f);
        layerGain[0].setTargetValue (lowG);
        layerGain[1].setTargetValue (highG);
        voiceGainSm.setTargetValue (1.f / std::sqrt ((float) N + 2.f * (lowG + highG)));
        const int preD = (int) (preMs * 0.001f * (float) fs);
        const int slapD = (int) (0.23 * fs);

        float* l = b.getWritePointer (0); float* r = b.getWritePointer (1);
        float lv[kTotal] {};
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.5f * (l[i] + r[i]);
            ring.push (x);
            if (! synth) tracker.push (x);
            const int64_t now = ring.w - 1;
            const float per = synth ? 0.f : tracker.period();
            const float inDel = synth ? ring.at (now - L) : 0.f;

            float sl = 0, sr = 0;
            const float vg = voiceGainSm.getNextValue();
            const float lg[2] = { layerGain[0].getNextValue(), layerGain[1].getNextValue() };
            for (int v = 0; v < kTotal; ++v)
            {
                float g = 1.f, oct = 0.f;
                if (v < kMain) { if (v >= N) continue; }
                else { const int layer = (v - kMain) / kLayer; g = lg[layer]; if (g < 0.001f) continue; oct = layer == 0 ? -12.f : 12.f; }
                auto& s = vs[v];
                s.vibPh += dsp::kTwoPi * s.vibRate / (float) fs; if (s.vibPh > dsp::kTwoPi) s.vibPh -= dsp::kTwoPi;
                s.wobPh += dsp::kTwoPi * s.wobRate / (float) fs; if (s.wobPh > dsp::kTwoPi) s.wobPh -= dsp::kTwoPi;
                const float semis = pitch + oct + (s.detRand * detune + 0.18f * vibAmt * vibMul * 100.f * std::sin (s.vibPh)) * 0.01f
                                  + 0.05f * loose * std::sin (s.wobPh * 1.7f);
                const float ratio = std::pow (2.f, semis / 12.f);
                float y;
                if (synth) { s.grain.ratio = ratio; y = s.grain.process (inDel); }
                else y = s.psola.process (ring, now, per, ratio, juce::jlimit (0.5f, 2.f, form * (1.f + 0.06f * s.formRand)));
                s.dly.push (y);
                const float d = (v == 0 && mode != 1) ? 0.f : maxDelay * s.delayRand * (1.f + 0.2f * std::sin (s.wobPh));
                y = s.dly.read (d) * g;
                const float pan = s.panRand * spread;
                sl += y * std::sqrt (0.5f * (1.f - pan));
                sr += y * std::sqrt (0.5f * (1.f + pan));
                lv[v] = juce::jmax (lv[v], std::abs (y));
            }
            const float mg = mode == 2 ? 3.2f : 1.4142f;   // kids voices are thinner after the octave jump
            sl *= vg * mg; sr *= vg * mg;
            // stadium: crowd roar that follows the singing
            if (crowd > 0)
            {
                const float e = std::abs (x);
                crowdEnv += (e > crowdEnv ? 0.002f : 0.0002f) * (e - crowdEnv);
                const float nl = crowdBp[0].process (rng.next()), nr = crowdBp[1].process (rng.next());
                sl += nl * crowdEnv * crowd * 0.9f; sr += nr * crowdEnv * crowd * 0.9f;
            }
            sl = lpOut[0].process (hpOut[0].process (sl));
            sr = lpOut[1].process (hpOut[1].process (sr));
            // room
            pre.push (0.5f * (sl + sr));
            const float pin = pre.tap (preD);
            slap.push (pin);
            const float sIn = pin + slapAmt * slap.tap (slapD);
            float vl, vr;
            verb.process (sIn, sIn, vl, vr);
            const float wl = sl + air * 0.8f * vl, wr = sr + air * 0.8f * vr;
            const float m = mixSm.getNextValue(), og = outSm.getNextValue();
            l[i] = ((1.f - m) * delayedDry (0, l[i]) + m * wl) * og;
            r[i] = ((1.f - m) * delayedDry (1, r[i]) + m * wr) * og;
        }
        for (int v = 0; v < kTotal; ++v) levels[(size_t) v].store (juce::jmax (lv[v], levels[(size_t) v].load() * 0.85f));
    }

    std::unique_ptr<juce::Component> createDisplay() override;
    std::array<std::atomic<float>, kTotal> levels;
    int activeVoices() const { return juce::jlimit (2, kMain, (int) p (iVoices)); }

private:
    float delayedDry (int c, float x)
    {
        dryRing[c].push (x);
        return dryRing[c].at (dryRing[c].w - 1 - L);
    }

    struct Voice
    {
        dsp::PsolaVoice psola; dsp::GrainShifter grain; dsp::DelayLine dly;
        float delayRand = 0, detRand = 0, panRand = 0, vibRate = 5, vibPh = 0, wobRate = 0.2f, wobPh = 0, formRand = 0, timingRand = 0;
    };
    int iSource, iMode, iVoices, iSpread, iLoose, iAir, iMix, iOut, iLow, iHigh, iFormant, iDetune, iDelay, iVib, iTone, iRoom, iBig;
    double fs = 48000;
    int L = 2048;
    dsp::PitchTracker tracker;
    dsp::InputRing ring, dryRing[2];
    Voice vs[kTotal];
    dsp::FdnReverb verb;
    dsp::DelayLine pre, slap;
    dsp::Biquad lpOut[2], hpOut[2], crowdBp[2];
    dsp::Rng rng { 777 };
    float crowdEnv = 0;
    juce::SmoothedValue<float> mixSm, outSm, voiceGainSm, layerGain[2];
};

class CoroScreen : public juce::Component, private juce::Timer
{
public:
    explicit CoroScreen (CoroProcessor& p) : proc (p) { startTimerHz (30); setInterceptsMouseClicks (false, false); }
    void timerCallback() override { repaint(); }
    void paint (juce::Graphics& g) override
    {
        const juce::Colour acc (proc.info.palette.accent), alt (proc.info.palette.ledAlt);
        ui::drawScreen (g, getLocalBounds().toFloat(), acc);
        auto r = getLocalBounds().reduced (18, 12);
        const int mode = (int) proc.p (proc.idx ("mode"));
        const bool synth = proc.p (proc.idx ("source")) > 0.5f;
        g.setFont (ui::font (ui::Face::Mono, 11.f, 0.08f));
        g.setColour (acc.withAlpha (0.75f));
        const char* modes[] = { "CHOIR", "STADIUM", "KIDS" };
        g.drawText (juce::String (synth ? "SYNTH" : "VOICE") + "  >  " + modes[juce::jlimit (0, 2, mode)] + "  >  "
                    + juce::String (proc.activeVoices()) + " SINGERS", r.removeFromTop (16), juce::Justification::centredLeft);
        // one dot per singer, height = how loud each one is right now; layout = stereo position
        auto area = r.toFloat().reduced (10.f, 6.f);
        const int N = proc.activeVoices();
        const float spread = proc.p (proc.idx ("spread"));
        for (int v = 0; v < CoroProcessor::kTotal; ++v)
        {
            const bool layer = v >= CoroProcessor::kMain;
            if (! layer && v >= N) continue;
            const float lvl = juce::jlimit (0.f, 1.f, proc.levels[(size_t) v].load() * 4.f);
            if (layer && lvl < 0.001f) continue;
            const float pos = (float) ((v * 37) % 100) / 100.f * 2.f - 1.f;
            const float x = area.getCentreX() + pos * spread * area.getWidth() * 0.46f;
            const float row = (float) ((v * 53) % 7) / 6.f;
            const float y = area.getY() + 8.f + row * (area.getHeight() - 16.f);
            const float rad = 4.f + 7.f * lvl;
            const juce::Colour c = layer ? alt : acc;
            g.setColour (c.withAlpha (0.18f));
            g.fillEllipse (x - rad * 1.8f, y - rad * 1.8f, rad * 3.6f, rad * 3.6f);
            g.setColour (c.withAlpha (0.35f + 0.65f * lvl));
            g.fillEllipse (x - rad, y - rad, rad * 2.f, rad * 2.f);
        }
    }
private:
    CoroProcessor& proc;
};

std::unique_ptr<juce::Component> CoroProcessor::createDisplay() { return std::make_unique<CoroScreen> (*this); }
} // namespace

juce::AudioProcessor* createCoro() { return new CoroProcessor(); }
} // namespace fup
