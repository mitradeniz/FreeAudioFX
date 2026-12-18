oap_add_plugin(RhythmicAcid
    PRODUCT_NAME    "OAP Rhythmic Acid"
    PLUGIN_CODE     Rhac
    DESCRIPTION     "Acid and rave groovebox: sequencer, drum and synth machines, sampler (phase 0 host test build)"
    VST3_CATEGORIES Instrument Synth Drum
    STANDALONE
    SYNTH
    MIDI_INPUT
    MIDI_OUTPUT
    KEYBOARD_FOCUS
    FOLDER          instruments
    ICON            icon.png
    SOURCES         RhythmicAcidPlugin.cpp
    LIBRARIES       oap_fx)
