// SCULPT - capture a vocal take, see every note as a blob, drag notes to new pitches.
// Works like a "transfer" editor: press CAPTURE, play the part, stop. Edits play back in sync
// with the DAW timeline (rendered offline with PSOLA, so it adds no latency).
#include "FupEditor.h"
#include "AudioStore.h"
#include "dsp/Pitch.h"
#include <set>
#include <map>

namespace fup
{
namespace
{
Info sculptInfo()
{
    Info i;
    i.name = "SCULPT";
    i.tagline = "note-by-note pitch editor";
    i.palette = { 0xff3a2f45, 0xff16111c, 0xffffb547, 0xffff4d5e };
    i.params = {
        keep (cparam ("key", "Key", dsp::kKeyNames, 0, "KEY - used by SNAP NOTES and Pitch Center to find the right notes.")),
        keep (cparam ("scale", "Scale", dsp::kScaleNames, 0, "SCALE - which notes are allowed when snapping.")),
        fparam ("center", "Pitch Center", 0.f, 1.f, 0.f, "%", "PITCH CENTER - moves every note you didn't touch toward the nearest correct note."),
        fparam ("drift", "Drift", 0.f, 1.f, 0.f, "%", "DRIFT - flattens wobble and vibrato inside each note. 100% = perfectly straight notes."),
        fparam ("glide", "Glide", 0.f, 200.f, 35.f, "ms", "GLIDE - how smoothly the voice moves between corrected notes."),
        fparam ("formant", "Formant", 0.7f, 1.4f, 1.f, "x", "FORMANT - voice character. Below 1 = bigger/darker, above 1 = smaller/brighter."),
        fparam ("mix", "Mix", 0.f, 1.f, 1.f, "%", "MIX - blend between the original take (0%) and the edited one (100%)."),
        fparam ("out", "Volume", -24.f, 12.f, 0.f, "dB", "VOLUME - output level."),
        fparam ("transpose", "Transpose", -12.f, 12.f, 0.f, "st", "TRANSPOSE - shifts the whole edited take in semitones.", 1.f, 1.f),
        fparam ("sense", "Note Split", 0.f, 1.f, 0.5f, "%", "NOTE SPLIT - how easily a pitch change starts a new note blob. Higher = more, smaller notes."),
        fparam ("minnote", "Min Note", 30.f, 300.f, 70.f, "ms", "MIN NOTE - pieces shorter than this are not treated as notes."),
        fparam ("breath", "Breaths", -24.f, 6.f, 0.f, "dB", "BREATHS - level of breaths and consonants (the parts without a note)."),
        keep (bparam ("capture", "Capture", false, "CAPTURE - turn on, play your vocal in the DAW, then turn off. The take appears on the screen.")),
    };
    i.layout.knobs = { "center", "drift", "glide", "formant", "mix", "out" };
    i.layout.selectors = { "key", "scale" };
    i.layout.techKnobs = { "transpose", "sense", "minnote", "breath" };
    i.layout.footId = "capture"; i.layout.footLabel = "CAPTURE";
    i.layout.displayH = 300;
    i.presets = {
        { "Manual Only",      Factory, {} },
        { "Light Polish",     Factory, { { "center", 0.4f }, { "drift", 0.15f } } },
        { "Pop Tight",        Factory, { { "center", 0.9f }, { "drift", 0.45f }, { "glide", 25 } } },
        { "Straight Lines",   Factory, { { "center", 1 }, { "drift", 1 }, { "glide", 0 } } },
        { "Smooth Ballad",    Factory, { { "center", 0.6f }, { "drift", 0.2f }, { "glide", 90 } } },
        { "Keep Vibrato",     Factory, { { "center", 0.85f }, { "drift", 0 }, { "glide", 40 } } },
        { "Quiet Breaths",    Factory, { { "center", 0.5f }, { "breath", -10 } } },
        { "Octave Double",    Factory, { { "transpose", -12 }, { "formant", 1.1f }, { "mix", 0.5f }, { "center", 0.8f } } },
        { "Fep Studio Clean", FepsPicks, { { "center", 0.75f }, { "drift", 0.3f }, { "glide", 45 }, { "breath", -4 } } },
        { "Fep Glue",         FepsPicks, { { "center", 0.95f }, { "drift", 0.6f }, { "glide", 20 }, { "formant", 1.03f } } },
        { "Fep Robot Pop",    FepsPicks, { { "center", 1 }, { "drift", 1 }, { "glide", 5 }, { "formant", 1.06f } } },
    };
    return i;
}

struct Frame { float midi = -1.f; float period = 0.f; };
struct Note  { int f0 = 0, f1 = 0; float base = 0.f, target = 0.f; bool edited = false; };

struct RenderJob
{
    std::vector<Frame> frames;
    std::vector<Note> notes;
    int hop = 256;
    float center = 0, drift = 0, glide = 35, formant = 1, transpose = 0, breath = 0;
    int key = 0, scale = 0;
};

class SculptProcessor;

class Renderer : public juce::Thread
{
public:
    explicit Renderer (SculptProcessor& p) : juce::Thread ("FUP Sculpt render"), proc (p) {}
    void run() override;
    SculptProcessor& proc;
};

class SculptProcessor : public Processor, private juce::Timer
{
public:
    enum CapState { Idle = 0, Armed, Recording, Done };

    SculptProcessor() : Processor (sculptInfo()), renderer (*this)
    {
        iCenter = idx ("center"); iDrift = idx ("drift"); iGlide = idx ("glide"); iFormant = idx ("formant");
        iMix = idx ("mix"); iOut = idx ("out"); iTrans = idx ("transpose"); iSense = idx ("sense"); iMin = idx ("minnote");
        iBreath = idx ("breath"); iCapture = idx ("capture"); iKey = idx ("key"); iScale = idx ("scale");
        startTimerHz (15);
    }
    ~SculptProcessor() override
    {
        stopTimer();
        *alive = false;
        renderer.stopThread (4000);
        for (int k = 0; k < 400 && analysing.load(); ++k) juce::Thread::sleep (10);
    }
    void haltRenderer() { renderer.signalThreadShouldExit(); renderer.notify(); renderer.stopThread (4000); }

    void prepareFx (double sr, int) override
    {
        if (capSr > 0 && std::abs (capSr - sr) > 1.0 && capLen > 0) pendingRateMismatch = true;
        mixSm.reset (sr, 0.03); outSm.reset (sr, 0.03);
        fade = (int) (sr * 0.005);
        freeCounter = 0;
    }
    void resetFx() override { mixSm.setCurrentAndTargetValue (p (iMix)); outSm.setCurrentAndTargetValue (dsp::dbToGain (p (iOut))); }
    double tailSeconds() const override { return 0.0; }

    void processFx (juce::AudioBuffer<float>& b, int n, juce::MidiBuffer&) override
    {
        mixSm.setTargetValue (p (iMix));
        outSm.setTargetValue (dsp::dbToGain (p (iOut)));
        const auto& t = transport();
        const bool rolling = ! t.valid || t.playing;
        const juce::int64 pos0 = t.valid ? t.samplePos : freeCounter;
        freeCounter += n;
        float* l = b.getWritePointer (0); float* r = b.getWritePointer (1);

        int st = capState.load();
        if (stopRequest.exchange (false) && (st == Armed || st == Recording)) { capState.store (capLen > 0 ? Done : Idle); st = -1; }
        if ((st == Armed || st == Recording) && rolling)
        {
            if (st == Armed) { capStart = pos0; capState.store (Recording); }
            for (int i = 0; i < n; ++i)
            {
                const juce::int64 k = pos0 + i - capStart;
                if (k >= 0 && k < (juce::int64) capBuf.size())
                {
                    capBuf[(size_t) k] = 0.5f * (l[i] + r[i]);
                    if ((int) k + 1 > capLen.load()) capLen.store ((int) k + 1);
                }
                else if (k >= (juce::int64) capBuf.size()) { capState.store (Done); break; }
            }
            playIdx.store (pos0 - capStart);
            for (int i = 0; i < n; ++i) { const float g = outSm.getNextValue(); l[i] *= g; r[i] *= g; mixSm.getNextValue(); }
            return;
        }

        // register as a reader BEFORE checking rendReady, so the message thread can't free the buffer under us
        const int a = active.load();
        inUse[a].fetch_add (1);
        const bool can = rendReady.load() && rolling && st != Armed && st != Recording;
        const auto& rend = rendBuf[a];
        const juce::int64 len = can ? (juce::int64) rend.size() : 0;
        playIdx.store (can ? pos0 - capStart : -1);
        for (int i = 0; i < n; ++i)
        {
            const float dl = l[i], dr = r[i];
            float wl = dl, wr = dr;
            if (can)
            {
                const juce::int64 k = pos0 + i - capStart;
                if (k >= 0 && k < len)
                {
                    // fade in/out at the edges of the captured region
                    const float e = (float) juce::jmin ((juce::int64) fade, k + 1, len - k) / (float) fade;
                    const float v = rend[(size_t) k];
                    const float orig = capBuf[(size_t) k];
                    // keep the live stereo image, replace only what the edit changed
                    const float delta = (v - orig) * e;
                    wl = dl + delta; wr = dr + delta;
                }
            }
            const float m = mixSm.getNextValue(), g = outSm.getNextValue();
            l[i] = (dl + m * (wl - dl)) * g;
            r[i] = (dr + m * (wr - dr)) * g;
        }
        inUse[a].fetch_sub (1);
    }

    std::unique_ptr<juce::Component> createDisplay() override;

    // ---------------- message-thread side ----------------
    void timerCallback() override { messageTick(); }

    void messageTick()
    {
        const bool want = p (iCapture) > 0.5f;
        const int st = capState.load();
        if (want && st == Idle && ! analysing.load())
        {
            clearAll();
            capBuf.assign ((size_t) (sampleRate() * kMaxSeconds), 0.f);
            capLen = 0; capSr = sampleRate();
            capState.store (Armed);
            status = "RECORDING - play your vocal in the DAW";
        }
        else if (! want && (st == Armed || st == Recording))
        {
            stopRequest.store (true);
            if (++stopWait > 6) { capState.store (capLen > 0 ? Done : Idle); stopRequest.store (false); }   // audio not running
        }
        if (capState.load() == Done)
        {
            stopWait = 0;
            if (want) setParamValue (iCapture, 0.f);
            capState.store (Idle);
            if (capLen > 0) startAnalysis();
            else status = "Nothing captured - press play while CAPTURE is on";
        }
        if (pendingRateMismatch) { pendingRateMismatch = false; clearAll(); status = "Sample rate changed - capture again"; }

        // param changes that need a new render
        const float sig = p (iCenter) * 3.1f + p (iDrift) * 5.3f + p (iGlide) * 0.07f + p (iFormant) * 11.f + p (iTrans) * 13.f
                        + p (iBreath) * 0.17f + p (iKey) * 17.f + p (iScale) * 19.f;
        const float seg = p (iSense) * 7.f + p (iMin) * 0.03f;
        if (std::abs (seg - lastSeg) > 1e-5f) { lastSeg = seg; if (! frames.empty()) { segment(); dirty = true; } }
        if (std::abs (sig - lastSig) > 1e-5f) { lastSig = sig; dirty = true; }
        if (dirty && ! frames.empty() && ! analysing.load()) { dirty = false; requestRender(); }
        if (analysisDone.exchange (false)) { segment(); requestRender(); }
    }

    void setParamValue (int index, float v)
    {
        if (auto* prm = apvts.getParameter (info.params[(size_t) index].id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    }

    void clearAll()
    {
        haltRenderer();
        rendReady.store (false);
        waitNoReaders();
        frames.clear(); notes.clear();
        for (auto& v : rendBuf) { std::vector<float>().swap (v); }
        capLen = 0; capStart = 0;
        status = "Press CAPTURE, play your vocal, then press CAPTURE again";
    }

    void startAnalysis()
    {
        analysing.store (true);
        status = "Analysing...";
        juce::Thread::launch ([this]
        {
            dsp::PitchTracker tr; tr.prepare (capSr);
            const int h = tr.analysisHop();
            const int delay = 806 * juce::jmax (1, (int) std::lround (capSr / 22050.0)) / 2;   // analysis window centre
            std::vector<Frame> fr ((size_t) (capLen / h + 2));
            for (int s = 0; s < capLen + delay; ++s)
            {
                if (tr.push (s < capLen ? capBuf[(size_t) s] : 0.f))
                {
                    const int k = (s - delay) / h;
                    if (k >= 0 && k < (int) fr.size()) { fr[(size_t) k].midi = tr.f0() > 0 ? dsp::hzToMidi (tr.f0()) : -1.f; fr[(size_t) k].period = tr.period(); }
                }
            }
            auto al = alive;
            juce::MessageManager::callAsync ([this, al, fr = std::move (fr), h]() mutable
            {
                if (! *al) return;
                frames = std::move (fr); hop = h;
                analysisDone.store (true);
            });
            analysing.store (false);
        });
    }

    void segment()
    {
        std::vector<Note> old = notes;
        notes.clear();
        const float thr = 1.25f - 0.95f * p (iSense);
        const int minFrames = juce::jmax (2, (int) (p (iMin) * 0.001f * capSr / hop));
        int k = 0; const int N = (int) frames.size();
        while (k < N)
        {
            while (k < N && frames[(size_t) k].midi < 0) ++k;
            if (k >= N) break;
            const int start = k;
            float mean = frames[(size_t) k].midi; int cnt = 1, off = 0;
            int end = k + 1;
            for (; end < N; ++end)
            {
                const float m = frames[(size_t) end].midi;
                if (m < 0) break;
                if (std::abs (m - mean) > thr) { if (++off >= 3) { end -= 2; break; } }
                else { off = 0; mean += (m - mean) / (float) juce::jmin (++cnt, 8); }
            }
            end = juce::jmax (end, start + 1);
            if (end - start >= minFrames)
            {
                std::vector<float> v;
                for (int j = start; j < end; ++j) v.push_back (frames[(size_t) j].midi);
                std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
                Note nt; nt.f0 = start; nt.f1 = end; nt.base = nt.target = v[v.size() / 2];
                for (auto& o : old)   // keep user edits when re-splitting
                    if (o.edited && juce::jmin (o.f1, nt.f1) - juce::jmax (o.f0, nt.f0) > (nt.f1 - nt.f0) / 2)
                    { nt.edited = true; nt.target = nt.base + (o.target - o.base); break; }
                notes.push_back (nt);
            }
            k = end;
        }
        status = juce::String (capLen / capSr, 1) + " s captured  -  " + juce::String ((int) notes.size()) + (notes.size() == 1 ? " note" : " notes");
    }

    float centreOf (const Note& nt) const
    {
        if (nt.edited) return nt.target;
        return nt.base + p (iCenter) * (dsp::snapToScale (nt.base, (int) p (iKey), (int) p (iScale)) - nt.base);
    }

    void snapAll()
    {
        for (auto& nt : notes) { nt.target = dsp::snapToScale (nt.base, (int) p (iKey), (int) p (iScale)); nt.edited = true; }
        requestRender();
    }
    void resetNotes() { for (auto& nt : notes) { nt.target = nt.base; nt.edited = false; } requestRender(); }

    void requestRender()
    {
        if (frames.empty() || capLen <= 0) return;
        auto job = std::make_unique<RenderJob>();
        job->frames = frames; job->notes = notes; job->hop = hop;
        job->center = p (iCenter); job->drift = p (iDrift); job->glide = p (iGlide); job->formant = p (iFormant);
        job->transpose = p (iTrans); job->breath = p (iBreath); job->key = (int) p (iKey); job->scale = (int) p (iScale);
        for (size_t i = 0; i < job->notes.size(); ++i) job->notes[i].target = centreOf (notes[i]);
        {
            const juce::ScopedLock sl (jobLock);
            nextJob = std::move (job);
        }
        if ((int) rendBuf[0].size() != capLen)
        {
            haltRenderer();
            rendReady.store (false);
            waitNoReaders();
            for (auto& v : rendBuf) v.assign ((size_t) capLen, 0.f);
        }
        rendering.store (true);
        if (! renderer.isThreadRunning()) renderer.startThread();
        else renderer.notify();
    }

    void waitNoReaders() { for (int k = 0; k < 200 && (inUse[0].load() > 0 || inUse[1].load() > 0); ++k) juce::Thread::sleep (1); }

    // render thread
    void renderJob (const RenderJob& j, std::vector<float>& out)
    {
        const int L = dsp::PsolaVoice::latencyFor ((float) (capSr / 75.0), 1.4f);
        dsp::InputRing ring; ring.prepare (L * 4 + 8192);
        dsp::PsolaVoice v; v.prepare (L, capSr);
        const int nF = (int) j.frames.size();
        std::vector<float> step ((size_t) nF, 0.f), drift ((size_t) nF, 0.f), gainF ((size_t) nF, 1.f);
        std::vector<int> owner ((size_t) nF, -1);
        for (int n = 0; n < (int) j.notes.size(); ++n)
            for (int f = j.notes[(size_t) n].f0; f < j.notes[(size_t) n].f1 && f < nF; ++f) owner[(size_t) f] = n;
        float held = j.transpose;
        const float a = j.glide <= 0.5f ? 1.f : 1.f - std::exp (-(float) j.hop / (float) (j.glide * 0.001 * capSr));
        float sm = held;
        const float breathG = dsp::dbToGain (j.breath);
        for (int f = 0; f < nF; ++f)
        {
            const int o = owner[(size_t) f];
            if (o >= 0)
            {
                const auto& nt = j.notes[(size_t) o];
                held = nt.target - nt.base + j.transpose;
                drift[(size_t) f] = -(j.frames[(size_t) f].midi - nt.base) * j.drift;
            }
            sm += (held - sm) * a;
            step[(size_t) f] = sm;
            gainF[(size_t) f] = j.frames[(size_t) f].midi < 0 ? breathG : 1.f;
        }
        float gs = 1.f;
        const float ga = 1.f - std::exp (-1.f / (float) (0.01 * capSr));
        for (int s = 0; s < capLen + L; ++s)
        {
            if ((s & 4095) == 0 && (threadShouldExit() || hasNewJob())) return;
            ring.push (s < capLen ? capBuf[(size_t) s] : 0.f);
            const float fpos = (float) s / (float) j.hop;
            const int f = juce::jlimit (0, juce::jmax (0, nF - 1), (int) fpos);
            const int f2 = juce::jmin (nF - 1, f + 1);
            const float fr = juce::jlimit (0.f, 1.f, fpos - (float) f);
            float per = 0.f, shift = 0.f;
            if (nF > 0)
            {
                per = j.frames[(size_t) f].period;
                shift = step[(size_t) f] + fr * (step[(size_t) f2] - step[(size_t) f]) + drift[(size_t) f] + fr * (drift[(size_t) f2] - drift[(size_t) f]);
                gs += (gainF[(size_t) f] - gs) * ga;
            }
            const float y = v.process (ring, ring.w - 1, per, std::pow (2.f, shift / 12.f), j.formant);
            const int o = s - L;
            if (o >= 0 && o < capLen) out[(size_t) o] = y * gs;
        }
    }

    bool hasNewJob() { const juce::ScopedLock sl (jobLock); return nextJob != nullptr; }
    bool threadShouldExit() const { return renderer.threadShouldExit(); }

    void renderLoop()
    {
        while (! renderer.threadShouldExit())
        {
            std::unique_ptr<RenderJob> job;
            { const juce::ScopedLock sl (jobLock); job = std::move (nextJob); }
            if (job == nullptr) { rendering.store (false); renderer.wait (500); continue; }
            const int target = 1 - active.load();
            for (int k = 0; k < 200 && inUse[target].load() > 0; ++k) juce::Thread::sleep (1);
            auto& out = rendBuf[target];
            if ((int) out.size() != capLen) continue;
            renderJob (*job, out);
            if (hasNewJob() || renderer.threadShouldExit()) continue;
            active.store (target);
            rendReady.store (true);
            renderCount.fetch_add (1);
        }
    }

    // ---------------- state ----------------
    void writeExtraState (juce::MemoryOutputStream& os) override
    {
        os.writeInt (1);   // version
        if (capLen <= 0 || frames.empty()) { os.writeInt (0); return; }
        os.writeInt (capLen.load());
        os.writeDouble (capSr);
        os.writeInt64 (capStart);
        os.writeInt (hop);
        os.writeInt ((int) frames.size());
        for (auto& f : frames) { os.writeFloat (f.midi); os.writeFloat (f.period); }
        os.writeInt ((int) notes.size());
        for (auto& nt : notes) { os.writeInt (nt.f0); os.writeInt (nt.f1); os.writeFloat (nt.base); os.writeFloat (nt.target); os.writeBool (nt.edited); }
        const float* ch[1] = { capBuf.data() };
        auto flac = encodeFlac (ch, 1, capLen, capSr);
        os.writeInt ((int) flac.getSize());
        os.write (flac.getData(), flac.getSize());
    }

    void readExtraState (juce::MemoryInputStream& is) override
    {
        if (is.readInt() != 1) return;
        const int len = is.readInt();
        if (len <= 0) return;
        const double sr = is.readDouble();
        const juce::int64 start = is.readInt64();
        const int h = is.readInt();
        const int nf = is.readInt();
        if (nf < 0 || nf > 10000000 || h <= 0) return;
        std::vector<Frame> fr ((size_t) nf);
        for (auto& f : fr) { f.midi = is.readFloat(); f.period = is.readFloat(); }
        const int nn = is.readInt();
        if (nn < 0 || nn > 1000000) return;
        std::vector<Note> nts ((size_t) nn);
        for (auto& nt : nts) { nt.f0 = is.readInt(); nt.f1 = is.readInt(); nt.base = is.readFloat(); nt.target = is.readFloat(); nt.edited = is.readBool(); }
        const int flacSize = is.readInt();
        if (flacSize <= 0 || flacSize > is.getNumBytesRemaining()) return;
        juce::MemoryBlock mb ((size_t) flacSize);
        is.read (mb.getData(), flacSize);
        juce::AudioBuffer<float> audio; double dsr = 0;
        if (! decodeFlac (mb, audio, dsr)) return;

        renderer.stopThread (4000);
        rendReady.store (false);
        waitNoReaders();
        capState.store (Idle);
        capBuf.assign ((size_t) juce::jmax (len, (int) (sr * kMaxSeconds)), 0.f);
        const int got = juce::jmin (len, audio.getNumSamples());
        std::copy (audio.getReadPointer (0), audio.getReadPointer (0) + got, capBuf.begin());
        capLen = got; capSr = sr; capStart = start; hop = h;
        frames = std::move (fr); notes = std::move (nts);
        for (auto& v : rendBuf) std::vector<float>().swap (v);
        status = juce::String (capLen / capSr, 1) + " s captured  -  " + juce::String ((int) notes.size()) + (notes.size() == 1 ? " note" : " notes");
        auto al = alive;
        juce::MessageManager::callAsync ([this, al] { if (*al) requestRender(); });
    }

    // shared with the screen (message thread)
    std::vector<Frame> frames;
    std::vector<Note> notes;
    int hop = 256;
    double capSr = 0;
    std::atomic<int> capLen { 0 };
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    juce::String status { "Press CAPTURE, play your vocal, then press CAPTURE again" };
    std::atomic<juce::int64> playIdx { -1 };
    std::atomic<int> capState { Idle };
    std::atomic<bool> analysing { false }, rendering { false };
    std::atomic<int> renderCount { 0 };
    static constexpr double kMaxSeconds = 180.0;
    std::vector<float> debugRendered() const { return rendBuf[active.load()]; }
    bool debugReady() const { return rendReady.load(); }

private:
    friend class Renderer;
    int iCenter, iDrift, iGlide, iFormant, iMix, iOut, iTrans, iSense, iMin, iBreath, iCapture, iKey, iScale;
    std::vector<float> capBuf;
    std::vector<float> rendBuf[2];
    std::atomic<int> active { 0 };
    std::atomic<int> inUse[2] { { 0 }, { 0 } };
    std::atomic<bool> rendReady { false }, stopRequest { false }, analysisDone { false };
    juce::int64 capStart = 0, freeCounter = 0;
    int fade = 240, stopWait = 0;
    bool pendingRateMismatch = false, dirty = false;
    float lastSig = -1, lastSeg = -1;
    juce::CriticalSection jobLock;
    std::unique_ptr<RenderJob> nextJob;
    Renderer renderer;
    juce::SmoothedValue<float> mixSm, outSm;
};

void Renderer::run() { proc.renderLoop(); }

// ---------------------------------------------------------------------------
// Note editor screen
// ---------------------------------------------------------------------------
class SculptScreen : public juce::Component, private juce::Timer
{
public:
    explicit SculptScreen (SculptProcessor& p) : proc (p)
    {
        const juce::Colour acc (p.info.palette.accent);
        snapBtn = std::make_unique<PillButton> ("SNAP NOTES", acc);
        resetBtn = std::make_unique<PillButton> ("RESET NOTES", acc);
        clearBtn = std::make_unique<PillButton> ("CLEAR", acc);
        snapBtn->setTooltip ("Move every note to the nearest note of the chosen key and scale.");
        resetBtn->setTooltip ("Undo all note moves.");
        clearBtn->setTooltip ("Forget the captured take.");
        snapBtn->onClick = [this] { proc.snapAll(); repaint(); };
        resetBtn->onClick = [this] { proc.resetNotes(); repaint(); };
        clearBtn->onClick = [this] { proc.clearAll(); repaint(); };
        for (auto* b : { snapBtn.get(), resetBtn.get(), clearBtn.get() }) addAndMakeVisible (*b);
        setWantsKeyboardFocus (false);
        startTimerHz (25);
    }

    void resized() override
    {
        auto top = getLocalBounds().reduced (12, 8).removeFromTop (24);
        clearBtn->setBounds (top.removeFromRight (72)); top.removeFromRight (8);
        resetBtn->setBounds (top.removeFromRight (110)); top.removeFromRight (8);
        snapBtn->setBounds (top.removeFromRight (104));
    }

    void timerCallback() override
    {
        const bool has = ! proc.notes.empty();
        snapBtn->setEnabled (has); resetBtn->setEnabled (has); clearBtn->setEnabled (proc.capLen > 0);
        if ((int) proc.frames.size() != lastFrames) { lastFrames = (int) proc.frames.size(); fitView(); }
        repaint();
    }

    void fitView()
    {
        if (proc.frames.empty()) return;
        float lo = 200, hi = -1;
        for (auto& f : proc.frames) if (f.midi > 0) { lo = juce::jmin (lo, f.midi); hi = juce::jmax (hi, f.midi); }
        if (hi < 0) { lo = 55; hi = 72; }
        const float c = (lo + hi) * 0.5f, span = juce::jmax (14.f, hi - lo + 6.f);
        pLo = c - span * 0.5f; pHi = c + span * 0.5f;
        viewStart = 0;
        viewLen = juce::jlimit (2.0, 30.0, (double) proc.capLen / proc.capSr);
    }

    juce::Rectangle<float> roll() const { return getLocalBounds().toFloat().reduced (12.f, 8.f).withTrimmedTop (32.f).withTrimmedBottom (16.f); }
    float xOfFrame (float f) const { const auto r = roll().withTrimmedLeft (34.f); return r.getX() + (float) (((double) f * proc.hop / proc.capSr - viewStart) / viewLen) * r.getWidth(); }
    float yOfMidi (float m) const { const auto r = roll(); return r.getBottom() - (m - pLo) / (pHi - pLo) * r.getHeight(); }
    float midiOfY (float y) const { const auto r = roll(); return pLo + (r.getBottom() - y) / r.getHeight() * (pHi - pLo); }

    void paint (juce::Graphics& g) override
    {
        const juce::Colour acc (proc.info.palette.accent), alt (proc.info.palette.ledAlt);
        ui::drawScreen (g, getLocalBounds().toFloat(), acc);
        auto head = getLocalBounds().reduced (14, 8).removeFromTop (24);
        g.setFont (ui::font (ui::Face::Mono, 11.5f, 0.04f));
        const int st = proc.capState.load();
        const bool rec = st == SculptProcessor::Armed || st == SculptProcessor::Recording;
        g.setColour (rec ? alt : acc.withAlpha (0.85f));
        juce::String s = rec ? (st == SculptProcessor::Armed ? juce::String ("ARMED - press play in your DAW") : "RECORDING  " + juce::String ((double) juce::jmax (0LL, (long long) proc.playIdx.load()) / juce::jmax (1.0, proc.sampleRate()), 1) + " s")
                             : proc.analysing.load() ? juce::String ("ANALYSING...") : proc.status.toUpperCase();
        if (! rec && proc.rendering.load() && ! proc.analysing.load()) s += "   (UPDATING)";
        g.drawText (s, head.withTrimmedRight (310), juce::Justification::centredLeft);

        const auto r = roll();
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (r.toNearestInt());
        // key strip + semitone grid
        for (int m = (int) std::floor (pLo); m <= (int) std::ceil (pHi); ++m)
        {
            const float y0 = yOfMidi ((float) m + 0.5f), y1 = yOfMidi ((float) m - 0.5f);
            const bool black = juce::String ("0101001010100").substring (m % 12, m % 12 + 1) == "1";
            g.setColour (juce::Colours::white.withAlpha (black ? 0.015f : 0.035f));
            g.fillRect (r.getX() + 34.f, y0, r.getWidth() - 34.f, y1 - y0);
            g.setColour (black ? juce::Colour (0xff15161a) : juce::Colour (0xffcfd0d4).withAlpha (0.8f));
            g.fillRect (r.getX(), y0 + 0.5f, 30.f, y1 - y0 - 1.f);
            if (m % 12 == 0)
            {
                g.setColour (ui::ink);
                g.setFont (ui::font (ui::Face::Mono, 9.f));
                g.drawText ("C" + juce::String (m / 12 - 1), juce::Rectangle<float> (r.getX(), y0, 28.f, y1 - y0).toNearestInt(), juce::Justification::centredRight);
                g.setColour (juce::Colours::white.withAlpha (0.08f));
                g.fillRect (r.getX() + 34.f, y1 - 0.5f, r.getWidth() - 34.f, 1.f);
            }
        }

        if (proc.frames.empty())
        {
            g.setFont (ui::font (ui::Face::Label, 15.f));
            g.setColour (ui::cream.withAlpha (0.55f));
            g.drawFittedText (rec ? "Listening... keep the DAW playing, then press CAPTURE again."
                                  : "1. Press CAPTURE   2. Play your vocal in the DAW   3. Press CAPTURE again\nThen drag the notes up or down.",
                              r.withTrimmedLeft (40.f).toNearestInt(), juce::Justification::centred, 3);
            return;
        }

        // original pitch (faint) + notes
        juce::Path orig;
        bool pen = false;
        const int f0 = juce::jmax (0, (int) (viewStart * proc.capSr / proc.hop) - 1);
        const int f1 = juce::jmin ((int) proc.frames.size(), (int) ((viewStart + viewLen) * proc.capSr / proc.hop) + 2);
        for (int f = f0; f < f1; ++f)
        {
            const float m = proc.frames[(size_t) f].midi;
            if (m < 0) { pen = false; continue; }
            const auto pt = juce::Point<float> (xOfFrame ((float) f), yOfMidi (m));
            if (! pen) { orig.startNewSubPath (pt); pen = true; } else orig.lineTo (pt);
        }
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.strokePath (orig, juce::PathStrokeType (1.2f));

        const float drift = proc.p (proc.idx ("drift"));
        for (size_t n = 0; n < proc.notes.size(); ++n)
        {
            const auto& nt = proc.notes[n];
            if (xOfFrame ((float) nt.f1) < r.getX() || xOfFrame ((float) nt.f0) > r.getRight()) continue;
            const float c = proc.centreOf (nt);
            const float x0 = xOfFrame ((float) nt.f0), x1 = xOfFrame ((float) nt.f1);
            const float yc = yOfMidi (c), hh = juce::jmax (8.f, (yOfMidi (0.f) - yOfMidi (1.f)) * 0.8f);
            const bool sel = selected.count ((int) n) > 0;
            const auto blob = juce::Rectangle<float> (x0, yc - hh * 0.5f, juce::jmax (3.f, x1 - x0), hh);
            g.setColour ((nt.edited ? acc : acc.withMultipliedSaturation (0.35f)).withAlpha (sel ? 0.85f : 0.45f));
            g.fillRoundedRectangle (blob, hh * 0.45f);
            g.setColour (sel ? juce::Colours::white : acc.withAlpha (0.9f));
            g.drawRoundedRectangle (blob, hh * 0.45f, sel ? 1.6f : 1.f);
            juce::Path cur; bool p2 = false;
            for (int f = nt.f0; f < nt.f1; ++f)
            {
                const float m = proc.frames[(size_t) f].midi;
                if (m < 0) continue;
                const float shown = c + (m - nt.base) * (1.f - drift);
                const auto pt = juce::Point<float> (xOfFrame ((float) f), yOfMidi (shown));
                if (! p2) { cur.startNewSubPath (pt); p2 = true; } else cur.lineTo (pt);
            }
            g.setColour (ui::ink.withAlpha (0.8f));
            g.strokePath (cur, juce::PathStrokeType (1.4f));
            if (x1 - x0 > 26.f)
            {
                const int nn = (int) std::lround (c);
                g.setFont (ui::font (ui::Face::Mono, 9.5f));
                g.setColour (ui::ink);
                g.drawText (juce::String (dsp::noteName (nn)) + juce::String (nn / 12 - 1), blob.toNearestInt().reduced (5, 0), juce::Justification::centredLeft);
            }
        }

        const juce::int64 pi = proc.playIdx.load();
        if (pi >= 0)
        {
            const float x = xOfFrame ((float) pi / (float) proc.hop);
            g.setColour (alt);
            g.fillRect (x - 0.75f, r.getY(), 1.5f, r.getHeight());
            if (x > r.getRight() - 20.f || x < r.getX() + 34.f) { viewStart = juce::jmax (0.0, (double) pi / proc.capSr - viewLen * 0.1); }
        }

        g.setFont (ui::font (ui::Face::Mono, 9.5f));
        g.setColour (juce::Colours::white.withAlpha (0.4f));
        g.drawText ("DRAG NOTE = MOVE (ALT = FINE)   DOUBLE-CLICK = SNAP   WHEEL = SCROLL   CTRL/CMD+WHEEL = ZOOM   SHIFT+WHEEL = UP/DOWN",
                    getLocalBounds().reduced (14, 6).removeFromBottom (12), juce::Justification::centredLeft);
    }

    int noteAt (juce::Point<float> pt) const
    {
        for (int n = (int) proc.notes.size() - 1; n >= 0; --n)
        {
            const auto& nt = proc.notes[(size_t) n];
            const float c = proc.centreOf (nt);
            const float hh = juce::jmax (10.f, (yOfMidi (0.f) - yOfMidi (1.f)) * 0.8f);
            if (juce::Rectangle<float> (xOfFrame ((float) nt.f0), yOfMidi (c) - hh * 0.5f, juce::jmax (4.f, xOfFrame ((float) nt.f1) - xOfFrame ((float) nt.f0)), hh).contains (pt))
                return n;
        }
        return -1;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int n = noteAt (e.position);
        if (n < 0) { if (! e.mods.isShiftDown()) selected.clear(); repaint(); return; }
        if (e.mods.isShiftDown()) { if (selected.count (n)) selected.erase (n); else selected.insert (n); }
        else if (! selected.count (n)) { selected.clear(); selected.insert (n); }
        dragStartMidi = midiOfY (e.position.y);
        startCentres.clear();
        for (int s : selected) startCentres[s] = proc.centreOf (proc.notes[(size_t) s]);
        moved = false;
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (startCentres.empty()) return;
        float d = midiOfY (e.position.y) - dragStartMidi;
        if (! e.mods.isAltDown()) d = std::round (d);
        for (auto& [s, c0] : startCentres)
        {
            auto& nt = proc.notes[(size_t) s];
            nt.target = e.mods.isAltDown() ? c0 + d : std::round (c0) + d;
            nt.edited = true;
        }
        moved = true;
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override { if (moved) proc.requestRender(); moved = false; }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int n = noteAt (e.position);
        if (n < 0) return;
        auto& nt = proc.notes[(size_t) n];
        nt.target = dsp::snapToScale (proc.centreOf (nt), (int) proc.p (proc.idx ("key")), (int) proc.p (proc.idx ("scale")));
        nt.edited = true;
        proc.requestRender();
        repaint();
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const float dy = std::abs (w.deltaY) > 0.f ? w.deltaY : w.deltaX;
        if (e.mods.isCommandDown() || e.mods.isCtrlDown())
        {
            const double t = viewStart + viewLen * (e.position.x - roll().getX() - 34.f) / (roll().getWidth() - 34.f);
            viewLen = juce::jlimit (0.5, 120.0, viewLen * (dy > 0 ? 0.8 : 1.25));
            viewStart = juce::jmax (0.0, t - viewLen * 0.5);
        }
        else if (e.mods.isShiftDown()) { const float s = dy > 0 ? 1.f : -1.f; pLo += s; pHi += s; }
        else viewStart = juce::jmax (0.0, viewStart - (double) (std::abs (w.deltaX) > 0.f ? w.deltaX : dy) * viewLen * 0.3);
        repaint();
    }

private:
    SculptProcessor& proc;
    std::unique_ptr<PillButton> snapBtn, resetBtn, clearBtn;
    double viewStart = 0, viewLen = 10;
    float pLo = 52, pHi = 72, dragStartMidi = 0;
    std::set<int> selected;
    std::map<int, float> startCentres;
    bool moved = false;
    int lastFrames = -1;
};

std::unique_ptr<juce::Component> SculptProcessor::createDisplay() { return std::make_unique<SculptScreen> (*this); }
} // namespace

juce::AudioProcessor* createSculpt() { return new SculptProcessor(); }

// test hooks (headless harness)
namespace test
{
    void sculptTick (juce::AudioProcessor& p) { dynamic_cast<SculptProcessor&> (p).messageTick(); }
    int  sculptNotes (juce::AudioProcessor& p) { return (int) dynamic_cast<SculptProcessor&> (p).notes.size(); }
    bool sculptBusy (juce::AudioProcessor& p) { auto& s = dynamic_cast<SculptProcessor&> (p); return s.analysing.load() || s.rendering.load(); }
    int  sculptRenders (juce::AudioProcessor& p) { return dynamic_cast<SculptProcessor&> (p).renderCount.load(); }
    std::vector<float> sculptRendered (juce::AudioProcessor& p) { auto& s = dynamic_cast<SculptProcessor&> (p); return s.debugRendered(); }
    void sculptMoveAll (juce::AudioProcessor& p, float semis)
    {
        auto& s = dynamic_cast<SculptProcessor&> (p);
        for (auto& nt : s.notes) { nt.target = nt.base + semis; nt.edited = true; }
        s.requestRender();
    }
}
} // namespace fup
