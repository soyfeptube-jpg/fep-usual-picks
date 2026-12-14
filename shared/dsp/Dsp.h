#pragma once
// Small real-time-safe DSP building blocks shared by the FUP plugins.
#include <cmath>
#include <vector>
#include <algorithm>
#include <cstdint>

namespace fup::dsp
{
constexpr float kPi = 3.14159265358979f, kTwoPi = 6.28318530717959f;

inline int nextPow2 (int v) { int p = 1; while (p < v) p <<= 1; return p; }
inline float dbToGain (float db) { return std::pow (10.f, db * 0.05f); }
inline float clamp01 (float v) { return std::min (1.f, std::max (0.f, v)); }

// ---------------------------------------------------------------- biquad (RBJ)
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    inline float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void set (double B0, double B1, double B2, double A0, double A1, double A2)
    {
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0); a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
    static double w0 (double fs, double f) { return 2.0 * 3.14159265358979323846 * std::clamp (f, 5.0, 0.47 * fs) / fs; }
    void lowPass (double fs, double f, double q = 0.7071)
    { const double w = w0 (fs, f), c = std::cos (w), al = std::sin (w) / (2 * q); set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void highPass (double fs, double f, double q = 0.7071)
    { const double w = w0 (fs, f), c = std::cos (w), al = std::sin (w) / (2 * q); set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void bandPass (double fs, double f, double q)
    { const double w = w0 (fs, f), c = std::cos (w), al = std::sin (w) / (2 * q); set (al, 0, -al, 1 + al, -2 * c, 1 - al); }
    void peak (double fs, double f, double q, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = w0 (fs, f), c = std::cos (w), al = std::sin (w) / (2 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowShelf (double fs, double f, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = w0 (fs, f), c = std::cos (w), s = std::sin (w);
        const double al = s / 2 * std::sqrt (2.0), sq = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
             (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
    }
    void highShelf (double fs, double f, double db)
    {
        const double A = std::pow (10.0, db / 40.0), w = w0 (fs, f), c = std::cos (w), s = std::sin (w);
        const double al = s / 2 * std::sqrt (2.0), sq = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
             (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
    }
};

// ---------------------------------------------------------------- one-pole
struct OnePole
{
    float a = 1.f, z = 0.f;
    void setCutoff (double fs, double f) { a = (float) (1.0 - std::exp (-2.0 * 3.14159265358979 * std::clamp (f, 1.0, 0.49 * fs) / fs)); }
    void setTime (double fs, double seconds) { a = seconds <= 0 ? 1.f : (float) (1.0 - std::exp (-1.0 / (seconds * fs))); }
    inline float lp (float x) { z += a * (x - z); return z; }
    inline float hp (float x) { return x - lp (x); }
    void reset (float v = 0.f) { z = v; }
};

// ---------------------------------------------------------------- noise
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    explicit Rng (uint32_t seed = 0x9E3779B9u) : s (seed ? seed : 1u) {}
    inline float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (int32_t) s * (1.0f / 2147483648.0f); }   // -1..1
    inline float uni() { return next() * 0.5f + 0.5f; }   // 0..1
};

// ---------------------------------------------------------------- Hann window lookup
inline float hann (float t)   // t in [-1, 1] -> 0.5 * (1 + cos(pi t))
{
    static const std::vector<float> table = []
    {
        std::vector<float> v (4097);
        for (int i = 0; i <= 4096; ++i) v[(size_t) i] = 0.5f * (1.f + std::cos (kPi * ((float) i / 2048.f - 1.f)));
        return v;
    }();
    const float x = (std::min (1.f, std::max (-1.f, t)) + 1.f) * 2048.f;
    const int i = std::min (4095, (int) x);
    const float f = x - (float) i;
    return table[(size_t) i] + f * (table[(size_t) i + 1] - table[(size_t) i]);
}

// ---------------------------------------------------------------- delay line (power-of-two ring)
struct DelayLine
{
    std::vector<float> b { 0.f, 0.f };
    int mask = 1, w = 0;
    void prepare (int maxDelay) { b.assign ((size_t) nextPow2 (maxDelay + 4), 0.f); mask = (int) b.size() - 1; w = 0; }
    void reset() { std::fill (b.begin(), b.end(), 0.f); w = 0; }
    inline void push (float x) { b[(size_t) w] = x; w = (w + 1) & mask; }
    inline float tap (int d) const { return b[(size_t) ((w - 1 - d) & mask)]; }   // d = 0 -> newest
    inline float read (float d) const
    {
        d = std::max (0.f, std::min ((float) (mask - 2), d));
        const int i = (int) d; const float f = d - (float) i;
        const float a = tap (i), c = tap (i + 1);
        return a + f * (c - a);
    }
};

// ---------------------------------------------------------------- two-head granular pitch shifter (works on chords)
struct GrainShifter
{
    DelayLine line;
    float phase = 0.f, win = 2048.f, ratio = 1.f;
    void prepare (double fs, float windowMs = 60.f) { win = (float) (fs * windowMs / 1000.0); line.prepare ((int) win * 2 + 8); phase = 0; }
    void reset() { line.reset(); phase = 0; }
    inline float process (float x)
    {
        line.push (x);
        phase += (1.f - ratio) / win;
        phase -= std::floor (phase);
        const float p2 = phase + 0.5f - std::floor (phase + 0.5f);
        const float w1 = std::sin (kPi * phase), w2 = std::sin (kPi * p2);
        return line.read (phase * win + 2.f) * w1 * w1 + line.read (p2 * win + 2.f) * w2 * w2;
    }
};

// ---------------------------------------------------------------- tempo divisions (in beats)
inline const char* kDivNames = "1/1|1/2|1/2D|1/2T|1/4|1/4D|1/4T|1/8|1/8D|1/8T|1/16|1/16D|1/16T|1/32";
inline double divBeats (int i)
{
    static const double v[] = { 4, 2, 3, 4.0 / 3, 1, 1.5, 2.0 / 3, 0.5, 0.75, 1.0 / 3, 0.25, 0.375, 1.0 / 6, 0.125 };
    return v[std::min (13, std::max (0, i))];
}
} // namespace fup::dsp
