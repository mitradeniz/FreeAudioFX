#include "plugin/RhythmicAcidProcessor.h"

#if JucePlugin_Build_Standalone
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    auto* processor = new oap::RhythmicAcidProcessor();
   #if JucePlugin_Build_Standalone
    // The AUDIO page shows the standalone app's sound card settings (in a plugin there is no holder: nullptr).
    processor->standaloneDevices = [] () -> juce::AudioDeviceManager*
    {
        auto* holder = juce::StandalonePluginHolder::getInstance();
        return holder != nullptr ? &holder->deviceManager : nullptr;
    };
    processor->standaloneMuteInput = [] () -> juce::Value*
    {
        auto* holder = juce::StandalonePluginHolder::getInstance();
        return holder != nullptr ? &holder->getMuteInputValue() : nullptr;
    };
   #endif
    return processor;
}
