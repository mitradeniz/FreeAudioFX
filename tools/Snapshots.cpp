// Renders the editor of every generic plugin (pedals, Pedalboard, effect amps,
// Looper, Rhythmic Acid) to PNG files. Used to produce the documentation images:
//
//   oap_snapshots <output-folder> [scale]

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "amps/EffectAmpProcessor.h"
#include "fx/Effect.h"
#include "plugin/LooperProcessor.h"
#include "plugin/PedalProcessor.h"
#include "plugin/PedalboardProcessor.h"
#include "plugin/RhythmicAcidProcessor.h"
#include "ui/LooperEditor.h"
#include "ui/RhythmicAcidEditor.h"

#include <cmath>
#include <cstdio>

namespace
{
void save (juce::AudioProcessor& processor, const juce::File& file, float scale)
{
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditorAndMakeActive());
    if (editor == nullptr)
        return;

    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat png;
    png.writeImageToStream (image, out);
    std::printf ("wrote %s (%dx%d)\n", file.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    processor.editorBeingDeleted (editor.get());
}

// The Looper is shown at work: a short session is played into it, with a
// picture taken at each stage.
void saveLooper (const juce::File& dir, float scale)
{
    using Switch = oap::LooperProcessor::Switch;
    constexpr double rate = 48000.0;
    constexpr int block = 480;

    oap::LooperProcessor looper;
    looper.prepareToPlay (rate, block);

    std::unique_ptr<juce::AudioProcessorEditor> editor (looper.createEditorAndMakeActive());
    auto* view = dynamic_cast<oap::ui::LooperEditor*> (editor.get());
    if (view == nullptr)
        return;

    const auto shot = [&] (const char* name)
    {
        view->refresh();
        const auto file = dir.getChildFile (name);
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat png;
        png.writeImageToStream (image, out);
        std::printf ("wrote %s (%dx%d)\n", file.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());
    };

    // Something like a guitar: plucked notes, two to the beat at 120 BPM.
    std::int64_t now = 0;
    const auto play = [&] (double seconds, float level, int transpose)
    {
        static constexpr int notes[] = { 0, 7, 12, 7, 3, 10, 15, 10 };
        juce::AudioBuffer<float> buffer (2, block);
        juce::MidiBuffer midi;

        for (int blocks = (int) std::lround (seconds * rate / block); blocks > 0; --blocks)
        {
            for (int i = 0; i < block; ++i)
            {
                const double t = (double) (now + i) / rate;
                const double index = std::floor (t * 4.0), inNote = t - index * 0.25;
                const double freq = 110.0 * std::pow (2.0, (notes[(int) index % 8] + transpose) / 12.0);
                const double phase = juce::MathConstants<double>::twoPi * freq * inNote;
                const auto x = (float) (level * std::exp (-inNote * 9.0) * (std::sin (phase) + 0.4 * std::sin (2.0 * phase)));
                buffer.setSample (0, i, x);
                buffer.setSample (1, i, x);
            }

            looper.processBlock (buffer, midi);
            now += block;
            if (blocks % 3 == 0)
                view->refresh(); // what the editor's timer does
        }
    };

    const auto tap = [&] { looper.sendSwitch (Switch::mainDown); looper.sendSwitch (Switch::mainUp); };

    shot ("looper-empty.png");

    tap();                       // record
    play (3.0, 0.6f, 0);
    shot ("looper-recording.png");
    play (1.0, 0.6f, 0);

    tap();                       // play
    play (1.0, 0.0f, 0);
    tap();                       // overdub
    play (4.0, 0.45f, 12);
    tap();                       // play
    play (0.5, 0.0f, 0);
    juce::Thread::sleep (500);   // the picture of the loop is made in the background
    play (2.3, 0.0f, 0);
    shot ("looper.png");

    play (1.2, 0.0f, 0);
    tap();                       // overdub again
    play (2.2, 0.5f, 19);
    shot ("looper-overdub.png");

    // An auto loop with the Rock groove: count-in, two bars, then two more layers.
    const auto set = [&looper] (const char* id, float value)
    {
        auto* p = looper.getParameters().getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    };
    looper.sendSwitch (Switch::clear);
    play (0.6, 0.0f, 0);
    set ("autoloop", 3.0f);      // 3 layers
    set ("length", 4.0f);        // 2 bars
    set ("rhythm", 5.0f);        // Rock
    play (0.6, 0.0f, 0);
    tap();
    play (1.2, 0.0f, 0);
    shot ("looper-countin.png");
    play (0.8, 0.0f, 0);         // the count-in ends
    play (4.0, 0.6f, 0);         // two bars recorded
    play (2.6, 0.45f, 7);        // the first automatic layer
    shot ("looper-auto.png");

    looper.editorBeingDeleted (editor.get());
}

// Rhythmic Acid's working panel while a host plays it: the demo groove at
// 128 BPM, the kick and snare on their own outputs, a key from the computer
// keyboard, a MIDI note, a signal on the sidechain and a one-bar loop.
void saveRhythmicAcid (const juce::File& dir, float scale)
{
    constexpr double rate = 48000.0, bpm = 128.0;
    constexpr int block = 400;

    struct Head : juce::AudioPlayHead
    {
        double beat = 0.0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (128.0);
            info.setIsPlaying (true);
            info.setPpqPosition (beat);
            return info;
        }
    } head;

    oap::RhythmicAcidProcessor groovebox;
    groovebox.setPlayHead (&head);
    groovebox.prepareToPlay (rate, block);
    groovebox.setMidiOutTest (true);
    groovebox.uiScale = 1.0f;
    for (int c : { 0, 1 })
        groovebox.getParameters().getParameter (oap::RhythmicAcidProcessor::outputId (c))->setValueNotifyingHost (1.0f);
    groovebox.getParameters().getParameter ("loop_length")->setValueNotifyingHost (0.25f);   // 1 bar

    std::unique_ptr<juce::AudioProcessorEditor> editor (groovebox.createEditorAndMakeActive());
    auto* view = dynamic_cast<oap::ui::RhythmicAcidEditor*> (editor.get());
    if (view == nullptr)
        return;

    juce::AudioBuffer<float> buffer (juce::jmax (groovebox.getTotalNumInputChannels(), groovebox.getTotalNumOutputChannels()), block);
    std::int64_t now = 0;
    for (int b = 0; b < 600; ++b)
    {
        buffer.clear();
        auto sidechain = groovebox.getBusBuffer (buffer, true, 0);
        for (int i = 0; i < block; ++i)
        {
            const double t = (double) (now + i) / rate;
            const auto x = (float) (0.3 * std::sin (6.283185307 * 196.0 * t) * std::exp (-3.0 * std::fmod (t, 0.5)));
            for (int c = 0; c < sidechain.getNumChannels(); ++c)
                sidechain.setSample (c, i, x);
        }

        juce::MidiBuffer midi;
        if (b == 120)
            midi.addEvent (juce::MidiMessage::noteOn (1, 50, (juce::uint8) 96), 0);
        if (b == 60)
            view->keyPressed (juce::KeyPress ('d', juce::ModifierKeys(), 'd'));
        if (b == 10)
            groovebox.sendLoopSwitch (oap::RhythmicAcidProcessor::LoopSwitch::down);
        if (b == 12)
            groovebox.sendLoopSwitch (oap::RhythmicAcidProcessor::LoopSwitch::up);

        groovebox.processBlock (buffer, midi);
        now += block;
        head.beat += block / rate * bpm / 60.0;
        if (b % 4 == 3)
            view->refresh();
    }

    view->refresh();
    const auto file = dir.getChildFile ("rhythmic-acid.png");
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat png;
    png.writeImageToStream (image, out);
    std::printf ("wrote %s (%dx%d)\n", file.getFullPathName().toRawUTF8(), image.getWidth(), image.getHeight());

    // The mix, with the pad selected and its sends.
    view->selectChannel (6);
    view->showBottom (1);
    view->getPanel().showMiddle (0, 3);
    view->refresh();
    const auto mixFile = dir.getChildFile ("rhythmic-acid-mix.png");
    const auto mixImage = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
    mixFile.deleteFile();
    juce::FileOutputStream mixOut (mixFile);
    png.writeImageToStream (mixImage, mixOut);
    std::printf ("wrote %s (%dx%d)\n", mixFile.getFullPathName().toRawUTF8(), mixImage.getWidth(), mixImage.getHeight());

    // Playing live with the key map on top, and the full key map.
    const auto save = [&] (const char* name)
    {
        view->refresh();
        const auto f = dir.getChildFile (name);
        const auto im = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
        f.deleteFile();
        juce::FileOutputStream o (f);
        png.writeImageToStream (im, o);
        std::printf ("wrote %s (%dx%d)\n", f.getFullPathName().toRawUTF8(), im.getWidth(), im.getHeight());
    };
    view->selectChannel (4);
    view->showBottom (2);
    view->getPanel().showMiddle (0, 1);
    view->getPanel().showKeyOverlay (true);
    save ("rhythmic-acid-keys.png");
    view->getPanel().showKeyOverlay (false);
    view->getPanel().showKeyPage (true);
    save ("rhythmic-acid-keymap.png");
    view->getPanel().showKeyPage (false);
    groovebox.getParameters().getParameter ("funny")->setValueNotifyingHost (1.0f);
    for (const auto* id : { "funny_chords", "funny_build" })
        groovebox.getParameters().getParameter (id)->setValueNotifyingHost (1.0f);
    view->showBottom (3);
    save ("rhythmic-acid-funny.png");
    for (const auto* id : { "funny_chords", "funny_build" })
        groovebox.getParameters().getParameter (id)->setValueNotifyingHost (0.0f);
    groovebox.storeScene (0);
    groovebox.storeScene (1);
    groovebox.editBank ([] (oap::groovebox::Bank& b) { b.song[0] = { 0, 2 }; b.song[1] = { 15, 1 }; b.songLength = 2; });
    view->showBottom (4);
    save ("rhythmic-acid-perform.png");
    view->selectChannel (8);
    groovebox.getParameters().getParameter (oap::RhythmicAcidProcessor::paramId (8, oap::groovebox::paramModel))->setValueNotifyingHost (1.0f / 3.0f);
    view->showBottom (2);
    view->getPanel().showMiddle (0, 0);
    save ("rhythmic-acid-rave.png");
    view->selectChannel (10);
    groovebox.getParameters().getParameter (oap::RhythmicAcidProcessor::paramId (10, oap::groovebox::paramInsert))->setValueNotifyingHost (0.2f);
    view->showBottom (1);
    view->getPanel().showMiddle (0, 3);
    save ("rhythmic-acid-space.png");
    view->showBottom (6);
    save ("rhythmic-acid-external.png");
    view->selectChannel (4);
    view->clickStep (3, true);
    view->getPanel().showMiddle (1);
    view->showBottom (7);
    save ("rhythmic-acid-loop.png");

    // A second acid on channel 12, with a line of its own.
    groovebox.setInstrument (11, oap::groovebox::Role::acid);   // (as its tile's menu does, without the message on the screen)
    view->selectChannel (11);
    groovebox.randomizeTrack (groovebox.getSelectedPattern(), 11, 7u);
    view->getPanel().showMiddle (0, 0);
    view->showBottom (2);
    save ("rhythmic-acid-instruments.png");

    // The sequencer with every channel's steps as rows.
    view->getPanel().showAllTracks (true);
    save ("rhythmic-acid-all-tracks.png");
    view->getPanel().showAllTracks (false);

    // The mixer, with the meters of a few blocks of music (the pattern playing again, not the loop).
    groovebox.getParameters().getParameter ("loop_replaces")->setValueNotifyingHost (0.0f);
    groovebox.getParameters().getParameter ("loop_level")->setValueNotifyingHost (0.0f);
    view->getPanel().showMixer (true);
    for (int b = 0; b < 46; ++b)
    {
        buffer.clear();
        juce::MidiBuffer midi;
        groovebox.processBlock (buffer, midi);
        head.beat += block / rate * bpm / 60.0;
        if (b % 3 == 2)
            view->refresh();
    }
    save ("rhythmic-acid-mixer.png");
    view->getPanel().showMixer (false);

    // The app's icon, big (the build makes the macOS and Windows icons from it) and small, as a dock shows it.
    for (const auto& [name, size] : { std::pair<const char*, int> { "rhythmic-acid-icon.png", 1024 }, { "rhythmic-acid-icon-small.png", 64 } })
    {
        juce::Image icon (juce::Image::ARGB, size, size, true);
        {
            juce::Graphics g (icon);
            oap::ui::drawRhythmicAcidIcon (g, { 0.0f, 0.0f, (float) size, (float) size });
        }
        const auto f = dir.getChildFile (name);
        f.deleteFile();
        juce::FileOutputStream o (f);
        png.writeImageToStream (icon, o);
        std::printf ("wrote %s (%dx%d)\n", f.getFullPathName().toRawUTF8(), size, size);
    }

    // AUDIO: quality, the output, the sound card (here as in a DAW) and the CPU.
    view->getPanel().showView (4);
    for (int b = 0; b < 46; ++b)
    {
        buffer.clear();
        juce::MidiBuffer midi;
        groovebox.processBlock (buffer, midi);
        head.beat += block / rate * bpm / 60.0;
        if (b % 3 == 2)
            view->refresh();
    }
    save ("rhythmic-acid-audio.png");

    // The ACID BOX on the first acid line, playing.
    view->selectChannel (4);
    view->getPanel().showView (5);
    view->getPanel().clickAcidBox (1, 5);   // (the sixth step chosen)
    for (int b = 0; b < 20; ++b)
    {
        buffer.clear();
        juce::MidiBuffer midi;
        groovebox.processBlock (buffer, midi);
        head.beat += block / rate * bpm / 60.0;
        if (b % 3 == 2)
            view->refresh();
    }
    save ("rhythmic-acid-acid-box.png");
    view->getPanel().showView (0);

    // The session grid with a few patterns from the styles, a row playing and a clip of its own on channel 12;
    // then an arrangement of them.
    const auto play = [&] (int blocks)
    {
        for (int b = 0; b < blocks; ++b)
        {
            buffer.clear();
            juce::MidiBuffer midi;
            groovebox.processBlock (buffer, midi);
            head.beat += block / rate * bpm / 60.0;
            if (b % 3 == 2)
                view->refresh();
        }
    };
    groovebox.applyStyle (1, true, 3u);   // ACID into A02
    groovebox.applyStyle (2, true, 4u);   // RAVE into A03
    groovebox.launchScene (1);
    play (250);
    groovebox.launchClip (11, 0);
    groovebox.launchClip (8, 2);
    play (250);
    groovebox.launchClip (6, -1);
    play (20);
    view->getPanel().showView (2);
    play (6);
    save ("rhythmic-acid-session.png");

    groovebox.setArrangeCells (-1, 0, 3, 1);
    groovebox.setArrangeCells (-1, 4, 7, 2);
    groovebox.setArrangeCells (-1, 8, 11, 1);
    groovebox.setArrangeCells (4, 4, 7, 1);
    groovebox.setArrangeCells (11, 0, 3, -1);
    groovebox.setArrangeCells (11, 8, 11, 0);
    groovebox.setArrangeCells (0, 3, 3, -1);
    groovebox.getParameters().getParameter ("arrange_mode")->setValueNotifyingHost (1.0f);
    view->getPanel().showView (3);
    play (60);
    save ("rhythmic-acid-arrange.png");
    view->getPanel().showView (0);

    // The LED screen's five scenes (faces, kaleidoscope, waves and rings, the sun and the Eye of Ra, the tunnel,
    // and the tunnel a moment later), two by three.
    {
        const juce::Rectangle<int> led (28, 136, 270, 76);
        const int w = (int) std::lround (led.getWidth() * scale), h = (int) std::lround (led.getHeight() * scale);
        const int gap = (int) std::lround (8.0f * scale);
        juce::Image strip (juce::Image::ARGB, 2 * w + gap, 3 * h + 2 * gap, true);
        {
            juce::Graphics g (strip);
            g.fillAll (juce::Colour (0xff111111));
            for (int scene = 0; scene < 6; ++scene)
            {
                groovebox.setScreenMode (oap::groovebox::LedScene::faces + std::min (scene, 4));
                play (40 + 13 * scene);
                const auto shot = editor->createComponentSnapshot (led, true, scale);
                g.drawImageAt (shot, (scene % 2) * (w + gap), (scene / 2) * (h + gap));
            }
        }
        groovebox.setScreenMode (oap::groovebox::LedScene::automatic);
        const auto f = dir.getChildFile ("rhythmic-acid-screen.png");
        f.deleteFile();
        juce::FileOutputStream o (f);
        png.writeImageToStream (strip, o);
        std::printf ("wrote %s (%dx%d)\n", f.getFullPathName().toRawUTF8(), strip.getWidth(), strip.getHeight());
    }

    // The PLAY strip's surface for each instrument, one under the other.
    {
        const juce::Rectangle<int> strip (20, 770, 1160, 120);
        static constexpr int channels[] = { 4, 5, 0, 7, 8, 9, 6, 10 };   // acid, bass, kick, sampler, rave, sci-fi, pad, space
        const int w = (int) std::lround (strip.getWidth() * scale), h = (int) std::lround (strip.getHeight() * scale);
        const int gap = (int) std::lround (6.0f * scale);
        juce::Image surfaces (juce::Image::ARGB, w, 8 * h + 7 * gap, true);
        {
            juce::Graphics g (surfaces);
            g.fillAll (juce::Colour (0xff111111));
            view->showBottom (2);
            for (int i = 0; i < 8; ++i)
            {
                view->selectChannel (channels[i]);
                play (6);
                view->refresh();
                g.drawImageAt (editor->createComponentSnapshot (strip, true, scale), 0, i * (h + gap));
            }
            view->selectChannel (4);
        }
        const auto f = dir.getChildFile ("rhythmic-acid-play-surfaces.png");
        f.deleteFile();
        juce::FileOutputStream o (f);
        png.writeImageToStream (surfaces, o);
        std::printf ("wrote %s (%dx%d)\n", f.getFullPathName().toRawUTF8(), surfaces.getWidth(), surfaces.getHeight());
    }

    // The phone layout: a phone-sized window, the panel filling its width, TOP, STEPS and PLAY one under the other.
    {
        const auto desktop = editor->getBounds();
        view->setCompactLayoutAllowed (true);
        editor->setSize (915, 412);
        const int w = (int) std::lround (915 * scale), h = (int) std::lround (412 * scale), gap = (int) std::lround (10.0f * scale);
        juce::Image phones (juce::Image::ARGB, w, 3 * h + 2 * gap, true);
        {
            juce::Graphics g (phones);
            g.fillAll (juce::Colour (0xff111111));
            for (int section = 0; section < 3; ++section)
            {
                view->showSection (section, false);
                play (12);
                g.drawImageAt (editor->createComponentSnapshot (editor->getLocalBounds(), true, scale), 0, section * (h + gap));
            }
        }
        view->showSection (oap::ui::RhythmicAcidEditor::sectionTop, false);
        view->setCompactLayoutAllowed (false);
        editor->setBounds (desktop);
        const auto f = dir.getChildFile ("rhythmic-acid-phone.png");
        f.deleteFile();
        juce::FileOutputStream o (f);
        png.writeImageToStream (phones, o);
        std::printf ("wrote %s (%dx%d)\n", f.getFullPathName().toRawUTF8(), phones.getWidth(), phones.getHeight());
    }

    groovebox.editorBeingDeleted (editor.get());
    groovebox.setPlayHead (nullptr);
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const auto dir = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "snapshots");
    const float scale = argc > 2 ? (float) std::atof (argv[2]) : 1.0f;
    dir.createDirectory();

    for (const auto* info : oap::fx::allEffects())
    {
        oap::PedalProcessor pedal (info->id);
        save (pedal, dir.getChildFile ("pedal-" + juce::String (info->id) + ".png"), scale);
    }

    for (const auto& model : oap::amps::allAmpModels())
    {
        oap::amps::EffectAmpProcessor amp (model.id);
        amp.prepareToPlay (48000.0, 512);
        save (amp, dir.getChildFile ("amp-" + juce::String (model.id) + ".png"), scale);
    }

    {
        oap::PedalboardProcessor board;
        board.prepareToPlay (48000.0, 512);
        save (board, dir.getChildFile ("pedalboard.png"), scale);
    }

    saveLooper (dir, scale);
    saveRhythmicAcid (dir, scale);

    return 0;
}
