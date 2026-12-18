# Shared helper so every plugin in the collection is configured the same way.
#
#   oap_add_plugin(<target>
#       PRODUCT_NAME    "OAP Something"
#       PLUGIN_CODE     Abcd            # 4 chars, exactly one upper-case letter, unique
#       DESCRIPTION     "What it does"
#       VST3_CATEGORIES Fx Distortion
#       [STANDALONE]                    # also build a standalone app
#       [SYNTH]                         # an instrument (AU music device)
#       [MIDI_INPUT] [MIDI_OUTPUT]      # takes / sends MIDI
#       [ICON icon.png]                 # an app icon (1024 px PNG, beside the CMakeLists)
#       [KEYBOARD_FOCUS]                # the editor wants keys from the computer keyboard
#       [FOLDER amps|pedals|tools]
#       SOURCES ...
#       LIBRARIES ...)                  # extra libraries to link (e.g. oap_fx)

set(OAP_COMPANY_NAME      "Open Audio Plugins")
set(OAP_MANUFACTURER_CODE "Oapl")
set(OAP_BUNDLE_PREFIX     "org.openaudioplugins")

set(OAP_ALL_PLUGINS "" CACHE INTERNAL "")

function(oap_add_plugin target)
    cmake_parse_arguments(ARG "STANDALONE;SYNTH;MIDI_INPUT;MIDI_OUTPUT;KEYBOARD_FOCUS" "PRODUCT_NAME;PLUGIN_CODE;DESCRIPTION;FOLDER;ICON" "VST3_CATEGORIES;SOURCES;LIBRARIES" ${ARGN})

    set(formats VST3)
    if(APPLE)
        list(APPEND formats AU)
    endif()
    if(ARG_STANDALONE)
        list(APPEND formats Standalone)
    endif()

    set(is_synth FALSE)
    set(au_type kAudioUnitType_Effect)
    if(ARG_SYNTH)
        set(is_synth TRUE)
        set(au_type kAudioUnitType_MusicDevice)
    endif()

    foreach(flag MIDI_INPUT MIDI_OUTPUT KEYBOARD_FOCUS)
        if(ARG_${flag})
            set(${flag} TRUE)
        else()
            set(${flag} FALSE)
        endif()
    endforeach()

    # An app icon (a 1024 px PNG): the build makes the macOS and Windows icons from it.
    set(icon_args)
    if(ARG_ICON)
        set(icon_args ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/${ARG_ICON}")
    endif()

    juce_add_plugin(${target}
        ${icon_args}
        COMPANY_NAME                "${OAP_COMPANY_NAME}"
        BUNDLE_ID                   "${OAP_BUNDLE_PREFIX}.${target}"
        PLUGIN_MANUFACTURER_CODE    ${OAP_MANUFACTURER_CODE}
        PLUGIN_CODE                 ${ARG_PLUGIN_CODE}
        PRODUCT_NAME                "${ARG_PRODUCT_NAME}"
        DESCRIPTION                 "${ARG_DESCRIPTION}"
        VERSION                     ${PROJECT_VERSION}
        FORMATS                     ${formats}
        IS_SYNTH                    ${is_synth}
        NEEDS_MIDI_INPUT            ${MIDI_INPUT}
        NEEDS_MIDI_OUTPUT           ${MIDI_OUTPUT}
        IS_MIDI_EFFECT              FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS ${KEYBOARD_FOCUS}
        VST3_CATEGORIES             ${ARG_VST3_CATEGORIES}
        AU_MAIN_TYPE                ${au_type}
        COPY_PLUGIN_AFTER_BUILD     ${OAP_COPY_PLUGINS}
        NEEDS_WEB_BROWSER           FALSE
        NEEDS_CURL                  FALSE)

    target_sources(${target} PRIVATE ${ARG_SOURCES})
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")

    target_link_libraries(${target}
        PRIVATE
            ${ARG_LIBRARIES}
            oap_shared_ui
            oap_juce
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)

    if(NOT ARG_FOLDER)
        set(ARG_FOLDER plugins)
    endif()
    set_target_properties(${target} PROPERTIES FOLDER "${ARG_FOLDER}")

    set(OAP_ALL_PLUGINS ${OAP_ALL_PLUGINS} ${target} CACHE INTERNAL "")
endfunction()
