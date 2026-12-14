// SPACIO - lush algorithmic reverb: rooms, plates, halls, cathedrals and shimmer, with FREEZE.
#include "FupEditor.h"
#include "dsp/Reverb.h"
#include <map>

namespace fup
{
namespace
{
Info spacioInfo()
{
    Info i;
    i.name = "SPACIO";
    i.tagline = "lush reverb";
    i.palette = { 0xff1f4446, 0xff0a1a1b, 0xff6ff0d6, 0xffc69cff };
    i.params = {
        cparam ("type", "Space", "Room|Plate|Hall|Cathedral|Shimmer", 2, "SPACE - the kind of room. Shimmer adds a glowing octave-up tail."),
        fparam ("size", "Size", 0.f, 1.f, 0.6f, "%", "SIZE - how big the space is."),
        fparam ("decay", "Decay", 0.2f, 20.f, 2.8f, "s", "DECAY - how long the reverb rings out.", 0.4f),
        fparam ("tone", "Tone", 1000.f, 18000.f, 7000.f, "Hz", "TONE - brightness of the tail. Lower = darker, warmer.", 0.4f),
        fparam ("predelay", "Pre-Delay", 0.f, 250.f, 20.f, "ms", "PRE-DELAY - gap before the reverb starts. Keeps vocals clear."),
        fparam ("mix", "Mix", 0.f, 1.f, 0.3f, "%", "MIX - dry (0%) to fully wet (100%). Use 100% on a send/return track."),
        fparam ("out", "Volume", -24.f, 12.f, 0.f, "dB", "VOLUME - output level."),
        fparam ("width", "Width", 0.f, 1.5f, 1.f, "%", "WIDTH - stereo width of the reverb."),
        fparam ("mod", "Movement", 0.f, 1.f, 0.35f, "%", "MOVEMENT - slow chorus inside the tail; smooths metallic ringing."),
        fparam ("lowcut", "Low Cut", 20.f, 1000.f, 120.f, "Hz", "LOW CUT - removes mud from the reverb.", 0.4f),
        fparam ("early", "Early", 0.f, 1.f, 0.4f, "%", "EARLY - first reflections from the walls (sense of room)."),
        fparam ("diffusion", "Diffusion", 0.f, 1.f, 0.75f, "%", "DIFFUSION - low = grainy echoes, high = smooth wash."),
        fparam ("shimmer", "Shimmer", 0.f, 1.f, 0.f, "%", "SHIMMER - adds an octave-up glow to the tail (strongest on the Shimmer space)."),
        fparam ("duck", "Ducking", 0.f, 1.f, 0.f, "%", "DUCKING - reverb gets quieter while you play/sing and blooms in the gaps."),
        keep (bparam ("freeze", "Freeze", false, "FREEZE - holds the current tail forever. Play over it.")),
    };
    i.layout.knobs = { "size", "decay", "tone", "predelay", "mix", "out" };
    i.layout.selectors = { "type" };
    i.layout.techKnobs = { "width", "mod", "lowcut", "early", "diffusion", "shimmer", "duck" };
    i.layout.footId = "freeze"; i.layout.footLabel = "FREEZE";
    i.layout.displayH = 100;
    i.presets = {
        { "Vocal Plate",     Factory, { { "type", 1 }, { "size", 0.45f }, { "decay", 1.8f }, { "tone", 9000 }, { "predelay", 35 }, { "mix", 0.25f } } },
        { "Small Room",      Factory, { { "type", 0 }, { "size", 0.25f }, { "decay", 0.7f }, { "tone", 6000 }, { "predelay", 5 }, { "mix", 0.2f }, { "early", 0.7f } } },
        { "Drum Room",       Factory, { { "type", 0 }, { "size", 0.35f }, { "decay", 1.0f }, { "tone", 8000 }, { "predelay", 2 }, { "mix", 0.3f }, { "early", 0.9f }, { "lowcut", 200 } } },
        { "Concert Hall",    Factory, { { "type", 2 }, { "size", 0.7f }, { "decay", 2.8f }, { "tone", 7000 }, { "predelay", 25 }, { "mix", 0.3f } } },
        { "Big Hall",        Factory, { { "type", 2 }, { "size", 0.9f }, { "decay", 4.5f }, { "tone", 6000 }, { "predelay", 40 }, { "mix", 0.35f } } },
        { "Cathedral",       Factory, { { "type", 3 }, { "size", 1 }, { "decay", 8 }, { "tone", 5000 }, { "predelay", 60 }, { "mix", 0.35f } } },
        { "Shimmer Heaven",  Factory, { { "type", 4 }, { "size", 0.9f }, { "decay", 9 }, { "tone", 9000 }, { "predelay", 40 }, { "mix", 0.4f }, { "shimmer", 0.6f } } },
        { "Dark Ambience",   Factory, { { "type", 3 }, { "size", 0.85f }, { "decay", 12 }, { "tone", 2200 }, { "mix", 0.5f }, { "mod", 0.6f } } },
        { "Ducked Vocal",    Factory, { { "type", 1 }, { "size", 0.55f }, { "decay", 2.4f }, { "predelay", 60 }, { "mix", 0.35f }, { "duck", 0.7f } } },
        { "Infinite Pad",    Factory, { { "type", 3 }, { "size", 1 }, { "decay", 20 }, { "tone", 6000 }, { "mix", 0.6f }, { "mod", 0.7f } } },
        { "Fep Silk Vox",    FepsPicks, { { "type", 1 }, { "size", 0.5f }, { "decay", 2.2f }, { "tone", 10000 }, { "predelay", 45 }, { "mix", 0.28f }, { "duck", 0.4f }, { "lowcut", 220 } } },
        { "Fep Late Night",  FepsPicks, { { "type", 2 }, { "size", 0.8f }, { "decay", 5 }, { "tone", 4200 }, { "predelay", 30 }, { "mix", 0.4f }, { "mod", 0.55f } } },
        { "Fep Glow",        FepsPicks, { { "type", 4 }, { "size", 0.75f }, { "decay", 6 }, { "tone", 11000 }, { "predelay", 20 }, { "mix", 0.35f }, { "shimmer", 0.45f } } },
        { "Fep Stadium",     FepsPicks, { { "type", 3 }, { "size", 1 }, { "decay", 5.5f }, { "tone", 5000 }, { "predelay", 90 }, { "mix", 0.3f }, { "early", 0.2f } } },
    };
    return i;
}

class SpacioProcessor : public Processor
{
public:
    SpacioProcessor() : Processor (spacioInfo())
    {
        for (const char* id : { "type", "size", "decay", "tone", "predelay", "mix", "out", "width", "mod", "lowcut", "early", "diffusion", "shimmer", "duck", "freeze" })
            ix[id] = idx (id);
    }
    float P (const char* id) const { return p (ix.at (id)); }

    void prepareFx (double sr, int) override
    {
        fs = sr;
        verb.prepare (sr);
        for (auto& d : pre) d.prepare ((int) (sr * 0.3));
        for (auto& s : shim) s.prepare (sr, 80.f);
        mixSm.reset (sr, 0.03); outSm.reset (sr, 0.03); preSm.reset (sr, 0.08);
        envA = 1.f - std::exp (-1.f / (float) (sr * 0.01)); envR = 1.f - std::exp (-1.f / (float) (sr * 0.25));
    }
    void resetFx() override
    {
        verb.reset();
        for (auto& d : pre) d.reset();
        for (auto& s : shim) s.reset();
        for (auto& f : lc) f.reset();
        for (auto& f : hc) f.reset();
        shimL = shimR = env = 0;
        mixSm.setCurrentAndTargetValue (P ("mix")); outSm.setCurrentAndTargetValue (dsp::dbToGain (P ("out"))); preSm.setCurrentAndTargetValue (P ("predelay"));
    }
    double tailSeconds() const override { return juce::jmin (30.0, (double) P ("decay") * 1.5 + 0.3); }

    void processFx (juce::AudioBuffer<float>& b, int n, juce::MidiBuffer&) override
    {
        const int type = (int) P ("type");
        // character of each space: size scale, diffusion boost, extra damping, early level scale, shimmer floor
        static const float sizeK[] = { 0.45f, 0.75f, 1.f, 1.2f, 1.f }, diffK[] = { 0.85f, 1.15f, 1.f, 1.f, 1.f }, earlyK[] = { 1.2f, 0.4f, 0.9f, 0.7f, 0.5f };
        const float size = juce::jlimit (0.f, 1.f, P ("size") * sizeK[type]);
        const float tone = type == 1 ? juce::jmin (18000.f, P ("tone") * 1.3f) : P ("tone");
        const bool freeze = P ("freeze") > 0.5f;
        verb.setParams (size, P ("decay"), tone, P ("mod"), 0.35f + 0.6f * P ("mod"), juce::jlimit (0.f, 1.f, P ("diffusion") * diffK[type]));
        for (auto& f : lc) f.highPass (fs, P ("lowcut"), 0.7071);
        for (auto& f : hc) f.lowPass (fs, juce::jmin (18000.f, tone * 1.8f), 0.7071);
        const float shimmer = juce::jmax (P ("shimmer"), type == 4 ? 0.4f : 0.f);
        const float early = P ("early") * earlyK[type], width = P ("width"), duck = P ("duck");
        for (auto& s : shim) s.ratio = 2.f;
        mixSm.setTargetValue (P ("mix")); outSm.setTargetValue (dsp::dbToGain (P ("out"))); preSm.setTargetValue (P ("predelay"));
        static const float tapMs[2][6] = { { 7.1f, 11.3f, 17.9f, 23.3f, 31.7f, 41.9f }, { 8.3f, 13.1f, 16.7f, 26.9f, 29.3f, 44.3f } };
        static const float tapG[6] = { 0.8f, 0.65f, 0.55f, 0.45f, 0.35f, 0.25f };
        const float tapScale = (0.4f + 0.8f * size) * (float) fs * 0.001f;

        float* l = b.getWritePointer (0); float* r = b.getWritePointer (1);
        float pk = 0;
        for (int i = 0; i < n; ++i)
        {
            const float dl = l[i], dr = r[i];
            const float pdl = preSm.getNextValue() * 0.001f * (float) fs;
            pre[0].push (dl); pre[1].push (dr);
            float il = pre[0].read (pdl), ir = pre[1].read (pdl);
            // early reflections
            float el = 0, er = 0;
            if (early > 0.001f)
                for (int k = 0; k < 6; ++k)
                {
                    el += pre[0].read (pdl + tapMs[0][k] * tapScale) * tapG[k];
                    er += pre[1].read (pdl + tapMs[1][k] * tapScale) * tapG[k];
                }
            // shimmer: octave-up copy of the tail fed back in
            il += shimL * shimmer * 0.55f; ir += shimR * shimmer * 0.55f;
            float vl, vr;
            verb.process (il, ir, vl, vr, freeze);
            if (shimmer > 0.001f) { shimL = std::tanh (shim[0].process (vl)); shimR = std::tanh (shim[1].process (vr)); }
            else shimL = shimR = 0;
            float wl = lc[0].process (hc[0].process (vl + el * early * 0.35f));
            float wr = lc[1].process (hc[1].process (vr + er * early * 0.35f));
            const float mid = 0.5f * (wl + wr), side = 0.5f * (wl - wr) * width;
            wl = mid + side; wr = mid - side;
            if (duck > 0.001f)
            {
                const float e = juce::jmax (std::abs (dl), std::abs (dr));
                env += (e > env ? envA : envR) * (e - env);
                const float dg = 1.f - duck * juce::jlimit (0.f, 1.f, env * 6.f) * 0.85f;
                wl *= dg; wr *= dg;
            }
            const float m = mixSm.getNextValue(), g = outSm.getNextValue();
            // equal-power style dry/wet so 50% doesn't dip
            const float dryG = std::cos (m * dsp::kPi * 0.5f), wetG = std::sin (m * dsp::kPi * 0.5f);
            l[i] = (dl * dryG + wl * wetG) * g;
            r[i] = (dr * dryG + wr * wetG) * g;
            pk = juce::jmax (pk, std::abs (wl), std::abs (wr));
        }
        wetPeak.store (juce::jmax (pk, wetPeak.load() * 0.9f));
    }

    std::unique_ptr<juce::Component> createDisplay() override;
    std::atomic<float> wetPeak { 0 };

private:
    std::map<std::string, int> ix;
    double fs = 48000;
    dsp::FdnReverb verb;
    dsp::DelayLine pre[2];
    dsp::GrainShifter shim[2];
    dsp::Biquad lc[2], hc[2];
    float shimL = 0, shimR = 0, env = 0, envA = 0, envR = 0;
    juce::SmoothedValue<float> mixSm, outSm, preSm;
};

class SpacioScreen : public juce::Component, private juce::Timer
{
public:
    explicit SpacioScreen (SpacioProcessor& p) : proc (p) { startTimerHz (30); setInterceptsMouseClicks (false, false); }
    void timerCallback() override { repaint(); }
    void paint (juce::Graphics& g) override
    {
        const juce::Colour acc (proc.info.palette.accent), alt (proc.info.palette.ledAlt);
        ui::drawScreen (g, getLocalBounds().toFloat(), acc);
        auto r = getLocalBounds().reduced (16, 12);
        const bool frz = proc.P ("freeze") > 0.5f;
        auto left = r.removeFromLeft (150);
        g.setFont (ui::font (ui::Face::Mono, 11.f, 0.08f));
        g.setColour (acc.withAlpha (0.7f));
        g.drawText ("DECAY", left.removeFromTop (16), juce::Justification::centredLeft);
        g.setFont (ui::font (ui::Face::Mono, 26.f));
        g.setColour (frz ? alt : acc);
        g.drawText (frz ? juce::String ("FROZEN") : ui::formatValue (proc.info.params[(size_t) proc.idx ("decay")], proc.P ("decay")), left.removeFromTop (34), juce::Justification::centredLeft);
        auto bar = left.removeFromTop (10).toFloat();
        g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (bar, 3.f);
        g.setColour (alt); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.f, 1.f, proc.wetPeak.load() * 3.f)), 3.f);

        // envelope: pre-delay gap, early bumps, exponential tail
        auto gr = r.toFloat().reduced (6.f, 2.f);
        const float pre = proc.P ("predelay") / 1000.f, decay = proc.P ("decay");
        const float span = juce::jmin (12.f, pre + decay * 1.1f + 0.2f);
        juce::Path pth;
        pth.startNewSubPath (gr.getX(), gr.getBottom());
        for (int k = 0; k <= 240; ++k)
        {
            const float tt = span * (float) k / 240.f;
            float v = 0;
            if (tt >= pre) v = frz ? 0.8f : 0.85f * std::pow (10.f, -3.f * (tt - pre) / decay * 0.5f);
            if (tt >= pre && tt < pre + 0.06f) v = juce::jmax (v, proc.P ("early") * (1.f - (tt - pre) / 0.06f));
            pth.lineTo (gr.getX() + gr.getWidth() * (float) k / 240.f, gr.getBottom() - v * gr.getHeight());
        }
        pth.lineTo (gr.getRight(), gr.getBottom());
        g.setColour (acc.withAlpha (0.15f)); g.fillPath (pth);
        g.setColour (acc); g.strokePath (pth, juce::PathStrokeType (2.f));
        g.setFont (ui::font (ui::Face::Mono, 10.f));
        g.setColour (juce::Colours::white.withAlpha (0.4f));
        g.drawText (juce::String (span, 1) + " s", gr.toNearestInt().removeFromBottom (12), juce::Justification::centredRight);
    }
private:
    SpacioProcessor& proc;
};

std::unique_ptr<juce::Component> SpacioProcessor::createDisplay() { return std::make_unique<SpacioScreen> (*this); }
} // namespace

juce::AudioProcessor* createSpacio() { return new SpacioProcessor(); }
} // namespace fup
