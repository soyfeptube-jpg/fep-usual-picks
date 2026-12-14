// SWELL - pick a passage, get a reverse-reverb riser that ends exactly where the passage starts.
// Put the DAW playhead at the start of the passage, turn CAPTURE on and press play: SWELL grabs the
// first beat(s), builds the riser and from then on plays it in sync before the passage. It can also
// save the riser as a WAV (or drag it straight into the DAW).
#include "FupEditor.h"
#include "AudioStore.h"
#include "dsp/Reverb.h"

namespace fup
{
namespace
{
const char* kLenNames = "1 beat|2 beats|4 beats|8 beats|16 beats";
const char* kGrabNames = "1/4 beat|1/2 beat|1 beat|2 beats";
inline double lenBeats (int i) { static const double v[] = { 1, 2, 4, 8, 16 }; return v[juce::jlimit (0, 4, i)]; }
inline double grabBeats (int i) { static const double v[] = { 0.25, 0.5, 1, 2 }; return v[juce::jlimit (0, 3, i)]; }

Info swellInfo()
{
    Info i;
    i.name = "SWELL";
    i.tagline = "reverse riser builder";
    i.palette = { 0xff22384a, 0xff0b141c, 0xff7cc4ff, 0xffff4d5e };
    i.params = {
        cparam ("length", "Length", kLenNames, 2, "LENGTH - how long the riser is, in beats of your song."),
        fparam ("size", "Size", 0.f, 1.f, 0.6f, "%", "SIZE - size of the reverb the riser is made from. Bigger = smoother, longer wash."),
        fparam ("rise", "Rise", 0.f, 1.f, 0.5f, "%", "RISE - shape of the build. Low = grows early, high = stays quiet and explodes at the end."),
        fparam ("filter", "Filter", 0.f, 1.f, 0.4f, "%", "FILTER - starts dark and opens up into the passage."),
        fparam ("pitch", "Pitch Up", 0.f, 12.f, 0.f, "st", "PITCH UP - the riser climbs this many semitones into the passage."),
        fparam ("reverse", "Reverse", 0.f, 1.f, 0.3f, "%", "REVERSE - blends in the passage itself played backwards right before it starts."),
        fparam ("level", "Level", -24.f, 6.f, -3.f, "dB", "LEVEL - riser volume."),
        cparam ("grab", "Source", kGrabNames, 2, "SOURCE - how much of the start of the passage is used to build the riser."),
        fparam ("tone", "Tone", 1500.f, 18000.f, 9000.f, "Hz", "TONE - brightness of the reverb.", 0.4f),
        fparam ("width", "Width", 0.f, 1.f, 0.8f, "%", "WIDTH - stereo width of the riser."),
        fparam ("gap", "Gap", 0.f, 250.f, 0.f, "ms", "GAP - short silence right before the passage hits (the 'suck' effect)."),
        fparam ("dry", "Passage", 0.f, 1.f, 1.f, "%", "PASSAGE - level of your original audio going through the plugin."),
        keep (bparam ("capture", "Capture", false, "CAPTURE - place the DAW playhead at the start of the passage, turn this on and press play.")),
    };
    i.layout.knobs = { "size", "rise", "filter", "pitch", "reverse", "level" };
    i.layout.selectors = { "length" };
    i.layout.techKnobs = { "tone", "width", "gap", "dry" };
    i.layout.techSelectors = { "grab" };
    i.layout.footId = "capture"; i.layout.footLabel = "CAPTURE";
    i.layout.displayH = 150;
    i.presets = {
        { "Classic Swell",  Factory, {} },
        { "Long Build",     Factory, { { "length", 3 }, { "size", 0.85f }, { "rise", 0.65f }, { "filter", 0.6f } } },
        { "Short Suck",     Factory, { { "length", 0 }, { "size", 0.35f }, { "rise", 0.8f }, { "reverse", 0.6f }, { "gap", 60 } } },
        { "Bright Riser",   Factory, { { "filter", 0.1f }, { "tone", 16000 }, { "rise", 0.55f } } },
        { "Dark Wash",      Factory, { { "filter", 0.8f }, { "tone", 3500 }, { "size", 0.9f } } },
        { "Pitch Climb",    Factory, { { "length", 3 }, { "pitch", 7 }, { "rise", 0.6f } } },
        { "Ghost Reverse",  Factory, { { "reverse", 0.9f }, { "size", 0.4f }, { "rise", 0.4f } } },
        { "Wide Wash",      Factory, { { "width", 1 }, { "size", 1 }, { "length", 3 } } },
        { "Fep Drop Prep",  FepsPicks, { { "length", 3 }, { "size", 0.8f }, { "rise", 0.75f }, { "filter", 0.7f }, { "pitch", 5 }, { "gap", 90 } } },
        { "Fep Vocal Suck", FepsPicks, { { "length", 1 }, { "size", 0.5f }, { "rise", 0.85f }, { "reverse", 0.7f }, { "gap", 40 }, { "grab", 1 } } },
        { "Fep Big Rise",   FepsPicks, { { "length", 4 }, { "size", 1 }, { "rise", 0.7f }, { "filter", 0.5f }, { "pitch", 12 }, { "level", 0 } } },
    };
    return i;
}

struct SwellJob
{
    double sr = 48000, bpm = 120;
    int length = 2;
    float size = 0.6f, rise = 0.5f, filter = 0.4f, pitch = 0, reverse = 0.3f, level = -3, tone = 9000, width = 0.8f, gap = 0;
};

class SwellProcessor : public Processor, private juce::Timer, private juce::Thread
{
public:
    enum { Idle = 0, Armed, Recording, Done };

    SwellProcessor() : Processor (swellInfo()), juce::Thread ("FUP Swell render")
    {
        for (const char* id : { "length", "size", "rise", "filter", "pitch", "reverse", "level", "grab", "tone", "width", "gap", "dry", "capture" })
            ix[id] = idx (id);
        startTimerHz (15);
    }
    ~SwellProcessor() override { stopTimer(); stopThread (4000); }
    float P (const char* id) const { return p (ix.at (id)); }

    void prepareFx (double sr, int) override
    {
        if (capSr > 0 && std::abs (capSr - sr) > 1.0) { pendingClear = true; }
        drySm.reset (sr, 0.03);
        const int maxLen = (int) (sr * 24.0) + 16;   // 16 beats at 40 bpm
        if (riser[0].getNumSamples() < maxLen)
        {
            stopThread (4000);
            for (auto& r : riser) r.setSize (2, maxLen, false, true, false);
            riserLen.store (0);
        }
        if (capBuf.getNumSamples() < (int) (sr * 6.0)) { stopThread (4000); capBuf.setSize (2, (int) (sr * 6.0), true, true, false); }
        freeCounter = 0;
    }
    void resetFx() override { drySm.setCurrentAndTargetValue (P ("dry")); }
    double tailSeconds() const override { return 0.0; }

    void processFx (juce::AudioBuffer<float>& b, int n, juce::MidiBuffer&) override
    {
        drySm.setTargetValue (P ("dry"));
        const auto& t = transport();
        const bool rolling = ! t.valid || t.playing;
        const juce::int64 pos0 = t.valid ? t.samplePos : freeCounter;
        freeCounter += n;
        if (t.valid) lastBpm = t.bpm;
        float* l = b.getWritePointer (0); float* r = b.getWritePointer (1);

        int st = state.load();
        if ((st == Armed || st == Recording) && rolling)
        {
            if (st == Armed) { capStart = pos0; capBpm = lastBpm; capWant = juce::jmin (capBuf.getNumSamples(), (int) (grabBeats ((int) P ("grab")) * 60.0 / capBpm * sampleRate())); state.store (Recording); recPos = 0; }
            for (int i = 0; i < n && recPos < capWant; ++i, ++recPos) { capBuf.setSample (0, recPos, l[i]); capBuf.setSample (1, recPos, r[i]); }
            if (recPos >= capWant) { capLen = capWant; state.store (Done); }
        }

        const int a = active.load();
        inUse[a].fetch_add (1);
        const int len = riserLen.load();
        const auto& rs = riser[a];
        const juce::int64 startT = capStart - len;
        const int prv = previewPos.load();
        for (int i = 0; i < n; ++i)
        {
            const float dg = drySm.getNextValue();
            float al = 0, ar = 0;
            if (len > 0)
            {
                if (prv >= 0)
                {
                    const int k = prv + i;
                    if (k < len) { al = rs.getSample (0, k); ar = rs.getSample (1, k); }
                    else if (k - len < capLen) { al = capBuf.getSample (0, k - len); ar = capBuf.getSample (1, k - len); }
                }
                else if (rolling && st != Armed && st != Recording)
                {
                    const juce::int64 k = pos0 + i - startT;
                    if (k >= 0 && k < len) { al = rs.getSample (0, (int) k); ar = rs.getSample (1, (int) k); }
                }
            }
            l[i] = l[i] * dg + al;
            r[i] = r[i] * dg + ar;
        }
        inUse[a].fetch_sub (1);
        if (prv >= 0) { const int np = prv + n; previewPos.store (np < len + capLen ? np : -1); }
        playT.store (rolling ? pos0 - startT : -1);
    }

    std::unique_ptr<juce::Component> createDisplay() override;

    // ---------------- message thread ----------------
    void timerCallback() override { messageTick(); }
    void messageTick()
    {
        const bool want = P ("capture") > 0.5f;
        const int st = state.load();
        if (pendingClear) { pendingClear = false; clearAll(); }
        if (want && st == Idle) { state.store (Armed); status = "ARMED - press play at the start of the passage"; }
        if (! want && (st == Armed || st == Recording)) { state.store (Idle); status = "Capture cancelled"; }
        if (state.load() == Done)
        {
            state.store (Idle);
            if (want) if (auto* prm = apvts.getParameter ("capture")) prm->setValueNotifyingHost (0.f);
            haveCapture = capLen > 0;
            dirty = true;
        }
        float sig = 0;
        for (const char* id : { "length", "size", "rise", "filter", "pitch", "reverse", "level", "tone", "width", "gap" }) sig = sig * 1.37f + P (id);
        if (std::abs (sig - lastSig) > 1e-5f) { lastSig = sig; dirty = true; }
        if (dirty && haveCapture) { dirty = false; requestRender(); }
        if (renders.load() != seenRenders)
        {
            seenRenders = renders.load();
            status = juce::String (doneBeats.load(), 0) + "-beat riser at " + juce::String (doneBpm.load(), 1) + " BPM - ready";
        }
    }

    void clearAll()
    {
        stopThread (4000);
        riserLen.store (0);
        capLen = 0; haveCapture = false;
        status = "Put the playhead at the passage, press CAPTURE, press play";
    }

    void requestRender()
    {
        auto j = std::make_unique<SwellJob>();
        j->sr = sampleRate(); j->bpm = capBpm; j->length = (int) P ("length"); j->size = P ("size"); j->rise = P ("rise");
        j->filter = P ("filter"); j->pitch = P ("pitch"); j->reverse = P ("reverse"); j->level = P ("level");
        j->tone = P ("tone"); j->width = P ("width"); j->gap = P ("gap");
        { const juce::ScopedLock sl (lock); job = std::move (j); }
        rendering.store (true);
        if (! isThreadRunning()) startThread(); else notify();
    }

    void run() override
    {
        while (! threadShouldExit())
        {
            std::unique_ptr<SwellJob> j;
            { const juce::ScopedLock sl (lock); j = std::move (job); }
            if (j == nullptr) { rendering.store (false); wait (500); continue; }
            const int target = 1 - active.load();
            for (int k = 0; k < 200 && inUse[target].load() > 0; ++k) juce::Thread::sleep (1);
            const int len = build (*j, riser[target]);
            if (threadShouldExit()) return;
            { const juce::ScopedLock sl (lock); if (job != nullptr) continue; }
            riserLen.store (0);   // keep the audio thread off while the index flips
            active.store (target);
            riserLen.store (len);
            doneBeats.store ((float) lenBeats (j->length)); doneBpm.store ((float) j->bpm);
            renders.fetch_add (1);
        }
    }

    int build (const SwellJob& j, juce::AudioBuffer<float>& out)
    {
        const double sr = j.sr;
        const int R = juce::jmin (out.getNumSamples() - 1, (int) (lenBeats (j.length) * 60.0 / j.bpm * sr));
        const int G = capLen;
        if (R <= 0 || G <= 0) return 0;
        const int T = G + R;
        std::vector<float> tl ((size_t) T), tr ((size_t) T);
        // 1) reverse the passage head, 2) reverb it (100% wet) with its tail, 3) reverse the result
        dsp::FdnReverb rv; rv.prepare (sr);
        rv.setParams (0.35f + 0.65f * j.size, (float) (R / sr) * (0.6f + 1.4f * j.size), j.tone, 0.4f, 0.6f, 0.85f);
        for (int i = 0; i < T; ++i)
        {
            const float il = i < G ? capBuf.getSample (0, G - 1 - i) : 0.f;
            const float ir = i < G ? capBuf.getSample (1, G - 1 - i) : 0.f;
            rv.process (il, ir, tl[(size_t) i], tr[(size_t) i]);
        }
        // riser = first R samples of the reversed result (the tail, now building up)
        std::vector<float> xl ((size_t) R), xr ((size_t) R);
        for (int k = 0; k < R; ++k) { xl[(size_t) k] = tl[(size_t) (T - 1 - k)]; xr[(size_t) k] = tr[(size_t) (T - 1 - k)]; }
        // backwards passage blended at the end
        for (int k = 0; k < G && k < R; ++k)
        {
            const int o = R - 1 - k;   // ends right before the passage
            const float f = juce::jmin (1.f, (float) (G - k) / (float) juce::jmax (1, G / 3));
            xl[(size_t) o] += j.reverse * capBuf.getSample (0, k) * f * 0.8f;
            xr[(size_t) o] += j.reverse * capBuf.getSample (1, k) * f * 0.8f;
        }
        // pitch climb (varispeed, end-aligned)
        if (j.pitch > 0.01f)
        {
            std::vector<float> yl ((size_t) R), yr ((size_t) R);
            double phi = R - 1;
            for (int k = R - 1; k >= 0; --k)
            {
                const double rate = std::pow (2.0, -j.pitch * (1.0 - (double) k / R) / 12.0);
                const int i0 = (int) std::floor (phi); const float fr = (float) (phi - i0);
                auto at = [&] (const std::vector<float>& v, int i) { return i >= 0 && i < R ? v[(size_t) i] : 0.f; };
                yl[(size_t) k] = at (xl, i0) + fr * (at (xl, i0 + 1) - at (xl, i0));
                yr[(size_t) k] = at (xr, i0) + fr * (at (xr, i0 + 1) - at (xr, i0));
                phi -= rate;
            }
            xl.swap (yl); xr.swap (yr);
        }
        // shape, filter sweep, width, gap
        dsp::Biquad fl, fr2;
        const double fmin = std::pow (20000.0, 1.0 - j.filter) * std::pow (180.0, (double) j.filter);
        const int gapN = (int) (j.gap * 0.001 * sr), fadeN = (int) (0.004 * sr);
        float peak = 1e-9f;
        for (int k = 0; k < R; ++k)
        {
            const double t = (double) k / R;
            if ((k & 63) == 0)
            {
                const double fc = fmin * std::pow (20000.0 / fmin, t);
                fl.lowPass (sr, fc, 0.9); fr2.lowPass (sr, fc, 0.9);
            }
            const float g = (float) std::pow (t, 0.3 + 2.7 * j.rise);
            float a = fl.process (xl[(size_t) k]) * g, c = fr2.process (xr[(size_t) k]) * g;
            const float mid = 0.5f * (a + c), side = 0.5f * (a - c) * j.width;
            a = mid + side; c = mid - side;
            const int toEnd = R - k;
            if (toEnd <= gapN) a = c = 0.f;
            else if (gapN > 0 && toEnd <= gapN + fadeN) { const float f = (float) (toEnd - gapN) / (float) fadeN; a *= f; c *= f; }
            xl[(size_t) k] = a; xr[(size_t) k] = c;
            peak = juce::jmax (peak, std::abs (a), std::abs (c));
        }
        const float norm = dsp::dbToGain (j.level) * 0.7f / peak;
        for (int k = 0; k < R; ++k) { out.setSample (0, k, xl[(size_t) k] * norm); out.setSample (1, k, xr[(size_t) k] * norm); }
        return R;
    }

    bool saveWav (juce::File& saved)
    {
        const int len = riserLen.load();
        if (len <= 0) return false;
        auto dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("FUP Swell");
        dir.createDirectory();
        saved = dir.getNonexistentChildFile ("Swell riser " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S"), ".wav");
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::FileOutputStream> os (saved.createOutputStream());
        if (os == nullptr) return false;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sampleRate(), 2, 24, {}, 0));
        if (w == nullptr) return false;
        os.release();
        const int a = active.load();
        inUse[a].fetch_add (1);
        const bool ok = w->writeFromAudioSampleBuffer (riser[a], 0, len);
        inUse[a].fetch_sub (1);
        return ok;
    }

    void preview() { if (riserLen.load() > 0) previewPos.store (0); }

    // ---------------- state ----------------
    void writeExtraState (juce::MemoryOutputStream& os) override
    {
        os.writeInt (1);
        if (! haveCapture || capLen <= 0) { os.writeInt (0); return; }
        os.writeInt (capLen); os.writeDouble (capSr > 0 ? capSr : sampleRate()); os.writeInt64 (capStart); os.writeDouble (capBpm);
        const float* ch[2] = { capBuf.getReadPointer (0), capBuf.getReadPointer (1) };
        auto mb = encodeFlac (ch, 2, capLen, capSr > 0 ? capSr : sampleRate());
        os.writeInt ((int) mb.getSize()); os.write (mb.getData(), mb.getSize());
    }
    void readExtraState (juce::MemoryInputStream& is) override
    {
        if (is.readInt() != 1) return;
        const int len = is.readInt();
        if (len <= 0) return;
        const double sr = is.readDouble(); const juce::int64 start = is.readInt64(); const double bpm = is.readDouble();
        const int sz = is.readInt();
        if (sz <= 0 || sz > is.getNumBytesRemaining()) return;
        juce::MemoryBlock mb ((size_t) sz); is.read (mb.getData(), sz);
        juce::AudioBuffer<float> a; double dsr = 0;
        if (! decodeFlac (mb, a, dsr) || a.getNumChannels() < 2) return;
        stopThread (4000);
        riserLen.store (0);
        if (capBuf.getNumSamples() < len) capBuf.setSize (2, len, false, true, false);
        const int got = juce::jmin (len, a.getNumSamples());
        for (int c = 0; c < 2; ++c) capBuf.copyFrom (c, 0, a, c, 0, got);
        capLen = got; capSr = sr; capStart = start; capBpm = bpm; haveCapture = true; dirty = true;
    }

    std::atomic<int> state { Idle }, renders { 0 };
    std::atomic<float> doneBeats { 0 }, doneBpm { 0 };
    int seenRenders = 0;
    std::atomic<bool> rendering { false };
    std::atomic<int> riserLen { 0 }, previewPos { -1 };
    std::atomic<juce::int64> playT { -1 };
    juce::String status { "Put the playhead at the passage, press CAPTURE, press play" };
    double capBpm = 120;
    int capLen = 0;
    juce::AudioBuffer<float> riser[2];
    std::atomic<int> active { 0 };
    std::atomic<int> inUse[2] { { 0 }, { 0 } };

private:
    std::map<std::string, int> ix;
    juce::AudioBuffer<float> capBuf;
    juce::int64 capStart = 0, freeCounter = 0;
    double capSr = 0, lastBpm = 120;
    int capWant = 0, recPos = 0;
    bool haveCapture = false, dirty = false, pendingClear = false;
    float lastSig = -1;
    juce::CriticalSection lock;
    std::unique_ptr<SwellJob> job;
    juce::SmoothedValue<float> drySm;
};

class SwellScreen : public juce::Component, private juce::Timer
{
public:
    explicit SwellScreen (SwellProcessor& p) : proc (p)
    {
        const juce::Colour acc (p.info.palette.accent);
        prev = std::make_unique<PillButton> ("PREVIEW", acc);
        save = std::make_unique<PillButton> ("SAVE WAV", acc);
        drag = std::make_unique<PillButton> ("DRAG TO DAW", acc);
        prev->setTooltip ("Hear the riser followed by the passage.");
        save->setTooltip ("Save the riser as a WAV file in Music / FUP Swell.");
        drag->setTooltip ("Drag this onto a track in your DAW to drop the riser as audio.");
        prev->onClick = [this] { proc.preview(); };
        save->onClick = [this]
        {
            juce::File f;
            note = proc.saveWav (f) ? "Saved: " + f.getFullPathName() : juce::String ("Nothing to save yet");
            if (f.existsAsFile()) f.revealToUser();
        };
        for (auto* b : { prev.get(), save.get(), drag.get() }) addAndMakeVisible (*b);
        drag->addMouseListener (this, false);
        startTimerHz (25);
    }
    void resized() override
    {
        auto top = getLocalBounds().reduced (12, 8).removeFromTop (24);
        drag->setBounds (top.removeFromRight (112)); top.removeFromRight (8);
        save->setBounds (top.removeFromRight (92)); top.removeFromRight (8);
        prev->setBounds (top.removeFromRight (86));
    }
    void timerCallback() override
    {
        const bool has = proc.riserLen.load() > 0;
        prev->setEnabled (has); save->setEnabled (has); drag->setEnabled (has);
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != drag.get() || dragging || proc.riserLen.load() <= 0) return;
        juce::File f;
        if (! proc.saveWav (f)) return;
        dragging = true;
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this, [this] { dragging = false; });
    }
    void paint (juce::Graphics& g) override
    {
        const juce::Colour acc (proc.info.palette.accent), alt (proc.info.palette.ledAlt);
        ui::drawScreen (g, getLocalBounds().toFloat(), acc);
        auto r = getLocalBounds().reduced (14, 8);
        auto head = r.removeFromTop (24);
        const int st = proc.state.load();
        const bool rec = st == SwellProcessor::Armed || st == SwellProcessor::Recording;
        g.setFont (ui::font (ui::Face::Mono, 11.f, 0.04f));
        g.setColour (rec ? alt : acc.withAlpha (0.85f));
        juce::String s = rec ? (st == SwellProcessor::Armed ? juce::String ("ARMED - PRESS PLAY AT THE START OF THE PASSAGE") : juce::String ("GRABBING THE PASSAGE..."))
                             : (proc.rendering.load() ? juce::String ("BUILDING RISER...") : proc.status.toUpperCase());
        g.drawText (note.isNotEmpty() && ! rec ? note.toUpperCase() : s, head.withTrimmedRight (310), juce::Justification::centredLeft);
        r.removeFromTop (6);
        auto wave = r.reduced (0, 4).toFloat();
        const int len = proc.riserLen.load();
        // passage marker on the right quarter
        const float split = wave.getX() + wave.getWidth() * 0.8f;
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (juce::Rectangle<float> (split, wave.getY(), wave.getRight() - split, wave.getHeight()));
        g.setColour (alt);
        g.fillRect (split - 1.f, wave.getY(), 2.f, wave.getHeight());
        g.setFont (ui::font (ui::Face::Mono, 10.f));
        g.drawText ("PASSAGE", juce::Rectangle<float> (split + 6.f, wave.getY(), 80.f, 12.f).toNearestInt(), juce::Justification::centredLeft);
        if (len <= 0)
        {
            g.setFont (ui::font (ui::Face::Label, 14.f));
            g.setColour (ui::cream.withAlpha (0.55f));
            g.drawFittedText ("1. Put the DAW playhead at the start of the passage\n2. Turn CAPTURE on and press play\n3. The riser plays before the passage, every time",
                              juce::Rectangle<float> (wave.getX(), wave.getY(), split - wave.getX() - 10.f, wave.getHeight()).toNearestInt(), juce::Justification::centred, 3);
            return;
        }
        const int a = proc.active.load();
        proc.inUse[a].fetch_add (1);
        const auto& rs = proc.riser[a];
        const int cols = (int) (split - wave.getX());
        for (int x = 0; x < cols; ++x)
        {
            const int s0 = (int) ((juce::int64) x * len / cols), s1 = (int) ((juce::int64) (x + 1) * len / cols);
            float pk = 0;
            for (int k = s0; k < s1; k += 4) pk = juce::jmax (pk, std::abs (rs.getSample (0, k)), std::abs (rs.getSample (1, k)));
            const float hgt = juce::jlimit (0.f, 1.f, pk) * wave.getHeight() * 0.48f;
            g.setColour (acc.withAlpha (0.35f + 0.65f * (float) x / (float) cols));
            g.fillRect (wave.getX() + (float) x, wave.getCentreY() - hgt, 1.f, hgt * 2.f + 1.f);
        }
        proc.inUse[a].fetch_sub (1);
        const juce::int64 pt = proc.playT.load();
        const int pv = proc.previewPos.load();
        const double ph = pv >= 0 ? (double) pv / len : (pt >= 0 ? (double) pt / len : -1.0);
        if (ph >= 0 && ph <= 1.25)
        {
            const float x = wave.getX() + (float) juce::jmin (1.25, ph) * (split - wave.getX());
            g.setColour (ui::cream);
            g.fillRect (x - 0.75f, wave.getY(), 1.5f, wave.getHeight());
        }
    }
private:
    SwellProcessor& proc;
    std::unique_ptr<PillButton> prev, save, drag;
    juce::String note;
    bool dragging = false;
};

std::unique_ptr<juce::Component> SwellProcessor::createDisplay() { return std::make_unique<SwellScreen> (*this); }
} // namespace

juce::AudioProcessor* createSwell() { return new SwellProcessor(); }

namespace test
{
    void swellTick (juce::AudioProcessor& p) { dynamic_cast<SwellProcessor&> (p).messageTick(); }
    int  swellRenders (juce::AudioProcessor& p) { return dynamic_cast<SwellProcessor&> (p).renders.load(); }
    int  swellLen (juce::AudioProcessor& p) { return dynamic_cast<SwellProcessor&> (p).riserLen.load(); }
}
} // namespace fup
