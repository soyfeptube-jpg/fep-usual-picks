#pragma once
// Monophonic pitch tracking (YIN on a decimated signal) and a TD-PSOLA pitch/formant shifter.
// Used by SNAP (real time), SCULPT (offline render) and CORO (many shifted voices).
#include "Dsp.h"
#include <array>

namespace fup::dsp
{
// Ring buffer of input samples addressed by absolute sample index.
struct InputRing
{
    std::vector<float> b;
    int64_t mask = 0, w = 0;   // w = number of samples pushed so far (next index)
    void prepare (int size) { b.assign ((size_t) nextPow2 (size), 0.f); mask = (int64_t) b.size() - 1; w = 0; }
    void reset() { std::fill (b.begin(), b.end(), 0.f); w = 0; }
    inline void push (float x) { b[(size_t) (w & mask)] = x; ++w; }
    inline float at (int64_t i) const { return (i < 0 || i >= w) ? 0.f : b[(size_t) (i & mask)]; }
    inline float atFrac (double t) const
    {
        const double fl = std::floor (t);
        const int64_t i = (int64_t) fl;
        const float f = (float) (t - fl);
        const float a = at (i), c = at (i + 1);
        return a + f * (c - a);
    }
};

class PitchTracker
{
public:
    void prepare (double sampleRate, float minHz = 75.f, float maxHz = 1100.f)
    {
        fs = sampleRate;
        D = std::max (1, (int) std::lround (fs / 22050.0));
        dfs = fs / D;
        W = 512;
        tauMin = std::max (2, (int) (dfs / maxHz));
        tauMax = (int) std::ceil (dfs / minHz);
        hop = 128;
        aa1.lowPass (fs, dfs * 0.42, 0.54); aa2.lowPass (fs, dfs * 0.42, 1.31);
        hpIn.highPass (fs, 50.0, 0.7071);
        ring.assign ((size_t) nextPow2 (W + tauMax + 8), 0.f);
        rmask = (int) ring.size() - 1;
        frame.assign ((size_t) (W + tauMax + 2), 0.f);
        d.assign ((size_t) tauMax + 2, 0.f);
        reset();
    }
    void reset()
    {
        std::fill (ring.begin(), ring.end(), 0.f);
        rw = 0; decCount = 0; hopCount = 0; filled = 0;
        aa1.reset(); aa2.reset(); hpIn.reset();
        periodOut = 0.f; voiced = false; conf = 0.f;
        hist = { 0.f, 0.f, 0.f };
    }
    // Feed one full-rate sample. Returns true when a new estimate was made.
    bool push (float x)
    {
        const float y = aa2.process (aa1.process (hpIn.process (x)));
        if (++decCount < D) return false;
        decCount = 0;
        ring[(size_t) rw] = y; rw = (rw + 1) & rmask;
        if (filled < (int) ring.size()) ++filled;
        if (++hopCount < hop) return false;
        hopCount = 0;
        analyse();
        return true;
    }
    float period() const { return voiced ? periodOut : 0.f; }   // full-rate samples, 0 = unvoiced
    float f0() const { return voiced && periodOut > 0 ? (float) (fs / periodOut) : 0.f; }
    float confidence() const { return conf; }
    int analysisHop() const { return hop * D; }

private:
    void analyse()
    {
        const int N = W + tauMax;
        if (filled < N) { voiced = false; return; }
        for (int i = 0; i < N; ++i) frame[(size_t) i] = ring[(size_t) ((rw - N + i) & rmask)];
        double e = 0;
        for (int i = tauMax; i < N; ++i) e += frame[(size_t) i] * frame[(size_t) i];
        if (e / W < 1.0e-6) { voiced = false; conf = 0; hist = { 0.f, 0.f, 0.f }; return; }   // below ~ -60 dBFS

        d[0] = 1.f;
        double run = 0;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            double s = 0;
            const float* a = frame.data();
            const float* b = frame.data() + tau;
            for (int j = 0; j < W; ++j) { const float df = a[j] - b[j]; s += df * df; }
            run += s;
            d[(size_t) tau] = run > 0 ? (float) (s * tau / run) : 1.f;
        }
        const float thr = voiced ? 0.22f : 0.15f;   // hysteresis
        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
            if (d[(size_t) tau] < thr)
            {
                while (tau + 1 < tauMax && d[(size_t) tau + 1] < d[(size_t) tau]) ++tau;
                best = tau; break;
            }
        if (best < 0) { voiced = false; conf = 0; return; }
        float t = (float) best;
        if (best > 1 && best < tauMax)
        {
            const float a = d[(size_t) best - 1], b = d[(size_t) best], c = d[(size_t) best + 1];
            const float den = a - 2 * b + c;
            if (std::abs (den) > 1e-9f) t += 0.5f * (a - c) / den;
        }
        conf = 1.f - d[(size_t) best];
        hist[0] = hist[1]; hist[1] = hist[2]; hist[2] = t * (float) D;
        // median of 3 removes single-frame octave glitches
        std::array<float, 3> s = hist;
        std::sort (s.begin(), s.end());
        periodOut = s[0] > 0 ? s[1] : hist[2];
        voiced = true;
    }

    double fs = 44100, dfs = 22050;
    int D = 2, W = 512, tauMin = 20, tauMax = 300, hop = 128;
    Biquad aa1, aa2, hpIn;
    std::vector<float> ring, frame, d;
    int rmask = 0, rw = 0, decCount = 0, hopCount = 0, filled = 0;
    float periodOut = 0; bool voiced = false; float conf = 0;
    std::array<float, 3> hist { 0, 0, 0 };
};

// TD-PSOLA voice. Reads from a shared InputRing, writes grains into its own accumulator and
// returns output delayed by a fixed latency L (samples). ratio = pitch factor, formant = grain
// resample factor (1 = keep formants, >1 = brighter / smaller, <1 = darker / bigger).
class PsolaVoice
{
public:
    // maxPeriod: largest pitch period handled (samples); maxFormant: largest formant factor used.
    static int latencyFor (float maxPeriod, float maxFormant) { return (int) std::ceil (maxPeriod * (1.5f + maxFormant)) + 8; }

    void prepare (int latency, double sampleRate)
    {
        L = latency;
        acc.assign ((size_t) nextPow2 (L * 4 + 64), 0.f);
        mask = (int64_t) acc.size() - 1;
        uvT = (float) (sampleRate * 0.005);
        started = false;
    }
    void reset() { std::fill (acc.begin(), acc.end(), 0.f); started = false; }

    // n = absolute index of the newest sample already pushed into `in`.
    float process (const InputRing& in, int64_t n, float period, float ratio, float formant)
    {
        const bool voiced = period > 1.f;
        const float T = voiced ? std::min (period, (float) L / (1.5f + std::max (1.f, formant)) - 4.f) : uvT;
        const float r = voiced ? std::min (4.f, std::max (0.25f, ratio)) : 1.f;
        const float f = voiced ? std::min (2.f, std::max (0.5f, formant)) : 1.f;
        if (! started) { nextSyn = (double) (n - L / 2); anaMark = nextSyn; started = true; }

        while (nextSyn + T * (0.5f + f) + 2.0 <= (double) n)
        {
            if (voiced)
            {
                while (anaMark + T * 0.5 < nextSyn) anaMark += T;
                if (anaMark > nextSyn + T * 0.5) anaMark = nextSyn;
            }
            else anaMark = nextSyn;
            addGrain (in, n, anaMark, nextSyn, T, f, 1.f / r);
            nextSyn += T / r;
        }
        const int64_t o = n - L;
        float& slot = acc[(size_t) (o & mask)];
        const float y = slot;
        slot = 0.f;
        return y;
    }
    int latency() const { return L; }

private:
    void addGrain (const InputRing& in, int64_t n, double a, double s, float T, float f, float gain)
    {
        const int Ti = (int) T;
        const int64_t base = (int64_t) std::floor (s + 0.5);
        const int64_t firstAllowed = n - L + 1;   // never write into samples already sent out
        const float invT = 1.f / T;
        for (int j = -Ti; j <= Ti; ++j)
        {
            const int64_t idx = base + j;
            if (idx < firstAllowed) continue;
            const float w = hann ((float) j * invT);
            acc[(size_t) (idx & mask)] += in.atFrac (a + (double) j * f) * w * gain;
        }
    }

    std::vector<float> acc;
    int64_t mask = 0;
    int L = 1024;
    float uvT = 240.f;
    double nextSyn = 0, anaMark = 0;
    bool started = false;
};

// Note helpers
inline float hzToMidi (float hz) { return 69.f + 12.f * std::log2 (hz / 440.f); }
inline float midiToHz (float m) { return 440.f * std::pow (2.f, (m - 69.f) / 12.f); }

inline const char* kKeyNames = "C|C#|D|D#|E|F|F#|G|G#|A|A#|B";
inline const char* kScaleNames = "Chromatic|Major|Minor|Harm Minor|Pent Major|Pent Minor|Blues|Dorian|Mixolydian";
inline uint16_t scaleMask (int scale)
{
    // bit i = semitone i above the root is allowed
    static const uint16_t m[] = {
        0xFFF,
        (1<<0)|(1<<2)|(1<<4)|(1<<5)|(1<<7)|(1<<9)|(1<<11),
        (1<<0)|(1<<2)|(1<<3)|(1<<5)|(1<<7)|(1<<8)|(1<<10),
        (1<<0)|(1<<2)|(1<<3)|(1<<5)|(1<<7)|(1<<8)|(1<<11),
        (1<<0)|(1<<2)|(1<<4)|(1<<7)|(1<<9),
        (1<<0)|(1<<3)|(1<<5)|(1<<7)|(1<<10),
        (1<<0)|(1<<3)|(1<<5)|(1<<6)|(1<<7)|(1<<10),
        (1<<0)|(1<<2)|(1<<3)|(1<<5)|(1<<7)|(1<<9)|(1<<10),
        (1<<0)|(1<<2)|(1<<4)|(1<<5)|(1<<7)|(1<<9)|(1<<10) };
    return m[std::min (8, std::max (0, scale))];
}
// Nearest allowed note (as MIDI number, integer) to a fractional MIDI pitch.
inline float snapToScale (float midi, int key, int scale)
{
    const uint16_t m = scaleMask (scale);
    const int c = (int) std::lround (midi);
    float best = (float) c, bestD = 1e9f;
    for (int k = c - 6; k <= c + 6; ++k)
    {
        const int deg = ((k - key) % 12 + 12) % 12;
        if (! (m & (1 << deg))) continue;
        const float dd = std::abs ((float) k - midi);
        if (dd < bestD) { bestD = dd; best = (float) k; }
    }
    return best;
}
inline const char* noteName (int midi)
{
    static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return n[((midi % 12) + 12) % 12];
}
} // namespace fup::dsp
