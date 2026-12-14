#pragma once
#include "FupCore.h"
#include <atomic>

namespace fup
{
struct Transport
{
    bool valid = false, playing = false;
    double bpm = 120.0, ppq = 0.0;          // ppq at the start of the current chunk
    juce::int64 samplePos = 0;              // timeline sample at the start of the current chunk
};

// Shared processor: parameters from Info, presets as host programs, bypass crossfade
// (latency-compensated), mono/stereo handling, safety limiter and state save/load.
class Processor : public juce::AudioProcessor
{
public:
    explicit Processor (Info);
    ~Processor() override = default;

    // ---- what each plugin implements ----
    virtual void prepareFx (double sampleRate, int maxBlock) = 0;
    // Process the stereo work buffer in place (n samples). Called only while not fully bypassed.
    virtual void processFx (juce::AudioBuffer<float>& work, int n, juce::MidiBuffer& midi) = 0;
    virtual void resetFx() {}
    virtual std::unique_ptr<juce::Component> createDisplay() { return {}; }
    virtual void writeExtraState (juce::MemoryOutputStream&) {}   // big data (captured audio)
    virtual void readExtraState (juce::MemoryInputStream&) {}
    virtual double tailSeconds() const { return 0.5; }

    // ---- helpers for plugins ----
    float p (int idx) const noexcept { return pv[(size_t) idx]->load (std::memory_order_relaxed); }
    int   idx (const char* id) const;   // jasserts if missing
    void  setFxLatency (int samples);
    const Transport& transport() const noexcept { return trans; }
    double sampleRate() const noexcept { return fs; }

    // ---- juce::AudioProcessor ----
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlockBypassed;
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { processBlock (b, m); }
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override;   // "FUP Snap"
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return tailSeconds(); }

    int getNumPrograms() override { return juce::jmax (1, (int) info.presets.size()); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    bool isEditedFromPreset() const;

    const Info info;
    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> outPeak { 0.f };
    int bypassIndex = -1;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout (const Info&);
    void updateTransport();

    std::vector<std::atomic<float>*> pv;
    int currentProgram = 0;
    double fs = 44100.0;
    int maxBlock = 512;
    juce::AudioBuffer<float> work, dryLine;
    int dryLen = 1, dryPos = 0, latency = 0;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bypassSm;
    Transport trans;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};

// Gentle safety stage: transparent up to 0 dBFS, soft-saturates above (never exceeds ~+6 dB).
inline float safety (float y) noexcept
{
    const float a = std::abs (y);
    if (a <= 1.f) return y;
    const float l = 1.f + std::tanh (a - 1.f);
    return y < 0.f ? -l : l;
}
} // namespace fup
