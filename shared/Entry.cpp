// One tiny file per plugin target: hands JUCE the right processor.
#include "FupProcessor.h"

namespace fup { juce::AudioProcessor* FUP_PLUGIN_FACTORY(); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return fup::FUP_PLUGIN_FACTORY(); }
