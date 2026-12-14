// CHOP - tempo-synced stutter: grabs a slice and repeats it (hold the footswitch, or let it glitch on its own).
#include "FupEditor.h"
#include "dsp/Dsp.h"

namespace fup
{
namespace
{
const char* kRateNames = "1/4|1/8|1/8T|1/16|1/16T|1/32|1/64";
inline double rateBeats (int i) { static const double v[] = { 1, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125, 0.0625 }; return v[juce::jlimit (0, 6, i)]; }

Info chopInfo()
{
    Info i;
    i.name = "CHOP";
    i.tagline = "tempo stutter";
    i.palette = { 0xff4a2430, 0xff1c0c12, 0xffff5470, 0xffffc94a };
    i.params = {
        cparam ("rate", "Rate", kRateNames, 3, "RATE - size of the repeated slice, in note values of your song."),
        cparam ("mode", "Mode", "Hold|Auto", 0, "MODE - Hold = stutters while the STUTTER switch is on. Auto = glitches by itself on the beat."),
        fparam ("chance", "Chance", 0.f, 1.f, 0.35f, "%", "CHANCE - (Auto mode) how often a stutter happens."),
        fparam ("hold", "Length", 0.25f, 4.f, 1.f, "", "LENGTH - (Auto mode) how many beats each stutter lasts.", 1.f, 0.25f),
        fparam ("gate", "Gate", 0.1f, 1.f, 1.f, "%", "GATE - how much of each repeat you hear. Lower = choppy, rhythmic."),
        fparam ("pitch", "Pitch", -12.f, 12.f, 0.f, "st", "PITCH - repeats bend down (or up) as the stutter goes on."),
        fparam ("mix", "Mix", 0.f, 1.f, 1.f, "%", "MIX - blend between the dry signal and the stutter."),
        fparam ("out", "Volume", -24.f, 12.f, 0.f, "dB", "VOLUME - output level."),
        fparam ("ramp", "Ramp", 0.f, 1.f, 0.f, "%", "RAMP - repeats get faster and faster (build-up effect)."),
        fparam ("reverse", "Reverse", 0.f, 1.f, 0.f, "%", "REVERSE - chance that a repeat plays backwards."),
        fparam ("decay", "Decay", 0.f, 1.f, 0.f, "%", "DECAY - each repeat a bit quieter."),
        fparam ("filter", "Filter", 0.f, 1.f, 0.f, "%", "FILTER - closes a low-pass filter as the stutter goes on."),
        fparam ("smooth", "Smooth", 1.f, 20.f, 3.f, "ms", "SMOOTH - crossfade between repeats. Low = clicky, high = soft."),
        keep (bparam ("stutter", "Stutter", false, "STUTTER - (Hold mode) stutter on/off. Map it to a controller to play it live.")),
    };
    i.layout.knobs = { "chance", "hold", "gate", "pitch", "mix", "out" };
    i.layout.selectors = { "rate", "mode" };
    i.layout.techKnobs = { "ramp", "reverse", "decay", "filter", "smooth" };
    i.layout.footId = "stutter"; i.layout.footLabel = "STUTTER";
    i.layout.displayH = 92;
    i.presets = {
        { "Classic 16ths",   Factory, { { "rate", 3 } } },
        { "Machine Gun",     Factory, { { "rate", 5 }, { "gate", 0.6f } } },
        { "Triplet Skip",    Factory, { { "rate", 4 }, { "gate", 0.7f } } },
        { "Build Up",        Factory, { { "rate", 1 }, { "ramp", 0.85f }, { "filter", 0.3f }, { "pitch", 5 } } },
        { "Tape Fall",       Factory, { { "rate", 3 }, { "pitch", -12 }, { "decay", 0.3f } } },
        { "Glitch Auto",     Factory, { { "mode", 1 }, { "rate", 3 }, { "chance", 0.35f }, { "hold", 0.5f } } },
        { "Random Reverse",  Factory, { { "mode", 1 }, { "rate", 4 }, { "chance", 0.4f }, { "reverse", 0.6f } } },
        { "Echo Chop",       Factory, { { "rate", 2 }, { "decay", 0.35f }, { "gate", 0.5f }, { "mix", 0.7f } } },
        { "Fep Vocal Chop",  FepsPicks, { { "mode", 1 }, { "rate", 3 }, { "chance", 0.25f }, { "hold", 0.5f }, { "gate", 0.75f }, { "smooth", 4 } } },
        { "Fep Drop Roll",   FepsPicks, { { "rate", 1 }, { "ramp", 1 }, { "pitch", 7 }, { "filter", 0.15f } } },
        { "Fep Broken Beat", FepsPicks, { { "mode", 1 }, { "rate", 5 }, { "chance", 0.5f }, { "hold", 0.25f }, { "reverse", 0.3f }, { "pitch", -3 } } },
    };
    return i;
}

class ChopProcessor : public Processor
{
public:
    ChopProcessor() : Processor (chopInfo())
    {
        iRate = idx ("rate"); iMode = idx ("mode"); iChance = idx ("chance"); iHold = idx ("hold"); iGate = idx ("gate");
        iPitch = idx ("pitch"); iMix = idx ("mix"); iOut = idx ("out"); iRamp = idx ("ramp"); iRev = idx ("reverse");
        iDecay = idx ("decay"); iFilter = idx ("filter"); iSmooth = idx ("smooth"); iStutter = idx ("stutter");
    }

    void prepareFx (double sr, int) override
    {
        fs = sr;
        const int maxSlice = (int) (sr * 4.0);
        for (auto& s : slice) s.assign ((size_t) maxSlice, 0.f);
        mixSm.reset (sr, 0.02); outSm.reset (sr, 0.02);
        clock = 0;
    }
    void resetFx() override
    {
        active = false; recLeft = 0; envG = 0; lp[0].reset(); lp[1].reset();
        mixSm.setCurrentAndTargetValue (p (iMix)); outSm.setCurrentAndTargetValue (dsp::dbToGain (p (iOut)));
    }
    double tailSeconds() const override { return 0.0; }

    void processFx (juce::AudioBuffer<float>& b, int n, juce::MidiBuffer&) override
    {
        const auto& t = transport();
        const double bpm = t.valid ? t.bpm : 120.0;
        const double spb = 60.0 / bpm * fs;   // samples per beat
        const int S = juce::jlimit (16, (int) slice[0].size() - 1, (int) std::lround (rateBeats ((int) p (iRate)) * spb));
        const bool autoMode = p (iMode) > 0.5f;
        const bool held = p (iStutter) > 0.5f;
        const float gate = p (iGate), pitch = p (iPitch), ramp = p (iRamp), revP = p (iRev), decay = p (iDecay), filt = p (iFilter);
        const int fade = juce::jmax (8, (int) (p (iSmooth) * 0.001 * fs));
        mixSm.setTargetValue (p (iMix)); outSm.setTargetValue (dsp::dbToGain (p (iOut)));
        // grid position (in slices) of the first sample of this block
        const double beat0 = t.valid ? t.ppq : (double) clock / spb;
        clock += n;
        float* l = b.getWritePointer (0); float* r = b.getWritePointer (1);

        for (int i = 0; i < n; ++i)
        {
            const double beat = beat0 + (double) i / spb;
            const double sl = beat / rateBeats ((int) p (iRate));
            const bool boundary = (juce::int64) std::floor (sl) != (juce::int64) std::floor (lastSl) || lastSl < 0;
            const bool beatEdge = (juce::int64) std::floor (beat) != (juce::int64) std::floor (lastBeat) || lastBeat < 0;
            lastSl = sl; lastBeat = beat;
            const bool rolling = ! t.valid || t.playing;

            // start / stop events
            if (! active)
            {
                const bool start = autoMode ? (beatEdge && rolling && rng.uni() < p (iChance))
                                            : (held && (boundary || ! t.valid || ! rolling));
                if (start)
                {
                    active = true; recLeft = S; pos = 0; rep = 0; sliceLen = S; repLen = S; repDir = 1; repRate = 1; envG = 0;
                    eventLen = autoMode ? (int) (p (iHold) * spb) : INT32_MAX;
                    eventPos = 0;
                }
            }
            else if ((! autoMode && ! held) || (autoMode && eventPos >= eventLen)) { if (! stopping) { stopping = true; stopFade = fade; } }

            const float inL = l[i], inR = r[i];
            float wl = inL, wr = inR;
            if (active)
            {
                if (recLeft > 0)   // first pass: live audio while recording the slice
                {
                    const int k = S - recLeft;
                    slice[0][(size_t) k] = inL; slice[1][(size_t) k] = inR;
                    --recLeft;
                }
                else
                {
                    if (pos >= repLen)   // next repeat
                    {
                        pos = 0; ++rep;
                        repLen = juce::jmax (S / 8, (int) ((double) S * (1.0 - ramp * juce::jmin (1.0, rep / 16.0))));
                        repDir = rng.uni() < revP ? -1 : 1;
                        repRate = std::pow (2.f, pitch * juce::jmin (1.f, (float) rep / 16.f) / 12.f);
                        repGain = std::pow (1.f - 0.6f * decay, (float) rep);
                    }
                    const double rp = (double) pos * repRate;
                    double idxF = repDir > 0 ? rp : (double) (sliceLen - 1) - rp;
                    idxF = std::fmod (std::max (0.0, idxF), (double) sliceLen);
                    const int i0 = (int) idxF; const float fr = (float) (idxF - i0);
                    const int i1 = (i0 + 1) % sliceLen;
                    float vL = slice[0][(size_t) i0] + fr * (slice[0][(size_t) i1] - slice[0][(size_t) i0]);
                    float vR = slice[1][(size_t) i0] + fr * (slice[1][(size_t) i1] - slice[1][(size_t) i0]);
                    // window: fade in/out each repeat, gate shortens the audible part
                    const int audible = juce::jmax (fade * 2, (int) (repLen * gate));
                    float w = 1.f;
                    if (pos < fade) w = (float) pos / (float) fade;
                    if (pos > audible - fade) w = juce::jmin (w, juce::jmax (0.f, (float) (audible - pos) / (float) fade));
                    w *= repGain;
                    wl = vL * w; wr = vR * w;
                    ++pos;
                }
                // filter closes during the event
                if (filt > 0.001f)
                {
                    if ((eventPos & 63) == 0)
                    {
                        const double prog = juce::jmin (1.0, (double) eventPos / (4.0 * spb));
                        const double fc = 20000.0 * std::pow (300.0 / 20000.0, prog * filt);
                        lp[0].lowPass (fs, fc, 0.8); lp[1].lowPass (fs, fc, 0.8);
                    }
                    wl = lp[0].process (wl); wr = lp[1].process (wr);
                }
                ++eventPos;
                // crossfade in/out of the whole event
                envG = juce::jmin (1.f, envG + 1.f / (float) fade);
                float eg = envG;
                if (stopping) { eg *= (float) stopFade / (float) fade; if (--stopFade <= 0) { active = false; stopping = false; lp[0].reset(); lp[1].reset(); } }
                wl = inL + (wl - inL) * eg; wr = inR + (wr - inR) * eg;
            }
            const float m = mixSm.getNextValue(), g = outSm.getNextValue();
            l[i] = (inL + m * (wl - inL)) * g;
            r[i] = (inR + m * (wr - inR)) * g;
            gridPos.store ((float) std::fmod (beat, 4.0));
        }
        isOn.store (active);
        repeats.store (rep);
    }

    std::unique_ptr<juce::Component> createDisplay() override;
    std::atomic<bool> isOn { false };
    std::atomic<int> repeats { 0 };
    std::atomic<float> gridPos { 0 };

private:
    int iRate, iMode, iChance, iHold, iGate, iPitch, iMix, iOut, iRamp, iRev, iDecay, iFilter, iSmooth, iStutter;
    double fs = 48000; juce::int64 clock = 0;
    std::vector<float> slice[2];
    bool active = false, stopping = false;
    int recLeft = 0, pos = 0, rep = 0, sliceLen = 1, repLen = 1, repDir = 1, eventLen = 0, eventPos = 0, stopFade = 0;
    float repRate = 1, repGain = 1, envG = 0;
    double lastSl = -1, lastBeat = -1;
    dsp::Rng rng { 4242 };
    dsp::Biquad lp[2];
    juce::SmoothedValue<float> mixSm, outSm;
};

class ChopScreen : public juce::Component, private juce::Timer
{
public:
    explicit ChopScreen (ChopProcessor& p) : proc (p) { startTimerHz (30); setInterceptsMouseClicks (false, false); }
    void timerCallback() override { repaint(); }
    void paint (juce::Graphics& g) override
    {
        const juce::Colour acc (proc.info.palette.accent), alt (proc.info.palette.ledAlt);
        ui::drawScreen (g, getLocalBounds().toFloat(), acc);
        auto r = getLocalBounds().reduced (16, 12);
        const bool on = proc.isOn.load();
        auto left = r.removeFromLeft (170);
        g.setFont (ui::font (ui::Face::Mono, 11.f, 0.08f));
        g.setColour (acc.withAlpha (0.7f));
        g.drawText (proc.p (proc.idx ("mode")) > 0.5f ? "AUTO" : "HOLD", left.removeFromTop (16), juce::Justification::centredLeft);
        g.setFont (ui::font (ui::Face::Mono, 26.f));
        g.setColour (on ? alt : acc.withAlpha (0.35f));
        g.drawText (on ? "CHOP x" + juce::String (proc.repeats.load() + 1) : juce::String ("READY"), left, juce::Justification::centredLeft);
        // one bar of 16 steps, the playing step lights up
        const float gp = proc.gridPos.load();
        const int step = (int) (gp * 4.f) % 16;
        auto steps = r.toFloat().reduced (0.f, 8.f);
        const float w = steps.getWidth() / 16.f;
        for (int k = 0; k < 16; ++k)
        {
            auto cell = juce::Rectangle<float> (steps.getX() + (float) k * w + 2.f, steps.getY(), w - 4.f, steps.getHeight());
            const bool cur = k == step;
            g.setColour (cur ? (on ? alt : acc) : juce::Colours::white.withAlpha (k % 4 == 0 ? 0.10f : 0.05f));
            g.fillRoundedRectangle (cell, 4.f);
        }
    }
private:
    ChopProcessor& proc;
};

std::unique_ptr<juce::Component> ChopProcessor::createDisplay() { return std::make_unique<ChopScreen> (*this); }
} // namespace

juce::AudioProcessor* createChop() { return new ChopProcessor(); }
} // namespace fup
