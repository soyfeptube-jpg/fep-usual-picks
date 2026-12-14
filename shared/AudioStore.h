#pragma once
// Compress captured audio into plugin state (16-bit FLAC) and back.
#include <juce_audio_formats/juce_audio_formats.h>

namespace fup
{
inline juce::MemoryBlock encodeFlac (const float* const* chans, int numCh, int n, double sr)
{
    juce::MemoryBlock mb;
    if (n <= 0 || numCh <= 0) return mb;
    juce::FlacAudioFormat flac;
    auto* os = new juce::MemoryOutputStream (mb, false);
    std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (os, sr, (unsigned int) numCh, 16, {}, 5));
    if (w == nullptr) { delete os; return {}; }
    w->writeFromFloatArrays (chans, numCh, n);
    w.reset();   // flushes and deletes the stream
    return mb;
}

// Returns false if the data can't be decoded. Output buffer gets numCh x n.
inline bool decodeFlac (const juce::MemoryBlock& mb, juce::AudioBuffer<float>& out, double& sr)
{
    juce::FlacAudioFormat flac;
    std::unique_ptr<juce::AudioFormatReader> r (flac.createReaderFor (new juce::MemoryInputStream (mb, false), true));
    if (r == nullptr || r->lengthInSamples <= 0 || r->lengthInSamples > (1 << 28)) return false;
    out.setSize ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&out, 0, (int) r->lengthInSamples, 0, true, true);
    sr = r->sampleRate;
    return true;
}
} // namespace fup
