#pragma once
// 8-line feedback delay network reverb (Hadamard mixing, per-line damping, modulated lines,
// input diffusion). Used by SPACIO, CORO and SWELL.
#include "Dsp.h"
#include <array>

namespace fup::dsp
{
struct Allpass
{
    DelayLine d; int len = 1; float g = 0.6f;
    void prepare (int maxLen) { d.prepare (maxLen + 2); }
    void reset() { d.reset(); }
    inline float process (float x)
    {
        const float v = d.tap (len - 1);
        const float u = x + g * v;
        d.push (u);
        return v - g * u;
    }
};

class FdnReverb
{
public:
    static constexpr int N = 8;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        const int maxLine = (int) (fs * 0.125 * 1.75) + 64;   // up to ~220 ms at size 1
        for (auto& l : lines) l.prepare (maxLine);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) diff[c][k].prepare ((int) (fs * 0.03 * 1.75) + 8);
        reset();
        setParams (0.5f, 2.f, 6000.f, 0.3f, 0.6f, 0.7f);
    }

    void reset()
    {
        for (auto& l : lines) l.reset();
        for (auto& c : diff) for (auto& a : c) a.reset();
        for (auto& d : damp) d.reset();
        lfoPh = 0;
    }

    // size 0..1, decay seconds, damping cutoff Hz, modulation 0..1, mod rate Hz, diffusion 0..1
    void setParams (float size, float decaySec, float dampHz, float mod, float modRateHz, float diffusion)
    {
        static const float base[N] = { 31.7f, 37.1f, 41.9f, 47.3f, 53.9f, 59.3f, 67.1f, 73.7f };   // ms
        const float sc = 0.25f + 1.5f * clamp01 (size);
        for (int i = 0; i < N; ++i)
        {
            len[i] = (float) (base[i] * sc * fs / 1000.0);
            const float t = std::max (0.05f, decaySec);
            gain[i] = std::pow (10.f, -3.f * len[i] / (t * (float) fs));
            damp[(size_t) i].setCutoff (fs, dampHz);
        }
        static const float dms[2][4] = { { 4.77f, 3.59f, 12.7f, 9.31f }, { 5.23f, 3.11f, 11.3f, 8.71f } };
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < 4; ++k)
            {
                diff[c][k].len = std::max (1, (int) (dms[c][k] * (0.5f + sc * 0.5f) * fs / 1000.0));
                diff[c][k].g = 0.35f + 0.4f * clamp01 (diffusion);
            }
        modDepth = (float) (fs * 0.0012) * clamp01 (mod);   // up to 1.2 ms
        modInc = kTwoPi * modRateHz / (float) fs;
    }

    // freeze: infinite sustain, no new input
    inline void process (float inL, float inR, float& outL, float& outR, bool freeze = false)
    {
        float xl = freeze ? 0.f : inL, xr = freeze ? 0.f : inR;
        for (int k = 0; k < 4; ++k) { xl = diff[0][k].process (xl); xr = diff[1][k].process (xr); }

        lfoPh += modInc; if (lfoPh > kTwoPi) lfoPh -= kTwoPi;
        float y[N];
        for (int i = 0; i < N; ++i)
        {
            float d = len[i];
            if (i < 4) d += modDepth * (1.f + std::sin (lfoPh + (float) i * 1.5708f));
            float v = lines[(size_t) i].read (d);
            if (! freeze) v = damp[(size_t) i].lp (v) * gain[i];
            y[i] = v;
        }
        // fast Hadamard transform (orthogonal mixing)
        for (int h = 1; h < N; h <<= 1)
            for (int i = 0; i < N; i += h << 1)
                for (int j = i; j < i + h; ++j) { const float a = y[j], b = y[j + h]; y[j] = a + b; y[j + h] = a - b; }
        const float norm = 0.35355339f;   // 1/sqrt(8)
        for (int i = 0; i < N; ++i)
        {
            const float inj = (i & 1) ? xr : xl;
            lines[(size_t) i].push (y[i] * norm + inj * ((i & 2) ? -0.5f : 0.5f));
        }
        outL = (lines[0].tap (0) - lines[2].tap (0) + lines[4].tap (0) - lines[6].tap (0) + lines[1].tap (0) * 0.5f) * 0.6f;
        outR = (lines[1].tap (0) - lines[3].tap (0) + lines[5].tap (0) - lines[7].tap (0) + lines[0].tap (0) * 0.5f) * 0.6f;
    }

private:
    double fs = 48000;
    std::array<DelayLine, N> lines;
    std::array<OnePole, N> damp;
    float len[N] {}, gain[N] {};
    Allpass diff[2][4];
    float modDepth = 0, modInc = 0, lfoPh = 0;
};
} // namespace fup::dsp
