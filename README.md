<p align="center">
  <img src="docs/assets/hero.svg" width="100%" alt="Open Audio Plugins: free instruments, guitar amps and effects for your DAW">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/status-early%20development-ff5a1f?style=flat-square" alt="Status: early development">
  <img src="https://img.shields.io/badge/formats-VST3%20%7C%20AU%20%7C%20Standalone-19b3a3?style=flat-square" alt="Formats: VST3, AU, Standalone">
  <img src="https://img.shields.io/badge/macOS%20%7C%20Windows%20%7C%20Linux-555?style=flat-square" alt="Platforms: macOS, Windows, Linux">
  <img src="https://img.shields.io/badge/built%20with-JUCE%209%20%C2%B7%20C%2B%2B17-555?style=flat-square" alt="Built with JUCE 9 and C++17">
  <img src="https://img.shields.io/badge/plugins-46-ff5a1f?style=flat-square" alt="46 plugins">
  <img src="https://img.shields.io/badge/price-free-2ea44f?style=flat-square" alt="Price: free">
</p>

<p align="center">
  <b>Open your DAW, plug in your guitar or press play, turn some knobs.</b><br>
  Open Audio Plugins is a growing collection of free, open audio plugins: practical tools with clear interfaces,<br>
  reliable performance and no unnecessary restrictions. 🎸<br><br>
  <b>1 groovebox · 23 amps · 20 pedals · Pedalboard · Looper</b><br>
  VST3 · Audio Unit · Standalone, on macOS, Windows and Linux
</p>

<p align="center">
  <a href="#the-collection">The collection</a> ·
  <a href="#works-with">Works with</a> ·
  <a href="#quick-start">Quick start</a> ·
  <a href="#step-by-step">Step-by-step guide</a> ·
  <a href="#tone-recipes">Tone recipes</a> ·
  <a href="#looping">Looping</a> ·
  <a href="#troubleshooting">Troubleshooting</a> ·
  <a href="#roadmap">Roadmap</a>
</p>

> [!NOTE]
> **Early development.** There are no downloadable builds yet, so for now you build the plugins yourself.
> Don't worry: it's copy-paste, about 15 minutes, mostly waiting. The [step-by-step guide](#step-by-step) covers every click.

---

<a id="the-collection"></a>
## 🎛️ The collection

| | What | Plugins |
| --- | --- | --- |
| 🎹 | **[Instruments](#instruments)** | Rhythmic Acid, a groovebox (in development), also as an Android app |
| 🔥 | **[Amps](#amps)** | Drive Amp, Clean Amp and 21 effect amps |
| 🦶 | **[Pedals](#pedals)** | 20 pedals, and the Pedalboard to chain them |
| 🔁 | **[Looper](#looper)** | Looper |

Every plugin is separate, so you can mix them freely: pedals into an amp, the Looper after it, Rhythmic Acid on a MIDI track next to your guitar.

<a id="instruments"></a>
### 🎹 Instruments

#### OAP Rhythmic Acid: a groovebox for acid, rave, dark techno and sci-fi

<img src="docs/assets/rhythmic-acid-icon.png" width="96" align="right" alt="Rhythmic Acid's app icon: the Eye of Ra on the gold disk of Ra with a ring of flames, on a matte black tile">

<p align="center">
  <img src="docs/assets/rhythmic-acid.png" width="100%" alt="OAP Rhythmic Acid, a matte black panel: Ra's sun disk in the corners, the Eye of Ra by the name, PLAY, REC and LOOP over a psychedelic LED screen with three smiling faces, a screen with the state of everything, the patterns, twelve channels, the step sequencer, a page of knobs and the keyboard">
</p>

Drum machines, an acid line, a bass, pads, a sampler and three wild synths, driven by a step sequencer. Put it on a MIDI track, press play, and start turning knobs. A small screen shows what is going on, a psychedelic LED screen draws the sound, Ra's sun disk burns softly in the corners and flares on the beat, and the Eye of Ra watches over the matte black case.

<p align="center">
  <img src="docs/assets/rhythmic-acid-screen.png" width="80%" alt="The LED screen's scenes: geometric smiling faces, a spiralling kaleidoscope, a rainbow wave with rings, the sun disks around the Eye of Ra, and the chequered tunnel">
</p>

- **12 channels, 11 instruments:** kick, snare, hats, perc, acid, bass, pad, sampler, RAVE (hoover, stabs, piano, organ), SCI-FI (ring mod, lasers) and SPACE (brass, strings, choir, vocoder). Any channel can play any of them: add a second acid line next to the first.
- **A low end you feel:** rumble, hard and boom kicks; sub, grit and reese basses. Most of it sits below 100 Hz: thin on laptop speakers, a punch in the chest on a big system. **TIGHT LOW** on the master cuts the useless rumble under 28 Hz and keeps the bass mono.
- **An acid box:** the acid line the way the classic bassline boxes write it: 16 steps with note, octave up/down, accent, slide and note/tie/rest, its knobs, its own RUN/STOP in time, step-by-step writing from a keyboard, live transpose from the next bar, an acid line generator and a chain of patterns.
- **Each instrument played its own way:** the PLAY strip changes with the instrument: an acid line keyboard with ACCENT and SLIDE, drum pads with the kit and tuned hits, slice pads for the sampler, chord pads on the scale for RAVE, a ribbon for SCI-FI, keys with HOLD for the pad.
- **A sequencer for live playing:** drag to paint steps, drag a step to move it, right-drag to clear, every channel's track at once in ALL TRACKS; parameter locks per step, trig conditions and fills, scenes with a crossfader, song mode, stutter and tape stop.
- **Session, arrangement and mixer pages:** launch each channel's patterns as clips, paint them along the bars, and mix with faders and meters.
- **Looping, from the keyboard:** **Return** records what you play into the looping pattern (**R** undoes it), **Q** loops the mix or your guitar in bars (again: play, again: stop), and held keys repeat the last beat, half bar or bar.
- **Timing help:** notes you play a little early land on the beat, and the screen shows how early or late you were, in ms.
- **Styles, dark and fast first:** dark techno (140), hard techno (150), brutalist (160), industrial (155), noir rave (155), French electro, cyber noir, then techno, acid, rave and drum & bass (the lighter ones under OTHER STYLES): one click sets every sound, the tempo and a starter pattern, with snare and kick blasts into every fourth bar in the hard ones.
- **Sound quality you choose:** ECO, HIGH or ULTRA oversampling for the acid filter, the drives, the hard kick and the grit bass; a limiter with a ceiling you set, the headroom and how hard it limits on the **AUDIO** page, with the sound card, latency and CPU.
- **A psychedelic LED screen:** a small matrix of colour LEDs that draws the sound, with colour trails that drift and turn: geometric smiling faces that squash on the kick and grin with the bass, a kaleidoscope, waves and rings, the sun disks around the Eye of Ra and a spiral tunnel. It breathes on every beat, bursts on a drop and hears the hits in the sound itself. Click it for the next scene; on AUTO it changes every eight bars.
- **Funny mode:** it listens to your guitar and answers: follows your key, chords and tempo, builds the song on how hard you play, echoes your phrases, always in key and in time.
- **Mix and routing:** delay and reverb sends, sidechain ducking, an insert effect per channel, 13 outputs, MIDI out, MIDI clock and CV/gate.

<details>
<summary><b>▶️ Build and run just Rhythmic Acid</b></summary>
<br>

Already built the collection once (see the [quick start](#quick-start))? This gets the latest version and rebuilds only the groovebox: VST3, Audio Unit and the standalone app. On a Mac they are copied into your plug-in folders automatically.

```bash
cd FreeAudioFX
git pull
cmake --build build --target RhythmicAcid_All
```

Open the standalone app (macOS), then click **PLAY**:

```bash
open "build/plugins/RhythmicAcid/RhythmicAcid_artefacts/Release/Standalone/OAP Rhythmic Acid.app"
```

In **Ableton Live**: restart Live (or **Settings → Plug-Ins → Rescan**), drop **OAP Rhythmic Acid** on a **MIDI track** and press Live's play: the demo groove plays. Live doesn't list the Audio Unit? Check it with `auval -v aumu Rhac Oapl`.

<sub>🤖 Android: see **📱 Rhythmic Acid on your phone** just below. 🪟 Windows: `cmake --build build --config Release --target RhythmicAcid_All`, then copy `build\plugins\RhythmicAcid\RhythmicAcid_artefacts\Release\VST3\OAP Rhythmic Acid.vst3` into `C:\Program Files\Common Files\VST3` as administrator. 🐧 Linux: the same `cmake --build` line, then `cp -r "build/plugins/RhythmicAcid/RhythmicAcid_artefacts/Release/VST3/OAP Rhythmic Acid.vst3" ~/.vst3/`.</sub>

Then try what's new: **ACID BOX** in the header (write a line step by step, slides and ties, RUN/STOP, TRANSPOSE, GENERATE, CHAIN), **STYLE > BRUTALIST** or **HARD TECHNO** (the app's tempo follows), the **AUDIO** page (ECO / HIGH / ULTRA, the limiter's ceiling and headroom, the sound card in the app), and the new Eye of Ra icon in the Dock; in the sequencer drag across the steps to set them, drag a set step to move it, right-drag to clear, turn pages with the wheel and click **ALL TRACKS** to see every channel at once; in the standalone app drag the tempo on the screen (double-click to type it). Also click the **LED screen** under PLAY / REC / LOOP through its scenes, **DARK TECHNO**, **INDUSTRIAL** or **FRENCH ELECTRO** (on headphones or a system with a sub), the kick's and the bass's **Model** knob, **MIXER**, **SESSION** and **ARRANGE** in the header, the arrow on a channel (or **+ ADD**) for a second acid, and **CHORDS** and **BUILD** in the FUNNY strip with your guitar on the sidechain. A checklist for each part is in the manual: [testing it in your DAW](docs/plugins/RhythmicAcid.md#testing-it-in-your-daw).

</details>

<a id="rhythmic-acid-on-your-phone"></a>
<details>
<summary><b>📱 Rhythmic Acid on your phone (Android, early test build)</b></summary>
<br>

<p align="center">
  <img src="docs/assets/rhythmic-acid-phone.png" width="70%" alt="Rhythmic Acid on a phone in landscape, three times: the panel fills the width beside a rail of TOP, STEPS, PLAY and ALL buttons, showing the transport with the LED screen and the patterns, then the channels, sequencer and knobs, then the keyboard and the playing strips">
</p>

The same groovebox runs as an app on Android phones and tablets, sound, styles, LED screen and all. On a phone the panel fills the screen's width, big enough to touch, and the rail on the right moves between its parts:

| Button | What you see |
| --- | --- |
| **TOP** | The transport (PLAY, REC, LOOP) with the LED screen, the status screen and the patterns |
| **STEPS** | The channels, the step sequencer and the page of knobs |
| **PLAY** | Down to the keyboard and the strips (LOOP, PERFORM, SONG, SAMPLER, MIX, FUNNY) |
| **ALL** | The whole panel at once (small) |

On a tablet the whole panel fits and the rail stays away. To put it on your phone (you need a computer with Android Studio; there is no store version yet):

1. Build the collection once with CMake (the [quick start](#quick-start)), so JUCE is downloaded.
2. Install [Android Studio](https://developer.android.com/studio). On the phone: **Settings → About phone**, tap **Build number** seven times, then switch on **Developer options → USB debugging**, and connect it with a cable.
3. In Android Studio, **Open** the folder `plugins/RhythmicAcid/Projucer/Builds/Android` (on a Mac: <kbd>Cmd</kbd>+<kbd>Shift</kbd>+<kbd>G</kbd> in the Open window and paste the path). Wait for the Gradle sync; accept any licence or install prompt.
4. Choose your phone at the top and press **Run** (▶). The first build takes a few minutes; then *OAP Rhythmic Acid* opens on the phone.

Use headphones, and allow the microphone if you want funny mode or the loop's *Input* to hear you. Still missing on a phone: the right-click menus (MIDI learn, a few lists) and the computer keyboard's shortcuts; the PLAY strip's keyboard works by touch. All the details: [building for Android](docs/BUILDING.md#android-rhythmic-acid-as-an-app-early-test-build).

</details>

> [!NOTE]
> Rhythmic Acid is still being tested in DAWs, so things can change. 📖 [Rhythmic Acid manual](docs/plugins/RhythmicAcid.md)

<a id="amps"></a>
### 🔥 Amps

<p align="center">
  <img src="docs/assets/drive-amp-demo.gif" width="49%" alt="OAP Drive Amp: knobs being turned, the boost switched on, and every knob double-clicked back to its default">
  <img src="docs/assets/clean-amp-demo.gif" width="49%" alt="OAP Clean Amp: Bright switched on, Volume, Treble, Reverb and Master turned up, then reset">
</p>

- 🔥 **Drive Amp:** from crunch to saturated leads. Gate, Tight and Boost, a four-stage tube preamp, and power-tube sag.
- 💎 **Clean Amp:** glassy cleans that break up when you dig in. Bright switch, stereo room reverb, spongy power amp.

Both have built-in 4x12, 2x12 and 1x12 cabinets, or load your own impulse response.

<a id="effect-amps"></a>
**🌈 Effect amps: one sound, one plugin.** Each is an amp voiced for one genre plus the effects that genre is known for, boiled down to a few knobs, with its own artwork.

<p align="center">
  <img src="docs/assets/effect-amps.gif" width="100%" alt="Every OAP effect amp shown one after another">
</p>

Dream · Dub · Space Delay · Black Metal · Warm Rock · Surf · Shoegaze · Arena · Stereo Jazz · Doom · Crunch · 8-Bit · Knight · Heavy Metal · Synthwave · Western · Funk · Pharaoh · Sakura · Persian · Choir

📖 [Drive Amp](docs/plugins/DriveAmp.md) · [Clean Amp](docs/plugins/CleanAmp.md) · [Effect amps](docs/plugins/EffectAmps.md)

<details>
<summary><b>🖼️ Every effect amp: its sound, its effects, its artwork</b></summary>
<br>

| Amp | Sounds like | Built-in effects |
| --- | --- | --- |
| 🌌 **Dream** | Dream-pop and ambient cleans | chorus, ping-pong echo, shimmer |
| 🌴 **Dub** | Reggae skanks and dub throws | runaway tape echo, spring |
| 🛸 **Space Delay** | Space-rock crunch | three-head tape echo, spring |
| 🖤 **Black Metal** | Cold, trebly buzzsaw | gate, cathedral hall |
| 🥃 **Warm Rock** | British crunch, classic-rock leads | analog delay, plate |
| 🏄 **Surf** | Twangy, drippy instrumentals | spring, tremolo |
| 🌫️ **Shoegaze** | A wall of fuzz and wash | fuzz, vibrato, huge hall |
| 🏟️ **Arena** | 80s stadium leads | gate, chorus, ping-pong delay, plate |
| 🎷 **Stereo Jazz** | Pristine solid-state cleans | chorus / vibrato, spring |
| 🌋 **Doom** | Fuzz into a cranked amp | gate, fuzz, slow phaser, room |
| 🍸 **Crunch** | Plexi crunch, rock'n'roll, punk | treble booster, room |
| 👾 **8-Bit** | Chiptune and game music | square-wave synth, bit crusher, echo |
| 🛡️ **Knight** | Heroic power-metal leads | gate, harmony voice, echo, hall |
| ⚡ **Heavy Metal** | 80s heavy metal | gate, tight boost, delay, plate |
| 🌆 **Synthwave** | Neon 80s cleans | chorus, flanger, synced echo, plate |
| 🤠 **Western** | Twang and desert themes | slapback, tremolo, spring |
| 🪩 **Funk** | Funk, disco, neo-soul | compressor, envelope filter, phaser |
| 🏺 **Pharaoh** | Desert crunch with an oud-like bite | tape echo, slow phaser, temple hall |
| 🌸 **Sakura** | City pop and J-rock cleans | compressor, chorus, echo, plate |
| 🕌 **Persian** | Silky clean with an octave sparkle | octave voice, echo, palace hall |
| ⛪ **Choir** | Heavenly swells | choir shimmer, cathedral reverb |

<table>
  <tr>
    <td width="50%"><img src="docs/assets/amps/dream.png" width="100%" alt="OAP Dream Amp"><br><sub>🌌 <b>Dream Amp</b></sub></td>
    <td width="50%"><img src="docs/assets/amps/dub.png" width="100%" alt="OAP Dub Amp"><br><sub>🌴 <b>Dub Amp</b></sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/assets/amps/spacedelay.png" width="100%" alt="OAP Space Delay Amp"><br><sub>🛸 <b>Space Delay Amp</b></sub></td>
    <td width="50%"><img src="docs/assets/amps/blackmetal.png" width="100%" alt="OAP Black Metal Amp"><br><sub>🖤 <b>Black Metal Amp</b></sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/assets/amps/warmrock.png" width="100%" alt="OAP Warm Rock Amp"><br><sub>🥃 <b>Warm Rock Amp</b></sub></td>
    <td width="50%"><img src="docs/assets/amps/surf.png" width="100%" alt="OAP Surf Amp"><br><sub>🏄 <b>Surf Amp</b></sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/assets/amps/shoegaze.png" width="100%" alt="OAP Shoegaze Amp"><br><sub>🌫️ <b>Shoegaze Amp</b></sub></td>
    <td width="50%"><img src="docs/assets/amps/arena.png" width="100%" alt="OAP Arena Amp"><br><sub>🏟️ <b>Arena Amp</b></sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/assets/amps/stereojazz.png" width="100%" alt="OAP Stereo Jazz Amp"><br><sub>🎷 <b>Stereo Jazz Amp</b></sub></td>
    <td width="50%"><img src="docs/assets/amps/doom.png" width="100%" alt="OAP Doom Amp"><br><sub>🌋 <b>Doom Amp</b></sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/assets/amps/crunch.png" width="100%" alt="OAP Crunch Amp"><br><sub>🍸 <b>Crunch Amp</b></sub></td>
    <td width="50%"><img src="docs/assets/amps/eightbit.png" width="100%" alt="OAP 8-Bit Amp"><br><sub>👾 <b>8-Bit Amp</b></sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/assets/amps/knight.png" width="100%" alt="OAP Knight Amp"><br><sub>🛡️ <b>Knight Amp</b></sub></td>
    <td width="50%"><img src="docs/assets/amps/heavymetal.png" width="100%" alt="OAP Heavy Metal Amp"><br><sub>⚡ <b>Heavy Metal Amp</b></sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/assets/amps/synthwave.png" width="100%" alt="OAP Synthwave Amp"><br><sub>🌆 <b>Synthwave Amp</b></sub></td>
    <td width="50%"><img src="docs/assets/amps/western.png" width="100%" alt="OAP Western Amp"><br><sub>🤠 <b>Western Amp</b></sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/assets/amps/funk.png" width="100%" alt="OAP Funk Amp"><br><sub>🪩 <b>Funk Amp</b></sub></td>
    <td width="50%"><img src="docs/assets/amps/pharaoh.png" width="100%" alt="OAP Pharaoh Amp"><br><sub>🏺 <b>Pharaoh Amp</b></sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/assets/amps/sakura.png" width="100%" alt="OAP Sakura Amp"><br><sub>🌸 <b>Sakura Amp</b></sub></td>
    <td width="50%"><img src="docs/assets/amps/persian.png" width="100%" alt="OAP Persian Amp"><br><sub>🕌 <b>Persian Amp</b></sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/assets/amps/choir.png" width="100%" alt="OAP Choir Amp"><br><sub>⛪ <b>Choir Amp</b></sub></td>
    <td width="50%"></td>
  </tr>
</table>

</details>

<a id="pedals"></a>
### 🦶 Pedals

<p align="center">
  <img src="docs/assets/pedals-everyday.png" width="100%" alt="The twelve everyday OAP pedals">
</p>

- **Everyday:** Compressor · Boost · Overdrive · Distortion · Fuzz · Chorus · Flanger · Phaser · Tremolo · Delay · Reverb · Wah
- **Advanced:** Shimmer · Tape Echo · Pitch Shifter · Envelope Filter · Rotary · Freeze · Guitar Synth · Lo-Fi
- <a id="pedalboard"></a>**Pedalboard:** any eight pedals in one plugin, in any order, saved with your project.

📖 [Pedal manual](docs/plugins/Pedals.md) · [Pedalboard manual](docs/plugins/Pedalboard.md)

<details>
<summary><b>🖼️ See the advanced pedals and the Pedalboard</b></summary>
<br>

<p align="center">
  <img src="docs/assets/pedals-advanced.png" width="70%" alt="The eight advanced OAP pedals">
</p>

<p align="center">
  <img src="docs/assets/pedalboard.png" width="100%" alt="OAP Pedalboard with Compressor, Overdrive, Chorus, Delay and Reverb loaded">
</p>

</details>

<a id="looper"></a>
### 🔁 Looper

<p align="center">
  <img src="docs/assets/looper-overdub.png" width="100%" alt="OAP Looper overdubbing a second layer onto a two-bar loop">
</p>

Click the big button to record, again to loop, again to play on top. Overdub with undo, loops in time with your project, a hands-free auto loop with a guide rhythm, and the loop saved with your project. [More below](#looping). 📖 [Looper manual](docs/plugins/Looper.md)

<details>
<summary><b>Which plugin should I pick?</b></summary>
<br>

| You want… | Pick | Start with |
| --- | --- | --- |
| Beats, acid lines, a jam partner | 🎹 Rhythmic Acid on a MIDI track | press play: the demo groove plays |
| Metal, djent, hard rock | 🔥 Drive Amp | the defaults, then **Boost** on |
| Classic rock crunch | 🥃 Warm Rock Amp, or 🔥 Drive Amp | the defaults / Drive Amp **Gain** 2-3 |
| Funk, pop, indie cleans | 💎 Clean Amp | the defaults |
| Jazz, new-wave cleans with chorus | 🎷 Stereo Jazz Amp | the defaults |
| Blues, "just breaking up" | 💎 Clean Amp | **Volume** 7-8 |
| Ambient swells, post-rock | 🌌 Dream Amp | **Shimmer** and **Space** up |
| Reggae and dub | 🌴 Dub Amp | automate **Feedback** for dub throws |
| Black metal | 🖤 Black Metal Amp | the defaults |
| Doom, stoner, sludge | 🌋 Doom Amp | **Fuzz** 8, tune low |
| 80s heavy metal, thrash | ⚡ Heavy Metal Amp | **Boost** 5, **Middle** 7 |
| Power metal, epic solos | 🛡️ Knight Amp | **Harmony** 5 on a 5th |
| Punk, rock'n'roll | 🍸 Crunch Amp | **Gain** 7, **Booster** 5 |
| Chiptune, game music | 👾 8-Bit Amp | **Chip** 8, single notes |
| Funk, disco | 🪩 Funk Amp | **Quack** 7, muted strums |
| City pop, J-rock cleans | 🌸 Sakura Amp | the defaults |
| Synthwave, retro 80s | 🌆 Synthwave Amp | **Echo** 5, arpeggios |
| Western, rockabilly, twang | 🤠 Western Amp | low strings, **Slapback** 5 |
| Middle-Eastern melodies | 🏺 Pharaoh Amp / 🕌 Persian Amp | single-string slides / tremolo picking |
| Worship, ambient swells | ⛪ Choir Amp | **Choir** 8, volume swells |
| Your own rig | 🧩 Pedalboard → any amp | the default board |
| Practising solos over your own chords, building songs in layers | 🔁 Looper, after the amp | click the big button, play, click again; or **Auto Loop** *3 Layers* with the *Rock* pattern |

</details>

---

<a id="works-with"></a>
## 🖥️ Works with your DAW

| | 🍎 macOS 12+ | 🪟 Windows 10/11 | 🐧 Linux |
| --- | --- | --- | --- |
| **VST3** | ✓ | ✓ | ✓ |
| **Audio Unit** | ✓ | | |
| **Standalone** (amps, Pedalboard, Looper, Rhythmic Acid) | ✓ | ✓ | ✓ |

Any DAW that loads VST3 or Audio Units should work, including:

| DAW | macOS | Windows | Linux | Use |
| --- | :---: | :---: | :---: | --- |
| Ableton Live 11 / 12 (incl. Lite) | ✓ | ✓ | | VST3 or AU |
| Logic Pro · GarageBand · MainStage | ✓ | | | AU |
| REAPER | ✓ | ✓ | ✓ | VST3 |
| FL Studio | ✓ | ✓ | | VST3 |
| Cubase · Nuendo | ✓ | ✓ | | VST3 |
| Studio One | ✓ | ✓ | | VST3 or AU |
| Bitwig Studio | ✓ | ✓ | ✓ | VST3 |
| Cakewalk / Sonar | | ✓ | | VST3 |
| Ardour · Mixbus | ✓ | ✓ | ✓ | VST3 |
| Audacity 3.2+ | ✓ | ✓ | ✓ | VST3 |

Not yet: **Pro Tools** (needs AAX) and **iPad/iPhone** (needs AUv3). **Android:** Rhythmic Acid runs as an app with a phone layout (an early test build from Android Studio, see [Rhythmic Acid on your phone](#rhythmic-acid-on-your-phone)).
Every plugin passes [pluginval](https://github.com/Tracktion/pluginval) at its strictest level; hands-on testing in each DAW is ongoing.
📖 **[Using the plugins in your DAW](docs/DAWS.md)**: rescan steps for each DAW and how to set up a guitar track.

---

<a id="quick-start"></a>
## ⚡ Quick start (if you've done this before)

<p align="center">
  <img src="docs/assets/terminal.svg" width="100%" alt="Terminal animation: installing CMake and Ninja, cloning the repository, configuring and building the plugins">
</p>

**🍎 macOS** (the plugins are copied into your plug-in folders automatically):

```bash
brew install cmake ninja
git clone https://github.com/mitradeniz/FreeAudioFX.git
cd FreeAudioFX
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

<details>
<summary><b>🪟 Windows</b> (Visual Studio 2022 with "Desktop development with C++", CMake, Git)</summary>
<br>

In a *Developer PowerShell for VS 2022*:

```powershell
git clone https://github.com/mitradeniz/FreeAudioFX.git
cd FreeAudioFX
cmake -B build
cmake --build build --config Release
```

Then, in a PowerShell window opened with **Run as administrator** (from the same folder), copy the plugins into the VST3 folder:

```powershell
Get-ChildItem build\plugins\*\*_artefacts\Release\VST3\*.vst3 |
    Copy-Item -Destination "C:\Program Files\Common Files\VST3" -Recurse -Force
```

</details>

<details>
<summary><b>🐧 Linux</b> (Debian / Ubuntu shown)</summary>
<br>

```bash
sudo apt install build-essential cmake ninja-build pkg-config git \
    libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev \
    libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev \
    libxrandr-dev libxrender-dev libglu1-mesa-dev mesa-common-dev
git clone https://github.com/mitradeniz/FreeAudioFX.git
cd FreeAudioFX
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
mkdir -p ~/.vst3 && cp -r build/plugins/*/*_artefacts/Release/VST3/*.vst3 ~/.vst3/
```

</details>

Then **rescan plug-ins in your DAW** ([how, for each DAW](docs/DAWS.md)) and search for **OAP**. Rock. 🤘

Never used Terminal? No problem, read on. 👇

---

<a id="step-by-step"></a>
## 🪜 Step-by-step guide (macOS)

<p align="center">
  <img src="docs/assets/signal-flow.svg" width="100%" alt="Guitar into audio interface, into a DAW audio track, through the OAP plugins, out to headphones">
</p>

This guide walks through a Mac in detail. On Windows or Linux, follow the [quick start](#quick-start) above or the [build guide](docs/BUILDING.md), then continue at [step 7](#step-7).

### ✅ Step 0: Check what you need

| | You need | Notes |
| --- | --- | --- |
| 💻 | A Mac with **macOS 12** or newer | Apple Silicon or Intel |
| 🎹 | A **DAW** that loads VST3 or AU plug-ins | Ableton Live (Lite works too), Logic Pro, GarageBand, REAPER, FL Studio, Cubase, Studio One, Bitwig… ([full list](docs/DAWS.md)) |
| 🎸 | A guitar and an **audio interface** | Or no guitar at all: you can drop a recorded DI clip on a track |
| 💾 | About **3 GB** of free disk space | The JUCE framework and the build files |
| 🌐 | An internet connection | Only for the first build |
| ⏱️ | About **15 minutes** | Mostly waiting for the computer |

### 1️⃣ Open Terminal

Press <kbd>⌘ Cmd</kbd> + <kbd>Space</kbd>, type **Terminal**, press <kbd>Enter</kbd>.

> [!TIP]
> Every grey code box below is a command. Click the copy button in its top-right corner, paste it into Terminal with <kbd>⌘ Cmd</kbd> + <kbd>V</kbd>, then press <kbd>Enter</kbd>.

### 2️⃣ Install Apple's developer tools

```bash
xcode-select --install
```

A window pops up. Click **Install** and wait until it finishes.
If Terminal says *"already installed"*, you're done with this step. 🎉

### 3️⃣ Install Homebrew (skip if you already have it)

Check first:

```bash
brew --version
```

If you see a version number, skip to step 4. If you see *"command not found"*, install Homebrew:

```bash
/bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
```

It asks for your Mac password (you won't see the characters while you type; that's normal).
At the end it prints **"Next steps"** with two or three commands. **Run those too**, so Terminal can find `brew`.

### 4️⃣ Install the build tools

```bash
brew install cmake ninja
```

### 5️⃣ Download the code

```bash
cd ~/Documents
git clone https://github.com/mitradeniz/FreeAudioFX.git
cd FreeAudioFX
```

<sub>Already have the folder? Just `cd` into it and run `git pull` to get the latest version.</sub>

### 6️⃣ Build the plugins

First, prepare the build. This downloads the JUCE framework, so it takes about a minute:

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
```

✅ It worked if the last line says **`Build files have been written to: …`**

Now build all 46 plugins. Grab a coffee ☕, the first build takes about 5-20 minutes:

```bash
cmake --build build
```

You'll see a counter like `[57/250] Building CXX object …`. The JUCE framework is compiled once at the start, then each plugin is put together; long quiet stretches are normal, **let it finish.**

<sub>In a hurry? Build just one plugin, for example `cmake --build build --target DreamAmp_All` (all target names are in the [build guide](docs/BUILDING.md#build-just-one-plugin)).</sub>

✅ It worked if Terminal shows your prompt again **without** the word `FAILED`.

The build copies the plugins into your Mac's plug-in folders automatically. Check that they're there:

```bash
ls ~/Library/Audio/Plug-Ins/VST3 ~/Library/Audio/Plug-Ins/Components
```

You should see 46 `OAP … .vst3` plugins and 46 `OAP … .component` plugins, from `OAP 8-Bit Amp` to `OAP Wah`. 🎉

<details>
<summary>🎧 <b>Optional: try a plugin without a DAW first</b></summary>
<br>

Every amp, the Pedalboard, the Looper and Rhythmic Acid are also built as standalone apps:

```bash
open "build/plugins/DriveAmp/DriveAmp_artefacts/Release/Standalone/OAP Drive Amp.app"
open "build/plugins/effectamps/DreamAmp_artefacts/Release/Standalone/OAP Dream Amp.app"
open "build/plugins/Pedalboard/Pedalboard_artefacts/Release/Standalone/OAP Pedalboard.app"
open "build/plugins/Looper/Looper_artefacts/Release/Standalone/OAP Looper.app"
open "build/plugins/RhythmicAcid/RhythmicAcid_artefacts/Release/Standalone/OAP Rhythmic Acid.app"
```

Click **Options → Audio/MIDI Settings**, pick your audio interface, then unmute the input. **Use headphones** to avoid feedback.

</details>

<a id="step-7"></a>
### 7️⃣ Make your DAW find the plugins

Most DAWs scan for new plug-ins at start-up or have a **Rescan** button. Pick yours:

<details open>
<summary><b>Ableton Live</b> (macOS, Windows)</summary>
<br>

1. Open Live and go to **Settings** (<kbd>⌘ Cmd</kbd> + <kbd>,</kbd>) → **Plug-Ins** tab.
2. Turn **on**: **Use VST3 Plug-In System Folders** and, on a Mac, **Use Audio Units v2**.
3. Click **Rescan**.
4. In the browser on the left, click **Plug-Ins**. You'll find a folder called **Open Audio Plugins**, or just type **OAP** in the search box.

> [!TIP]
> On a Mac you'll see each plugin twice: once as an Audio Unit and once as a VST3. They sound identical, so pick either one.

</details>

<details>
<summary><b>Logic Pro / GarageBand / MainStage</b> (macOS)</summary>
<br>

They use the Audio Unit versions and scan them at launch.
**Logic Pro:** click an empty **Audio FX** slot → **Audio Units → Open Audio Plugins**. Missing? **Logic Pro → Settings → Plug-in Manager**, select it, **Reset & Rescan Selection**.
**GarageBand:** **GarageBand → Settings → Audio/MIDI** → tick **Enable Audio Units**, then in the track's **Smart Controls → Plug-ins**, click an empty slot → **Audio Units → Open Audio Plugins**.

</details>

<details>
<summary><b>REAPER, FL Studio, Cubase, Studio One, Bitwig and others</b></summary>
<br>

| DAW | Rescan |
| --- | --- |
| REAPER | **Options → Preferences → Plug-ins → VST → Re-scan** |
| FL Studio | **Options → Manage plugins → Find installed plugins** |
| Cubase / Nuendo | automatic at start-up (check **Studio → VST Plug-in Manager**) |
| Studio One | automatic at start-up |
| Bitwig Studio | automatic |

More DAWs, Windows and Linux folders: **[docs/DAWS.md](docs/DAWS.md)**.

</details>

### 8️⃣ Set up a guitar track

The idea is the same in every DAW. Here's Ableton Live as the example:

1. **Settings → Audio**: choose your audio interface as the **Audio Input Device** and **Audio Output Device**. Set **Buffer Size** to **128** samples (lower means less delay).
2. Create an audio track: <kbd>⌘ Cmd</kbd> + <kbd>T</kbd>.
3. In the track's **Audio From**, choose **Ext. In**, then the single input your guitar is plugged into (for example **1**, not **1/2**).
4. Set **Monitor** to **In**.
5. Drag an amp (say **OAP Drive Amp** or **OAP Dream Amp**) from the browser onto the track. Want pedals? Drop them on the track **before** the amp, or use the **OAP Pedalboard**.
6. Play! 🤘

<sub>Other DAWs: create a mono audio track with your guitar input, turn on input monitoring, and insert the plugins as track effects. Details in [docs/DAWS.md](docs/DAWS.md#setting-up-a-guitar-track-any-daw).</sub>

> [!IMPORTANT]
> Set your interface's **input gain** so hard strums light its meter green or yellow, **never red**. Too little gain makes the amps sound thin; too much makes them noisy.

### 9️⃣ Have fun

- **Double-click** any knob to reset it.
- Hold **Shift** while dragging for fine adjustments.
- Drag the bottom-right corner to make the window bigger or smaller.
- Try the [tone recipes](#tone-recipes) below as starting points.
- Loop yourself: put the **OAP Looper** last on the track, after the amp, and [build a song in layers](#looping).
- Make a beat: put **OAP Rhythmic Acid** on a MIDI track and press play; open **SESSION** to launch clips, **ARRANGE** to lay out a song, **MIXER** to mix ([manual](docs/plugins/RhythmicAcid.md)).

---

<a id="tone-recipes"></a>
## 🍳 Tone recipes

Starting points to tweak by ear. Your guitar, pickups and playing will change everything, and that's the fun part.

| Recipe | Amp | Settings |
| --- | --- | --- |
| 🤘 **Modern metal chug** | Drive | Boost **on** · Tight 7 · Gain 6 · Bass 5 · Middle 6 · Treble 6.5 · Presence 6 · Resonance 5 · Master 5 · Gate -60 dB · 4x12 |
| 🎸 **Classic rock crunch** | Drive | Boost off · Tight 4 · Gain 2.5 · Bass 5 · Middle 7 · Treble 6 · Presence 5 · Master 6 · 4x12 |
| 🚀 **Singing lead** | Drive | Boost **on** · Tight 5 · Gain 8 · Middle 7 · Treble 5.5 · Presence 4 · Master 6 · 2x12 |
| 💎 **Glassy clean** | Clean | Volume 3.5 · Bright **on** · Bass 4 · Middle 5 · Treble 7 · Reverb 4 · Master 4 · 2x12 |
| 🎷 **Blues on the edge** | Clean | Volume 7.5 · Bright off · Bass 5 · Middle 6 · Treble 5.5 · Reverb 2 · Master 7 · 1x12 |
| 🕺 **Funk spank** | Clean | Volume 4 · Bright **on** · Bass 3 · Middle 4 · Treble 7.5 · Reverb 1 · Master 5 · 1x12 |
| 🌌 **Ambient swell** | Dream Amp | Gain 3 · Treble 7 · Chorus 5 · Echo 5 · Shimmer 7 · Space 9 (roll your volume knob in) |
| 🌴 **Dub skank** | Dub Amp | Bass 2 · Middle 6 · Treble 7 · Echo Time 375 ms · Feedback 6 · Echo 5 (crank Feedback at the end of a phrase) |
| 🖤 **Tremolo-picked riffs** | Black Metal Amp | Gate -55 dB · Gain 8 · Bass 4 · Middle 3 · Treble 7 · Hall 5 · Decay 8 |
| 🏄 **Surf twang** | Surf Amp | Bass 3 · Treble 8 · Dwell 8 · Reverb 7 · Intensity 0 |
| ⚡ **Galloping riffs** | Heavy Metal Amp | Gate -55 dB · Gain 7 · Boost 5 · Middle 7 · Treble 6.5 · Delay 0 · Reverb 2 |
| 🛡️ **Dragon-slaying solo** | Knight Amp | Gain 7 · Harmony 5 · Interval 5th · Echo 5 · Hall 5 |
| 👾 **Boss level** | 8-Bit Amp | Chip 8 · Bits 6 · Crush 5 · Echo 4 (single notes, high on the neck) |
| 🪩 **Disco strut** | Funk Amp | Squeeze 6 · Quack 7 · Range 3 · Phase 2 (muted sixteenths) |
| 🌸 **City-pop chords** | Sakura Amp | Gain 4 · Treble 7 · Squeeze 5 · Chorus 5 · Echo 3 · Plate 4 |
| 🤠 **Desert showdown** | Western Amp | Bass 6 · Treble 7 · Slapback 5 · Tremolo 4 · Speed 5 Hz · Spring 5 |
| ⛪ **Cathedral swell** | Choir Amp | Gain 3 · Choir 8 · Voices Oct+5th · Cathedral 8 (swell with your volume knob) |

**Pedal chains** (put the pedals before an amp, in this order, or load them into the Pedalboard):

| Recipe | Chain |
| --- | --- |
| 🎛️ **Tight metal** | Boost (Gain 6 dB, Bass -6 dB) → Drive Amp (Boost off) |
| 🔊 **Blues lead** | Compressor (Sustain 4, Blend 60 %) → Overdrive (Drive 4, Level 6) → Clean Amp (Volume 6) → Delay (Analog, 1/4, Mix 25 %) |
| 🌊 **Post-rock wall** | Fuzz → Clean Amp → Tape Echo (Heads 1+2+3) → Shimmer (Mix 50 %) |
| 🎹 **Synth lead** | Guitar Synth (Sub 60 %, Sweep 7) → Phaser → Drive Amp (Gain 3) |
| 🧊 **Pad under a solo** | Freeze (step on it over a chord) → Reverb (Hall) → play the solo on top |

### 🔈 Use your own cabinet (impulse responses)

Have a favourite cab IR? Click **Load IR…** under the amp and pick a `.wav`, `.aiff` or `.flac` file.
Its volume is matched to the built-in cabs automatically, and the file is remembered with your project.
This works on every amp and effect amp.
Want to use a separate cabinet plugin instead? Set **Cabinet** to **Off**.

---

<a id="looping"></a>
## 🔁 Looping

<p align="center">
  <img src="docs/assets/looper-auto.png" width="100%" alt="OAP Looper recording the second of three layers of an auto loop, with the Rock groove">
</p>

The **OAP Looper** turns one guitar into a band. Put it **last on your guitar track, after the amp**, so every layer keeps the sound it was played with, and you can change your tone for the next one.

**By hand, like a loop pedal:**

1. Click the big button and play a phrase: a chord progression, a riff.
2. Click again on the first beat of the repeat. The loop plays, and keeps playing.
3. Click to play a second part on top (*overdub*), click again when it's done. Add as many layers as you like.
4. **Hold** the button to undo the last layer, **double-click** to stop. Hold it while stopped to start again from nothing.

**Hands free, with an auto loop:**

1. Set **Auto Loop** to *3 Layers* and **Length** to *4 Bars*, pick a **Pattern** (say *Rock*), and set the **Tempo** (in a DAW, the DAW's tempo is used).
2. Click once and get your hands on the strings: the Looper counts in one bar, with the numbers on the screen.
3. Play the chords for four bars, the bass line on the low strings for the next four, a melody for the four after that. The Looper moves on by itself, in time with the drums.
4. Then the loop plays on its own and the drums stop: solo over your band. Click any time to take over.

**Looping recipes:**

| Recipe | How |
| --- | --- |
| 🎓 **Practise solos over your own chords** | Auto Loop *2 Layers*, Length *4 Bars*, Pattern *Rock* or *Ballad*: chords, then a bass line, then solo over it. |
| 🥁 **Four bars in time with your DAW's drums** | Sync on, Quantize *Bar*, Length *4 Bars*. Start the DAW, click once: the loop starts and closes on the bar lines. |
| 🌌 **Evolving ambient loop** | Dream Amp → Looper with **Feedback** at 70 %: keep overdubbing, and the oldest layers slowly fade away. |
| 🔙 **Backwards guitar** | Record a phrase, switch **Reverse** on, overdub a melody, switch Reverse off: the new layer plays backwards. |
| 🦋 **Octave-up sparkle** | Switch **Speed** to *Half*, overdub a slow line, back to *Normal*: it plays twice as fast, an octave higher. |
| 🧱 **Verse, then a longer chorus** | Record two bars, click **×2**, and overdub a part that spans all four. |
| 💾 **Keep the loop** | It's saved with your project anyway; **SAVE** also writes a WAV file you can drag into the arrangement. |

📖 Everything else is in the [Looper manual](docs/plugins/Looper.md): every button and setting, the guide rhythms, working in time with your DAW, and foot controllers.

---

<a id="troubleshooting"></a>
## 🩺 Troubleshooting

<details>
<summary><b>The plugins don't show up in my DAW</b></summary>
<br>

1. Check that the build finished without `FAILED` (step 6).
2. Check the plugin folder. **macOS:** `ls ~/Library/Audio/Plug-Ins/VST3`. **Windows:** `C:\Program Files\Common Files\VST3`. **Linux:** `ls ~/.vst3`. Do you see `OAP Drive Amp.vst3`? On Windows and Linux you copy them there yourself ([quick start](#quick-start)).
3. Rescan in your DAW ([steps for each DAW](docs/DAWS.md)). In **Ableton Live**: **Settings → Plug-Ins**, make sure **Use VST3 Plug-In System Folders** and/or **Use Audio Units v2** is on, then click **Rescan**; hold <kbd>⌥ Option</kbd> while clicking it to force a full rescan.
4. **Logic Pro / GarageBand** only see the Audio Unit (`.component`) versions. **Pro Tools** isn't supported yet (it needs AAX).

</details>

<details>
<summary><b>I don't hear anything</b></summary>
<br>

- Is input monitoring on for the track (Ableton: **Monitor** set to **In**)?
- Is the track's input set to the input your guitar is actually plugged into?
- Is the track's meter moving? If not, the problem is before the amp: check the interface and its input gain.
- Did you turn **Output** on the amp all the way down?

</details>

<details>
<summary><b>Rhythmic Acid makes no sound, or a sound hangs on</b></summary>
<br>

- **One instrument is silent?** Its tile says why in red: **LEVEL OFF** (raise its fader in the MIXER; older versions' styles turned unused instruments off), **MUTED**, **NOT IN SOLO** or **OUTSIDE ONLY**.
- **Silent?** Start your DAW (the sequencer plays while the DAW plays), or click **PLAY** on the panel. Then look at the screen:
  - **ALL STOPPED**: SESSION stopped every channel. Click a pattern (or a row in SESSION) to bring them back.
  - **LOOP … ONLY**: a loop of the mix plays instead of the pattern. Clear it in the LOOP strip, or switch off **REPLACES PATTERN**.
  - **ARRANGE**: the arrangement chooses what plays. Switch off **ARRANGEMENT MODE** on the ARRANGE page to go back to the pattern.
- **A note hangs on after you stop?** Update and rebuild ([build just Rhythmic Acid](#instruments)): older versions left the pad sounding after a hard hit on the acid keys. Sending MIDI **All Notes Off** stops everything at once.

</details>

<details>
<summary><b>I hear my guitar twice, or a clean sound under the amp</b></summary>
<br>

Your audio interface is probably sending the dry guitar straight to your headphones ("direct monitoring"). Turn direct monitoring off on the interface or in its control app.

</details>

<details>
<summary><b>There's a delay between picking and hearing</b></summary>
<br>

Lower your DAW's **Buffer Size** (in its audio settings) to 64 or 128. The plugins themselves add at most about 1 ms, and report it to your DAW.

</details>

<details>
<summary><b>It hisses or hums when I stop playing</b></summary>
<br>

Turn up the **Gate** (Drive Amp, Black Metal, Arena, Doom, Knight and Heavy Metal Amp) until the noise disappears between notes. Single-coil pickups hum near screens. Try turning away from your computer.

</details>

<details>
<summary><b>Crackles and pops</b></summary>
<br>

Raise the **Buffer Size** (256), and close other heavy apps. Make sure you built with `-DCMAKE_BUILD_TYPE=Release` (on Windows: `--config Release`).

</details>

<details>
<summary><b>The Looper waits instead of recording, or stops recording by itself</b></summary>
<br>

That is **Sync** at work. While your DAW is playing (or the Looper's **Rhythm** is on), recording starts and ends on the next bar line, so the big button blinks until then: set **Quantize** to *Off* to act at once, or switch **Sync** off for a plain looper. If the recording ends by itself, **Length** is set to a fixed number of beats or bars: choose *Free*. With **Auto Start** on, the Looper waits for your first note, and with **Auto Loop** on it counts in first and then records, layers and stops recording by itself (set it to *Off* to loop by hand). 📖 [In time with your project](docs/plugins/Looper.md#in-time-with-your-project)

</details>

<details>
<summary><b>The Looper records silence</b></summary>
<br>

Watch the **IN** meter at the bottom of the Looper's display while you play. If it doesn't move, no signal reaches the Looper: check the track's input and monitoring (see *I don't hear anything* above), and that the Looper sits **after** the amp on the same track.

</details>

<details>
<summary><b>The build failed</b></summary>
<br>

- `cmake: command not found`: run step 4 again, then open a **new** Terminal window.
- `xcrun: error: invalid active developer path`: run step 2 (`xcode-select --install`).
- Windows: build from a *Developer PowerShell for VS 2022* so CMake finds the compiler.
- Linux: `Package … not found` or missing headers: install the packages from the [quick start](#quick-start).
- Anything else: scroll up to the first line containing `error:`, copy it together with a few lines around it, and [open an issue](https://github.com/mitradeniz/FreeAudioFX/issues).

</details>

<details>
<summary><b>How do I update or uninstall?</b></summary>
<br>

**Update:**

```bash
cd ~/Documents/FreeAudioFX
git pull
cmake --build build
```

Then rescan in your DAW (on Windows and Linux, copy the plugins again first).

**Uninstall:** delete the `OAP …` files from your plug-in folders. macOS: `~/Library/Audio/Plug-Ins/VST3` and `~/Library/Audio/Plug-Ins/Components`. Windows: `C:\Program Files\Common Files\VST3`. Linux: `~/.vst3`.

</details>

<details>
<summary><b>An effect amp's echo keeps going forever</b></summary>
<br>

That's the tape echo self-oscillating (Dub and Space Delay Amp): turn **Feedback** / **Intensity** down and it dies away. It's a feature. 🛸

</details>

---

## 🔬 What's inside

```mermaid
flowchart LR
    G([🎸 Guitar]) --> GATE[Gate] --> TIGHT[Tight] --> BOOST[Boost]
    subgraph OS["8x oversampled"]
        PRE["4 tube stages"] --> TS["Tone stack"] --> PWR["Presence / Resonance<br/>Power amp + sag"]
    end
    BOOST --> PRE
    PWR --> CAB["Cabinet<br/>4x12 · 2x12 · 1x12 · IR"] --> OUT([🔊 Output])
```

<sub>The OAP Drive Amp signal path. The Clean Amp follows the same idea: Bright, two tube stages, tone stack, Volume, power amp, cabinet and reverb.</sub>

```mermaid
flowchart LR
    G([🎸 Guitar]) --> GATE["Gate<br/>(some amps)"] --> FUZZ["Pedals<br/>(fuzz, boost, synth, compressor…)"]
    subgraph OS["4x / 8x oversampled"]
        PRE["1-4 tube stages"] --> TS["Tone stack"] --> PWR["Power amp + sag"]
    end
    FUZZ --> PRE
    PWR --> CAB["Cabinet / IR"] --> FX["Stereo effects<br/>chorus · delay · reverb…"] --> OUT([🔊 Output])
```

<sub>Every effect amp: one shared engine, configured by a short description of the amp in <a href="shared/amps/AmpModels.cpp"><code>AmpModels.cpp</code></a>, plus an SVG scene drawn by <a href="tools/art/make_amp_art.py"><code>make_amp_art.py</code></a>.</sub>

- **Mono amps, like real ones.** Stereo input is summed and the amp drives both speakers; reverbs, ping-pong delays and stereo choruses then spread it out.
- **Low latency:** 6 samples for the amps, up to about 1 ms for the oversampled drive pedals, always reported to your DAW for compensation.
- **Light on the CPU** (one core at 48 kHz, measured on an x86 machine): amps 1.5-5 %, effect amps 2-8 %, pedals 0.05-3.5 %.
- **A looper that never makes the audio wait:** the loop's memory is prepared ahead of the recording by another thread, undo copies only what an overdub touches, and saving, loading and resizing the loop talk to the audio thread without locks.
- **Tested:** about 2,000 automated checks. DSP: stability at 44.1-192 kHz with random automation, silence, aliasing, levels, impulse responses, every effect amp knob. Looper: sample-exact playback, undo, tempo sync, the auto loop and the rhythms, and other threads working on the loop while audio runs (also under thread and memory sanitizers). Rhythmic Acid: notes on the exact sample at any buffer size, every machine, any instrument on any channel, clips and the arrangement, the mix and its meters, live recording, the timing help, repeats, the looper, chords and the song building up with funny mode, MIDI and clock. Plugin layer: the Looper's and Rhythmic Acid's session state, audio files, host tempo, MIDI and mapped switches. And every plugin passes [pluginval](https://github.com/Tracktion/pluginval) at its strictest level.

Want to dig deeper? 📚 [Plugin manuals](docs/plugins/) · [Using the plugins in your DAW](docs/DAWS.md) · [Building on every platform](docs/BUILDING.md) · [Developer guide](docs/DEVELOPMENT.md)

### Project structure

```text
FreeAudioFX/
├── plugins/
│   ├── DriveAmp/ CleanAmp/   # the two amps
│   ├── effectamps/           # 21 effect amps, one shared source file
│   ├── pedals/               # 20 pedals, one shared source file
│   ├── Pedalboard/
│   ├── Looper/
│   └── RhythmicAcid/         # the groovebox
├── shared/
│   ├── dsp/                  # amp building blocks: tubes, tone stacks, cabinets, gate
│   ├── fx/                   # the effects library behind every pedal
│   ├── amps/                 # effect amp models and engine
│   ├── looper/               # the looper engine
│   ├── groovebox/            # Rhythmic Acid's engine: sequencer, machines, mix
│   ├── art/                  # the artwork of every amp (SVG)
│   ├── plugin/ ui/           # plugin wrappers, knobs, editors
├── tests/                    # automated DSP and plugin tests
├── tools/                    # artwork generator and editor snapshot renderer
├── docs/                     # manuals, DAW guide, build guide, developer guide, artwork
├── cmake/                    # shared CMake helpers
└── CMakeLists.txt            # top-level build (downloads JUCE automatically)
```

### Built with

**C++17** for the real-time DSP · **[JUCE 9](https://juce.com)** for the plugin formats and UI · **CMake** for reproducible builds · **VST3 / AU** as distribution targets.
Python is used only for side jobs such as generating the README artwork, never inside the plugins.

---

<a id="roadmap"></a>
## 🗺️ Roadmap

- [x] Set up the C++ / JUCE / CMake project template.
- [x] Build the first audio effects (Drive Amp, Clean Amp) and validate them with pluginval.
- [x] Add automated DSP tests.
- [x] 20 pedals (12 everyday, 8 advanced) and a Pedalboard.
- [x] 21 effect amps.
- [x] Artwork for every amp, with ornaments around the controls.
- [x] Looper: overdub with undo, tempo sync, and loops saved with the project.
- [x] Rhythmic Acid, a groovebox: sequencer, 11 instruments on 12 channels, sampler, mixer, session clips and arrangement, styles (dark and hard ones too), kick and bass models, a psychedelic LED screen, live playing, looping, timing help, funny mode (key, chords, building the song), MIDI clock and CV (in development, DAW testing next).
- [ ] Hands-on testing in Ableton Live (incl. Lite), Logic Pro, GarageBand, REAPER, FL Studio, Cubase, Studio One and Bitwig on macOS and Windows, and REAPER/Bitwig/Ardour on Linux.
- [ ] Presets and an input level meter.
- [ ] Pro Tools (AAX) and CLAP builds.
- [ ] Publish the first versioned release with downloadable builds.
- [ ] Expand the collection:
  - 🎚️ **Mixing effects:** EQ, filters and dynamics
  - 🌀 **Creative sound design:** modulation, experimental effects, workflow utilities
  - 🎹 **More virtual instruments:** synthesizers and other sound generators
  - 📈 **Audio analysis:** meters, visualizers and diagnostic tools
  - 🤖 **Optional AI-assisted tools**, only where they genuinely help

These are planned areas, not promises of finished features. Each plugin gets its own documentation and release notes when it's ready.

## 🧭 Development principles

1. **Free to use.** Released plugins are intended to be available at no cost.
2. **Transparent.** Features, limitations and dependencies are documented.
3. **Efficient.** Low latency and predictable CPU use come first.
4. **DAW-friendly.** Compatibility, presets and automation are tested before release.
5. **Easy to maintain.** Code and documentation stay organised and approachable.

## 📦 Downloads

No binaries are published yet. Once a plugin is ready, builds and installation instructions will appear in this repository's **Releases** section. Please avoid unofficial download mirrors.

## ⚖️ License

A source-code license has **not been selected yet**. Public visibility does not automatically grant permission to reuse, modify or redistribute the code. Licensing information will be added before the first public source release. Third-party dependencies keep their own licenses.

> [!NOTE]
> JUCE is dual-licensed under the AGPLv3 and a commercial JUCE licence. Releasing these plugins under terms other than the AGPLv3 (for example, closed source) may require a commercial JUCE licence. See the [licensing note](docs/BUILDING.md#licensing-note).

## 👤 Author

**Mitra Deniz Karataş**

If you build a tone you love, or something breaks, [open an issue](https://github.com/mitradeniz/FreeAudioFX/issues). Feedback makes these plugins better. 🎸

---

<sub>Open Audio Plugins is an independent project and is not affiliated with or endorsed by any DAW, plug-in format or amplifier vendor. Product names and trademarks belong to their respective owners. The built-in cabinets and amp voicings are original approximations, not captures of specific commercial products.</sub>
