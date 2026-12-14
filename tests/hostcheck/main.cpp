// Loads each built .vst3 the way a DAW does (JUCE's VST3 host), runs audio, programs, state and editor.
// Usage: FupHostCheck <out_dir> <plugin.vst3>...
#include <juce_audio_utils/juce_audio_utils.h>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::AudioPluginFormatManager fm;
    fm.addFormat (new juce::VST3PluginFormat());
    const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    out.createDirectory();
    int fails = 0;
    for (int a = 2; a < argc; ++a)
    {
        const juce::String path = juce::File::getCurrentWorkingDirectory().getChildFile (argv[a]).getFullPathName();
        juce::OwnedArray<juce::PluginDescription> types;
        fm.getFormat (0)->findAllTypesForFile (types, path);
        if (types.isEmpty()) { std::printf ("FAIL  %s: no plugin found\n", path.toRawUTF8()); ++fails; continue; }
        const auto& d = *types[0];
        juce::String err;
        auto inst = fm.createPluginInstance (d, 48000, 512, err);
        if (inst == nullptr) { std::printf ("FAIL  %s: %s\n", d.name.toRawUTF8(), err.toRawUTF8()); ++fails; continue; }
        inst->setPlayConfigDetails (2, 2, 48000, 512);
        inst->prepareToPlay (48000, 512);
        bool finite = true; float peak = 0; juce::MidiBuffer m; juce::Random r (1);
        for (int p = 0; p < inst->getNumPrograms(); ++p)
        {
            inst->setCurrentProgram (p);
            for (int k = 0; k < 40; ++k)
            {
                juce::AudioBuffer<float> b (2, 512);
                for (int i = 0; i < 512; ++i) { const float s = 0.2f * std::sin ((float) (k * 512 + i) * 0.03f) + 0.02f * (r.nextFloat() - 0.5f); b.setSample (0, i, s); b.setSample (1, i, s); }
                inst->processBlock (b, m);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { const float v = b.getSample (c, i); if (! std::isfinite (v)) finite = false; peak = std::max (peak, std::abs (v)); }
            }
        }
        juce::MemoryBlock st; inst->getStateInformation (st);
        inst->setStateInformation (st.getData(), (int) st.getSize());
        std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorIfNeeded());
        juce::Image img;
        if (ed) { juce::MessageManager::getInstance()->runDispatchLoopUntil (100); img = ed->createComponentSnapshot (ed->getLocalBounds()); }
        if (img.isValid())
        {
            auto f = out.getChildFile ("host-" + d.name.replace (" ", "-").toLowerCase() + ".png");
            f.deleteFile(); juce::PNGImageFormat png; if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
        }
        const bool ok = finite && peak < 4.f && ed != nullptr && inst->getNumPrograms() >= 8;
        if (! ok) ++fails;
        std::printf ("%s  %-12s by %-4s  %2d programs  %2d params  latency %4d  peak %.2f  editor %dx%d  state %d bytes\n",
                     ok ? "ok  " : "FAIL", d.name.toRawUTF8(), d.manufacturerName.toRawUTF8(), inst->getNumPrograms(),
                     (int) inst->getParameters().size(), inst->getLatencySamples(), peak, ed ? ed->getWidth() : 0, ed ? ed->getHeight() : 0, (int) st.getSize());
        ed.reset();
        inst->releaseResources();
    }
    std::printf ("%s\n", fails ? "HOST CHECK FAILED" : "HOST CHECK OK");
    return fails ? 1 : 0;
}
