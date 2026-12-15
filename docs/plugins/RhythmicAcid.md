# OAP Rhythmic Acid (in development)

<p align="center"><img src="../assets/rhythmic-acid-phase0.png" width="100%" alt="OAP Rhythmic Acid's phase 0 test panel while a DAW plays it: the clock, eight channel outputs, the sidechain meter, MIDI and the computer keyboard"></p>

Rhythmic Acid will be the collection's groovebox: a sequencer, drum machines,
an acid line, a bass, a space pad and a sampler in one instrument, made for
acid, rave and sci-fi sounds. It runs as a plugin in your DAW (VST3, and AU
on macOS) and as a standalone app. Later it will listen to the instrument you
play and answer it (**funny mode**), and fit its rhythm to yours (**sync
mode**).

> [!NOTE]
> This is **phase 0**, a host test build. It plays simple test tones, not the
> finished sounds. It is there to find out what each DAW does with a
> groovebox (separate outputs, a sidechain input, MIDI in and out, keys from
> the computer keyboard) before the real machines are built on top of it.

- [What is already fixed](#what-is-already-fixed)
- [The test panel](#the-test-panel)
- [Notes and keys](#notes-and-keys)
- [Testing it in your DAW](#testing-it-in-your-daw)
- [What comes next](#what-comes-next)

## What is already fixed

These parts will not change any more, so projects you make with the test
build keep their routing and automation:

- **12 channels.** Version 1 uses eight: KICK, SNARE, HATS, PERC, ACID, BASS,
  PAD and SAMPLER. Channels 9-12 are kept for later machines.
- **13 stereo outputs:** *Main*, then one per channel (*Kick* ... *Channel 12*).
  A channel plays on the main mix unless its **Output** is set to *Own Output*
  and your DAW has that output switched on.
- **One sidechain input** (stereo or mono): the input funny mode will listen to.
- **MIDI in and MIDI out.**
- **Parameters:** Level, Pan, Mute and Output for each of the 12 channels,
  then Master Level and Tempo (the tempo of the own clock when the DAW gives
  none).

## The test panel

| Part | What it shows |
| --- | --- |
| **Clock** | Whether the DAW's transport, the own clock or nothing is running, the tempo and where in the bar it is. The 16 steps show the **test pattern**: every channel plays once per bar on its own step (KICK on 1, SNARE on 3 ... SAMPLER on 15), so each output can be told apart. **PLAY OWN CLOCK** runs the pattern without the DAW's transport (in the standalone app, or with the DAW stopped). |
| **Outputs** | A light for each channel when it plays, and where it goes: *MAIN*, *OWN OUTPUT*, or *MAIN (OFF)* when the channel wants its own output but the DAW has it switched off. **OWN** sends a channel to its own output, **M** mutes it. |
| **Sidechain input** | *input is off*, *on, silent* or *signal*, with a meter. |
| **MIDI** | The last note received. **SEND TEST NOTES** sends a note on every step of the test pattern, on MIDI channels 1-8 (one per channel). |
| **Computer keyboard** | Whether keys reach the plugin, and the last key pressed. |

## Notes and keys

MIDI notes play the channels through the default key zones (the same as the
key map will have):

| Notes | Plays |
| --- | --- |
| C1, D1, F#1, A1 | KICK, SNARE, HATS, PERC |
| C2-B2 | BASS, at the note's pitch |
| C3-B4 | ACID, at the note's pitch; hit harder than velocity 90 and the PAD plays too |
| C5-C6 | SAMPLER |

Note names follow Ableton Live (C3 = MIDI note 60); some DAWs call that note C4.

With the panel clicked, the **computer keyboard** plays too, laid out like
Live's: the home row **A S D F G H J K L Ş İ** plays white keys from C3, the
row above (**W E T Y U O P Ü**) the black keys. On a US keyboard use **;** and
**'** in place of Ş and İ. **Z X C V B** play the kick, snare, hats, perc and
sampler, and **Space** starts and stops the own clock. Shortcuts with Cmd or
Ctrl are left to the DAW.

## Testing it in your DAW

1. **Outputs.** Load **OAP Rhythmic Acid** on an instrument (MIDI) track and
   start the transport: you hear the test pattern on that track. Click **OWN**
   on KICK, then give the kick output a track of its own in your DAW (see the
   table). The kick should now play only there.
2. **Sidechain.** Send an audio track (your guitar, say) to the plugin's
   sidechain input. The meter should move.
3. **MIDI in.** Play notes from a MIDI keyboard or your DAW's own on-screen or
   computer keyboard. The MIDI panel shows them.
4. **MIDI out.** Switch on **SEND TEST NOTES**, take the MIDI coming out of
   the Rhythmic Acid track on a second MIDI track, and put any instrument there.
5. **Computer keyboard.** Click the panel and press keys. Note which ones your
   DAW keeps for itself (Space usually starts the DAW's transport).
6. **Standalone.** Open the app and click **PLAY OWN CLOCK**. Here the
   computer keyboard always reaches the plugin.

| DAW | A track for one output | Sidechain | MIDI out |
| --- | --- | --- | --- |
| **Ableton Live** | On an audio track, set *Audio From* to the Rhythmic Acid track, then pick the output (for example *Kick*) in the chooser below it. | Phase 0 checks how Live offers it for instruments. | On a MIDI track, set *MIDI From* to the Rhythmic Acid track; phase 0 checks that the plugin's MIDI shows up there. |
| **Logic Pro** | Load the plugin's *Multi Output* version, then add aux channels with the **+** on the instrument's channel strip in the mixer. | The *Side Chain* menu in the plugin window's header, where Logic offers one. | As far as we know, Logic does not route MIDI from instrument plugins to other tracks; phase 0 checks it. |
| **REAPER** | Use the plugin's pin connector (the I/O button) to send outputs to more track channels, then route those channels to other tracks. | Send audio to the track and connect it to the plugin's sidechain pins in the pin connector. | MIDI from the plugin goes on down the FX chain and through the track's MIDI sends. |
| **Other DAWs** | Look up "multi-output instruments" in your DAW's manual. | Look up "sidechain" for instruments. | Look up "MIDI output from plugins". |

What your DAW did is worth sharing in the project's GitHub Discussions: the
results decide how the finished panel and routing will work.

## What comes next

| Phase | What it brings |
| --- | --- |
| 0 | Host test build (this one) |
| 1 | The sequencer: 16-128 steps, parameter locks, probability, swing, patterns and scenes |
| 2 | The channels and their machines: four drum machines, the acid line, the bass, the space pad |
| 3 | The sampler: slices, pitch, reverse, recording from the input |
| 4 | Effects and the mix: delay, reverb, drive, sidechain ducking |
| 5 | The real panel, MIDI learn, scale lock and the key map (on top of the panel, and as a full page) |
| **1.0** | **The first release** |
| 6 | Funny mode and sync mode: listening to your instrument |
| 7-11 | Performance tools, rave, sci-fi and space machines, external MIDI devices, MIDI clock and Ableton Link |
