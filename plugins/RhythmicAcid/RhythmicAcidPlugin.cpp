#include "plugin/RhythmicAcidProcessor.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new oap::RhythmicAcidProcessor();
}
