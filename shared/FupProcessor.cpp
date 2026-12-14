#include "FupProcessor.h"
#include "FupEditor.h"

namespace fup
{
static Info withBypass (Info i)
{
    i.params.push_back (bparam ("bypass", "Bypass", false, "BYPASS - turns the effect off; your clean signal passes through."));
    return i;
}

Processor::Processor (Info i)
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      info (withBypass (std::move (i))),
      apvts (*this, nullptr, "STATE", createLayout (info))
{
    for (auto& d : info.params)
    {
        pv.push_back (apvts.getRawParameterValue (d.id));
        jassert (pv.back() != nullptr);
    }
    bypassIndex = idx ("bypass");
    if (! info.presets.empty()) setCurrentProgram (0);   // start on the first preset, not on raw defaults
}

const juce::String Processor::getName() const
{
    const juce::String n (info.name);
    return juce::String (kPackShort) + " " + n.substring (0, 1).toUpperCase() + n.substring (1).toLowerCase();
}

int Processor::idx (const char* id) const
{
    const int i = info.indexOf (id);
    jassert (i >= 0);
    return i;
}

juce::AudioProcessorValueTreeState::ParameterLayout Processor::createLayout (const Info& inf)
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& d : inf.params)
    {
        const ParameterID pid { d.id, 1 };
        switch (d.kind)
        {
            case Kind::Bool:
                layout.add (std::make_unique<AudioParameterBool> (pid, d.name, d.def > 0.5f));
                break;
            case Kind::Choice:
                layout.add (std::make_unique<AudioParameterChoice> (pid, d.name, d.choiceList(), (int) d.def));
                break;
            case Kind::Float:
            {
                NormalisableRange<float> r (d.mn, d.mx, d.step, d.skew);
                auto unitLabel = d.unit == "%" ? String ("%") : String (d.unit);
                layout.add (std::make_unique<AudioParameterFloat> (pid, d.name, r, d.def,
                    AudioParameterFloatAttributes().withLabel (unitLabel)
                        .withStringFromValueFunction ([u = d.unit] (float v, int)
                        {
                            if (u == "%") return String (roundToInt (v * 100.f));
                            if (u == "Hz" || u == "ms" || u == "x") return String (v, v < 10.f ? 2 : 0);
                            return String (v, 1);
                        })));
                break;
            }
        }
    }
    return layout;
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    const bool inOk  = in  == juce::AudioChannelSet::mono() || in  == juce::AudioChannelSet::stereo();
    return outOk && inOk && in.size() <= out.size();
}

void Processor::setFxLatency (int samples)
{
    latency = juce::jmax (0, samples);
    dryLen = latency + 1;
    dryLine.setSize (2, dryLen, false, true, false);
    dryLine.clear();
    dryPos = 0;
    setLatencySamples (latency);
}

void Processor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    fs = sampleRate;
    maxBlock = juce::jmax (32, samplesPerBlock);
    work.setSize (2, maxBlock, false, true, false);
    setFxLatency (0);
    bypassSm.reset (sampleRate, 0.02);
    bypassSm.setCurrentAndTargetValue (p (bypassIndex) > 0.5f ? 0.f : 1.f);
    prepareFx (sampleRate, maxBlock);   // may call setFxLatency
    resetFx();
}

void Processor::updateTransport()
{
    trans.valid = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            trans.valid = true;
            trans.playing = pos->getIsPlaying();
            if (auto b = pos->getBpm()) trans.bpm = juce::jlimit (20.0, 400.0, *b);
            if (auto q = pos->getPpqPosition()) trans.ppq = *q;
            if (auto s = pos->getTimeInSamples()) trans.samplePos = *s;
            else if (auto t = pos->getTimeInSeconds()) trans.samplePos = (juce::int64) std::llround (*t * fs);
        }
}

void Processor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    const int total = buf.getNumSamples();
    if (total <= 0 || numOut <= 0) return;

    updateTransport();
    bypassSm.setTargetValue (p (bypassIndex) > 0.5f ? 0.f : 1.f);

    const double baseBpm = trans.bpm, basePpq = trans.ppq;
    const juce::int64 basePos = trans.samplePos;
    float blockPeak = 0.f;

    for (int start = 0; start < total; start += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - start);
        trans.samplePos = basePos + start;
        trans.ppq = basePpq + (double) start / fs * baseBpm / 60.0;

        const float* inL = numIn > 0 ? buf.getReadPointer (0, start) : nullptr;
        const float* inR = numIn > 1 ? buf.getReadPointer (1, start) : inL;
        for (int i = 0; i < n; ++i)
        {
            const float l = inL ? inL[i] : 0.f, r = inR ? inR[i] : 0.f;
            work.setSample (0, i, l);
            work.setSample (1, i, r);
        }

        // delayed dry copy so bypass crossfades stay time-aligned with the latency we report
        const bool active = bypassSm.isSmoothing() || bypassSm.getTargetValue() > 0.5f;
        if (active)
            processFx (work, n, midi);

        bool bad = false;
        float* oL = buf.getWritePointer (0, start);
        float* oR = numOut > 1 ? buf.getWritePointer (1, start) : nullptr;
        for (int i = 0; i < n; ++i)
        {
            const float inSL = inL ? inL[i] : 0.f, inSR = inR ? inR[i] : 0.f;
            // write current input into dry delay, read delayed
            dryLine.setSample (0, dryPos, inSL);
            dryLine.setSample (1, dryPos, inSR);
            int rp = dryPos - latency; if (rp < 0) rp += dryLen;
            const float dl = dryLine.getSample (0, rp), dr = dryLine.getSample (1, rp);
            if (++dryPos >= dryLen) dryPos = 0;

            const float act = bypassSm.getNextValue();
            float wl = active ? work.getSample (0, i) : 0.f, wr = active ? work.getSample (1, i) : 0.f;
            if (! std::isfinite (wl) || ! std::isfinite (wr)) { wl = wr = 0.f; bad = true; }
            const float yl = dl * (1.f - act) + safety (wl) * act;
            const float yr = dr * (1.f - act) + safety (wr) * act;
            if (oR != nullptr) { oL[i] = yl; oR[i] = yr; }
            else oL[i] = 0.5f * (yl + yr);
            blockPeak = juce::jmax (blockPeak, std::abs (yl), std::abs (yr));
        }
        if (bad) resetFx();
    }

    for (int c = numOut; c < buf.getNumChannels(); ++c) buf.clear (c, 0, total);
    trans.samplePos = basePos; trans.ppq = basePpq;
    outPeak.store (juce::jmax (outPeak.load(), blockPeak));
}

// ---------------- presets ----------------

const juce::String Processor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, (int) info.presets.size()) ? juce::String (info.presets[(size_t) index].name) : juce::String ("Default");
}

void Processor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) info.presets.size())) return;
    currentProgram = index;
    apvts.state.setProperty ("program", index, nullptr);
    const auto& pr = info.presets[(size_t) index];
    for (size_t i = 0; i < info.params.size(); ++i)
    {
        const auto& d = info.params[i];
        if ((int) i == bypassIndex || d.keep) continue;
        float v = d.def;
        for (auto& kv : pr.values) if (kv.first == d.id) v = kv.second;
        if (auto* prm = apvts.getParameter (d.id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (juce::jlimit (d.mn, d.mx, v)));
    }
}

bool Processor::isEditedFromPreset() const
{
    if (! juce::isPositiveAndBelow (currentProgram, (int) info.presets.size())) return false;
    const auto& pr = info.presets[(size_t) currentProgram];
    for (size_t i = 0; i < info.params.size(); ++i)
    {
        const auto& d = info.params[i];
        if ((int) i == bypassIndex || d.keep) continue;
        float v = d.def;
        for (auto& kv : pr.values) if (kv.first == d.id) v = kv.second;
        const float range = juce::jmax (1.0e-6f, d.mx - d.mn);
        if (std::abs (p ((int) i) - juce::jlimit (d.mn, d.mx, v)) / range > 0.004f) return true;
    }
    return false;
}

// ---------------- state ----------------
// Format: "FUP1" | int32 xmlSize | xml | int32 extraSize | extra

void Processor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::MemoryOutputStream out (dest, false);
    out.write ("FUP1", 4);
    const auto xml = apvts.copyState().createXml()->toString();
    juce::MemoryBlock xb (xml.toRawUTF8(), xml.getNumBytesAsUTF8());
    out.writeInt ((int) xb.getSize());
    out.write (xb.getData(), xb.getSize());
    juce::MemoryOutputStream extra;
    writeExtraState (extra);
    out.writeInt ((int) extra.getDataSize());
    out.write (extra.getData(), extra.getDataSize());
}

void Processor::setStateInformation (const void* data, int size)
{
    if (data == nullptr || size < 12 || std::memcmp (data, "FUP1", 4) != 0) return;
    juce::MemoryInputStream in (data, (size_t) size, false);
    in.skipNextBytes (4);
    const int xs = in.readInt();
    if (xs <= 0 || xs > size) return;
    juce::MemoryBlock xb ((size_t) xs);
    in.read (xb.getData(), xs);
    if (auto xml = juce::parseXML (xb.toString()))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            currentProgram = juce::jlimit (0, getNumPrograms() - 1, (int) apvts.state.getProperty ("program", 0));
        }
    if (in.getNumBytesRemaining() >= 4)
    {
        const int es = in.readInt();
        if (es > 0 && es <= in.getNumBytesRemaining())
        {
            juce::MemoryBlock eb ((size_t) es);
            in.read (eb.getData(), es);
            juce::MemoryInputStream ein (eb, false);
            readExtraState (ein);
        }
    }
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
} // namespace fup
