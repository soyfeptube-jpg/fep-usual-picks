// Headless checks for every FUP plugin (no DAW needed):
//  1. every preset gives finite, bounded audio (voice-like test signal, with a fake playing transport)
//  2. bypass passes the dry signal (delayed by the reported latency)
//  3. state save/restore keeps the preset and parameters
//  4. silence in -> no DC / noise blow-up out
//  5. plugin-specific checks (pitch accuracy, reverb tail, stutter, LFO...)
//  6. PNG snapshots of the UI in Normal and Tech mode
// Usage: FupTests <out_dir> [plugin]
#include <juce_audio_utils/juce_audio_utils.h>
#include "FupProcessor.h"
#include "dsp/Pitch.h"

namespace fup {
namespace test { void sculptTick (juce::AudioProcessor&); int sculptNotes (juce::AudioProcessor&); bool sculptBusy (juce::AudioProcessor&);
                 int sculptRenders (juce::AudioProcessor&); void sculptMoveAll (juce::AudioProcessor&, float); std::vector<float> sculptRendered (juce::AudioProcessor&);
                 void swellTick (juce::AudioProcessor&); int swellRenders (juce::AudioProcessor&); int swellLen (juce::AudioProcessor&); }
#define X(n) juce::AudioProcessor* create##n();
#include "fup_test_list.h"
#undef X
}

static int fails = 0;
#define CHECK(c, ...) do { char _m[512]; std::snprintf (_m, sizeof (_m), __VA_ARGS__); \
    if (!(c)) { ++fails; std::printf ("  FAIL  %s\n", _m); } else std::printf ("  ok    %s\n", _m); } while (0)

struct FakeHead : juce::AudioPlayHead
{
    bool playing = true; double bpm = 120, sr = 48000; juce::int64 pos = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying (playing);
        p.setBpm (bpm);
        p.setTimeInSamples (pos);
        p.setTimeInSeconds ((double) pos / sr);
        p.setPpqPosition ((double) pos / sr * bpm / 60.0);
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        return p;
    }
};

constexpr double SR = 48000;
constexpr int BS = 512;

// sung-vowel-ish test tone: f0 with vibrato + harmonics, phrase envelope
static void voice (juce::AudioBuffer<float>& b, juce::int64& n, float f0 = 220.f, float vib = 0.3f)
{
    static double ph = 0;
    for (int i = 0; i < b.getNumSamples(); ++i, ++n)
    {
        const double t = (double) n / SR;
        const double f = f0 * std::pow (2.0, vib / 12.0 * std::sin (2 * juce::MathConstants<double>::pi * 5.0 * t));
        ph += 2 * juce::MathConstants<double>::pi * f / SR;
        const float env = (float) (0.55 + 0.45 * std::sin (2.0 * t));
        float s = 0;
        for (int h = 1; h <= 8; ++h) s += (float) (std::sin (ph * h) / (h * 1.3));
        s *= 0.25f * env;
        b.setSample (0, i, s);
        if (b.getNumChannels() > 1) b.setSample (1, i, s * 0.95f);
    }
}

static float measurePitch (const std::vector<float>& x)
{
    fup::dsp::PitchTracker t; t.prepare (SR);
    std::vector<float> f;
    for (float v : x) if (t.push (v) && t.f0() > 0) f.push_back (t.f0());
    if (f.size() < 5) return 0;
    std::sort (f.begin(), f.end());
    return f[f.size() / 2];
}

static void run (juce::AudioProcessor& ap, FakeHead& head, int blocks, std::function<void (juce::AudioBuffer<float>&, juce::int64&)> gen,
                 std::vector<float>* capL = nullptr, float* peakOut = nullptr, bool* finiteOut = nullptr)
{
    juce::MidiBuffer m; juce::int64 n = head.pos;
    float peak = 0; bool fin = true;
    for (int k = 0; k < blocks; ++k)
    {
        juce::AudioBuffer<float> b (2, BS);
        gen (b, n);
        ap.processBlock (b, m);
        head.pos += BS;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < BS; ++i)
            {
                const float v = b.getSample (c, i);
                if (! std::isfinite (v)) fin = false;
                peak = std::max (peak, std::abs (v));
                if (c == 0 && capL) capL->push_back (v);
            }
    }
    if (peakOut) *peakOut = peak;
    if (finiteOut) *finiteOut = fin;
}

static void setParam (juce::AudioProcessor& ap, const char* id, float plainValue)
{
    auto& p = dynamic_cast<fup::Processor&> (ap);
    if (auto* prm = p.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (plainValue));
}

static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

static void specific (const juce::String& name, fup::Processor& p, FakeHead& head)
{
    auto sine = [] (float f, float amp) { return [f, amp] (juce::AudioBuffer<float>& b, juce::int64& n)
    { for (int i = 0; i < b.getNumSamples(); ++i, ++n) { const float s = amp * (float) std::sin (2 * juce::MathConstants<double>::pi * f * (double) n / SR); b.setSample (0, i, s); b.setSample (1, i, s); } }; };

    if (name == "SNAP")
    {
        p.setCurrentProgram (3);   // Hard Tune
        setParam (p, "key", 0); setParam (p, "scale", 0); setParam (p, "mix", 1);
        const float in = 220.f * std::pow (2.f, 0.35f / 12.f);   // 35 cents sharp
        std::vector<float> out;
        run (p, head, 200, sine (in, 0.3f), &out);
        out.erase (out.begin(), out.begin() + (long) out.size() / 2);
        const float got = measurePitch (out);
        const float cents = 1200.f * std::log2 (got / 220.f);
        CHECK (std::abs (cents) < 6.f, "SNAP pulls %.1f Hz (35 ct sharp) to A3: out %.2f Hz (%+.1f ct)", in, got, cents);
        setParam (p, "transpose", 12);
        out.clear();
        run (p, head, 200, [] (juce::AudioBuffer<float>& b, juce::int64& n) { voice (b, n, 220.f, 0.f); }, &out);   // PSOLA needs harmonics (pure sines thin out by design)
        out.erase (out.begin(), out.begin() + (long) out.size() / 2);
        const float oct = measurePitch (out);
        CHECK (std::abs (1200.f * std::log2 (oct / 440.f)) < 8.f, "SNAP transpose +12: out %.1f Hz (want 440)", oct);
        setParam (p, "transpose", 0);
    }
#ifdef FUP_HAS_SWELL
    if (name == "SWELL")
    {
        p.setCurrentProgram (0);   // 4 beats @120 = 2 s riser, grab 1 beat
        head.pos = (juce::int64) (4 * SR); head.playing = true; head.bpm = 120;
        setParam (p, "capture", 1); fup::test::swellTick (p);
        auto gen = [] (juce::AudioBuffer<float>& b, juce::int64& n) { voice (b, n); };
        run (p, head, (int) (1.0 * SR / BS), gen);   // > 1 beat
        fup::test::swellTick (p);
        for (int k = 0; k < 300 && fup::test::swellRenders (p) == 0; ++k) pump (20);
        const int len = fup::test::swellLen (p);
        CHECK (len == (int) (2 * SR), "SWELL built a 4-beat riser at 120 BPM (%d samples)", len);
        // play from 3 s before the passage, measure energy in the 2 s before it
        head.pos = (juce::int64) (4 * SR) - (juce::int64) (3 * SR);
        std::vector<float> out;
        run (p, head, (int) (3 * SR / BS) + 1, [] (juce::AudioBuffer<float>& b, juce::int64&) { b.clear(); }, &out);
        auto rms = [&] (double t0, double t1) { double e = 0; int c = 0; for (size_t k = (size_t) (t0 * SR); k < (size_t) (t1 * SR) && k < out.size(); ++k, ++c) e += out[k] * out[k]; return std::sqrt (e / juce::jmax (1, c)); };
        const double before = rms (0.0, 0.95), early = rms (1.05, 1.6), late = rms (2.5, 3.0);
        CHECK (before < 1e-6 && late > early * 2 && late > 0.01, "SWELL riser is silent before, builds up into the passage (rms %.4f -> %.4f -> %.4f)", before, early, late);
    }
#endif
#ifdef FUP_HAS_CHOP
    if (name == "CHOP")
    {
        p.setCurrentProgram (0);          // 1/16 hold
        head.pos = 0; head.playing = true; head.bpm = 120;
        auto gen = [] (juce::AudioBuffer<float>& b, juce::int64& n) { voice (b, n, 180.f, 2.f); };
        run (p, head, 20, gen);
        setParam (p, "stutter", 1);
        std::vector<float> out;
        run (p, head, 120, gen, &out);
        const int S = 6000;               // 1/16 at 120 BPM, 48 kHz
        double err = 0, ref = 0;
        for (size_t k = 30000; k + S < out.size(); ++k) { err += std::pow (out[k] - out[k + S], 2.0); ref += out[k] * out[k]; }
        CHECK (ref > 1 && err / ref < 0.01, "CHOP repeats a 1/16 slice while held (residual %.4f)", err / juce::jmax (1e-9, ref));
        setParam (p, "stutter", 0);
        run (p, head, 20, gen);
    }
#endif
#ifdef FUP_HAS_SPACIO
    if (name == "SPACIO")
    {
        p.setCurrentProgram (3);   // Concert Hall, 2.8 s
        setParam (p, "mix", 1); setParam (p, "duck", 0);
        run (p, head, 200, [] (juce::AudioBuffer<float>& b, juce::int64&) { b.clear(); });
        std::vector<float> out;
        bool first = true;
        run (p, head, (int) (4 * SR / BS), [&first] (juce::AudioBuffer<float>& b, juce::int64&) { b.clear(); if (first) { b.setSample (0, 0, 1.f); b.setSample (1, 0, 1.f); first = false; } }, &out);
        auto db = [&] (double t0, double t1) { double e = 0; int c = 0; for (size_t k = (size_t) (t0 * SR); k < (size_t) (t1 * SR); ++k, ++c) e += out[k] * out[k]; return 10 * std::log10 (e / c + 1e-20); };
        const double a = db (0.2, 0.4), bb = db (1.6, 1.8);
        const double rt = 1.4 / ((a - bb) / 60.0);   // 60 dB / slope
        CHECK (rt > 1.6 && rt < 4.5, "SPACIO hall decay: %.1f dB drop in 1.4 s -> RT60 about %.1f s (set 2.8 s)", a - bb, rt);
        out.clear();
        run (p, head, (int) (2 * SR / BS), [] (juce::AudioBuffer<float>& b, juce::int64& n) { voice (b, n); });
        setParam (p, "freeze", 1);
        run (p, head, (int) (3 * SR / BS), [] (juce::AudioBuffer<float>& b, juce::int64&) { b.clear(); }, &out);
        const double f0 = db (0.2, 0.5), f1 = db (2.5, 2.9);
        CHECK (std::abs (f0 - f1) < 3.0 && f0 > -60, "SPACIO freeze holds the tail (%.1f dB -> %.1f dB)", f0, f1);
        setParam (p, "freeze", 0);
    }
#endif
#ifdef FUP_HAS_PULSE
    if (name == "PULSE")
    {
        p.setCurrentProgram (1);   // soft tremolo 1/8
        setParam (p, "depth", 1); setParam (p, "smooth", 0);
        head.playing = true; head.bpm = 120;
        std::vector<float> out;
        run (p, head, 100, [] (juce::AudioBuffer<float>& b, juce::int64&) { for (int i = 0; i < b.getNumSamples(); ++i) { b.setSample (0, i, 0.5f); b.setSample (1, i, 0.5f); } }, &out);
        float mn = 1, mx = 0; for (size_t k = 20000; k < out.size(); ++k) { mn = std::min (mn, out[k]); mx = std::max (mx, out[k]); }
        CHECK (mx > 0.45f && mn < 0.05f, "PULSE tremolo at full depth swings %.2f .. %.2f", mn, mx);
        // locked to the beat: value at the same beat phase repeats every 1/8 (12000 samples)
        double err = 0; for (size_t k = 20000; k + 12000 < out.size(); ++k) err += std::abs (out[k] - out[k + 12000]);
        CHECK (err / (double) (out.size() - 32000) < 1e-3, "PULSE stays locked to 1/8 notes (avg diff %.5f)", err / (double) (out.size() - 32000));
    }
#endif
#ifdef FUP_HAS_SCULPT
    if (name == "SCULPT")
    {
        p.setCurrentProgram (0);
        head.pos = 0; head.playing = true;
        setParam (p, "capture", 1); fup::test::sculptTick (p);
        // deterministic by timeline position, like a real audio track played twice
        auto gen = [] (juce::AudioBuffer<float>& b, juce::int64& n)
        {
            for (int i = 0; i < b.getNumSamples(); ++i, ++n)
            {
                float s = 0; const double ph = 2 * juce::MathConstants<double>::pi * 220.0 * (double) n / SR;
                for (int h = 1; h <= 8; ++h) s += (float) (std::sin (ph * h) / (h * 1.3));
                b.setSample (0, i, 0.2f * s); b.setSample (1, i, 0.2f * s);
            }
        };
        run (p, head, (int) (3.0 * SR / BS), gen);                       // record 3 s
        setParam (p, "capture", 0);
        fup::test::sculptTick (p);
        run (p, head, 2, gen);                                           // audio thread acknowledges stop
        fup::test::sculptTick (p);
        for (int k = 0; k < 300 && (fup::test::sculptNotes (p) == 0 || fup::test::sculptBusy (p)); ++k) pump (20);
        const int notes = fup::test::sculptNotes (p);
        CHECK (notes >= 1, "SCULPT captured 3 s and found %d note(s)", notes);
        fup::test::sculptMoveAll (p, 2.f);
        const int r0 = fup::test::sculptRenders (p);
        for (int k = 0; k < 300 && (fup::test::sculptRenders (p) == r0 || fup::test::sculptBusy (p)); ++k) pump (20);
        std::printf ("  info  renders %d -> %d busy %d\n", r0, fup::test::sculptRenders (p), (int) fup::test::sculptBusy (p));
        { auto rv = fup::test::sculptRendered (p); float pk = 0; for (float v : rv) pk = std::max (pk, std::abs (v));
          std::printf ("  info  rendered %d samples, peak %.3f, pitch %.1f\n", (int) rv.size(), pk, measurePitch (rv)); }
        head.pos = 0;
        std::vector<float> out;
        run (p, head, (int) (2.5 * SR / BS), gen, &out);
        out.erase (out.begin(), out.begin() + (long) (0.5 * SR));
        const float got = measurePitch (out), want = 220.f * std::pow (2.f, 2.f / 12.f);
        CHECK (std::abs (1200.f * std::log2 (got / want)) < 10.f, "SCULPT note moved +2 st: out %.1f Hz (want %.1f)", got, want);
        // state round trip keeps the take
        juce::MemoryBlock mb; p.getStateInformation (mb);
        CHECK (mb.getSize() > 20000, "SCULPT state stores the take (%d bytes)", (int) mb.getSize());
        // a fresh instance (DAW project re-opened) restores the take, the edit and plays it back
        std::unique_ptr<juce::AudioProcessor> q (fup::createSculpt());
        q->setPlayHead (&head); q->setPlayConfigDetails (2, 2, SR, BS); q->prepareToPlay (SR, BS);
        q->setStateInformation (mb.getData(), (int) mb.getSize());
        for (int k = 0; k < 300 && (fup::test::sculptRenders (*q) == 0 || fup::test::sculptBusy (*q)); ++k) pump (20);
        head.pos = 0; out.clear();
        run (*q, head, (int) (2.5 * SR / BS), gen, &out);
        out.erase (out.begin(), out.begin() + (long) (0.5 * SR));
        const float got2 = measurePitch (out);
        CHECK (fup::test::sculptNotes (*q) == notes && std::abs (1200.f * std::log2 (got2 / want)) < 10.f,
               "SCULPT reopened project: %d note(s), plays %.1f Hz (want %.1f)", fup::test::sculptNotes (*q), got2, want);
        q->setPlayHead (nullptr);
    }
#endif
}

static void testPlugin (juce::AudioProcessor* raw, const juce::File& outDir)
{
    std::unique_ptr<juce::AudioProcessor> ap (raw);
    auto& p = dynamic_cast<fup::Processor&> (*ap);
    const juce::String name (p.info.name);
    std::printf ("\n== %s (%s) ==\n", name.toRawUTF8(), p.getName().toRawUTF8());
    FakeHead head;
    p.setPlayHead (&head);
    p.setPlayConfigDetails (2, 2, SR, BS);
    p.prepareToPlay (SR, BS);
    std::printf ("  latency %d samples, %d presets, %d params\n", p.getLatencySamples(), p.getNumPrograms(), (int) p.info.params.size());

    int fep = 0;
    for (auto& pr : p.info.presets) if (pr.category == fup::FepsPicks) ++fep;
    CHECK (p.getNumPrograms() >= 8 && fep >= 3, "%d presets, %d in FEP'S PICKS", p.getNumPrograms(), fep);
    for (auto& pr : p.info.presets)
        for (auto& kv : pr.values)
            if (p.info.indexOf (kv.first) < 0) { ++fails; std::printf ("  FAIL  preset '%s' uses unknown param '%s'\n", pr.name.c_str(), kv.first.c_str()); }

    for (int pr = 0; pr < p.getNumPrograms(); ++pr)
    {
        p.setCurrentProgram (pr);
        float peak = 0; bool fin = true;
        std::vector<float> o;
        run (p, head, 300, [] (juce::AudioBuffer<float>& b, juce::int64& n) { voice (b, n); }, &o, &peak, &fin);
        double e = 0; for (size_t k = o.size() / 3; k < o.size(); ++k) e += (double) o[k] * o[k];
        const double rmsDb = 10.0 * std::log10 (e / (double) (o.size() - o.size() / 3) + 1e-12);
        CHECK (fin && peak < 4.f && peak > 1e-4f, "preset %-16s peak %.2f  rms %+.1f dB (input -22 dB)", p.getProgramName (pr).toRawUTF8(), peak, rmsDb);
    }

    // silence -> quiet (allow reverb/choir tails to die)
    p.setCurrentProgram (0);
    {
        run (p, head, 900, [] (juce::AudioBuffer<float>& b, juce::int64&) { b.clear(); });
        float peak = 0; bool fin = true;
        run (p, head, 50, [] (juce::AudioBuffer<float>& b, juce::int64&) { b.clear(); }, nullptr, &peak, &fin);
        CHECK (fin && peak < 0.01f, "silence in -> silence out (peak %.5f)", peak);
    }

    // bypass
    if (auto* bp = p.getBypassParameter())
    {
        bp->setValueNotifyingHost (1.f);
        const int L = p.getLatencySamples();
        std::vector<float> in, out;
        juce::MidiBuffer m; juce::int64 n = 0;
        for (int k = 0; k < 80; ++k)
        {
            juce::AudioBuffer<float> b (2, BS); voice (b, n);
            for (int i = 0; i < BS; ++i) in.push_back (b.getSample (0, i));
            p.processBlock (b, m); head.pos += BS;
            for (int i = 0; i < BS; ++i) out.push_back (b.getSample (0, i));
        }
        float md = 0;
        for (size_t i = 40 * BS; i < out.size(); ++i) md = std::max (md, std::abs (out[i] - in[i - (size_t) L]));
        CHECK (md < 1e-4f, "bypass = dry delayed by latency (max diff %.6f)", md);
        bp->setValueNotifyingHost (0.f);
    }

    // state
    if (p.getNumPrograms() > 3)
    {
        p.setCurrentProgram (3);
        juce::MemoryBlock mb; p.getStateInformation (mb);
        p.setCurrentProgram (0);
        p.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (p.getCurrentProgram() == 3 && ! p.isEditedFromPreset(), "state restore (program %d, edited %d)", p.getCurrentProgram(), (int) p.isEditedFromPreset());
    }

    specific (name, p, head);

    // other sample rates, block sizes bigger than announced, mono track
    for (double sr : { 44100.0, 96000.0 })
        for (int ch : { 1, 2 })
        {
            p.setPlayConfigDetails (ch, ch, sr, 128);
            p.prepareToPlay (sr, 128);
            bool fin = true; float pk = 0; juce::MidiBuffer m;
            for (int k = 0; k < 40; ++k)
            {
                const int bs = k % 3 == 0 ? 4096 : (k % 3 == 1 ? 37 : 128);
                juce::AudioBuffer<float> b (ch, bs);
                for (int i = 0; i < bs; ++i) for (int c = 0; c < ch; ++c) b.setSample (c, i, 0.3f * (float) std::sin (0.05 * (k * 4096 + i)));
                p.processBlock (b, m); head.pos += bs;
                for (int c = 0; c < ch; ++c) for (int i = 0; i < bs; ++i) { const float v = b.getSample (c, i); if (! std::isfinite (v)) fin = false; pk = std::max (pk, std::abs (v)); }
            }
            CHECK (fin && pk < 4.f, "%.0f Hz, %s, blocks 37/128/4096: finite, peak %.2f", sr, ch == 1 ? "mono" : "stereo", pk);
        }
    p.setPlayConfigDetails (2, 2, SR, BS);
    p.prepareToPlay (SR, BS);

    // UI snapshots
    for (int tech = 0; tech < 2; ++tech)
    {
        p.setCurrentProgram (1);
        p.apvts.state.setProperty ("tech", tech == 1, nullptr);
        p.apvts.state.setProperty ("uiScale", 1.0f, nullptr);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        CHECK (ed != nullptr, "editor created (%s)", tech ? "tech" : "normal");
        if (! ed) continue;
        // feed some audio so meters/screens show something
        run (p, head, 60, [] (juce::AudioBuffer<float>& b, juce::int64& n) { voice (b, n); });
        juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.f);
        auto f = outDir.getChildFile (name.toLowerCase() + (tech ? "-tech.png" : "-normal.png"));
        f.deleteFile();
        juce::PNGImageFormat png;
        if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
        std::printf ("  png   %s (%dx%d)\n", f.getFileName().toRawUTF8(), img.getWidth(), img.getHeight());
    }
    p.setPlayHead (nullptr);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "verify-out");
    out.createDirectory();
    const juce::String only = argc > 2 ? juce::String (argv[2]).toUpperCase() : juce::String();
#define X(n) if (only.isEmpty() || only == juce::String (#n).toUpperCase()) testPlugin (fup::create##n(), out);
#include "fup_test_list.h"
#undef X
    std::printf ("\n%s (%d failures)\n", fails == 0 ? "ALL OK" : "FAILURES", fails);
    return fails == 0 ? 0 : 1;
}
