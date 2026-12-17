# Building the plugins

The project uses **CMake** and **JUCE 9.0.5**. JUCE is downloaded automatically
the first time you configure, so the first configure needs an internet
connection and takes a minute or two.

One build produces every plugin in the collection: the 2 amps, 21 effect amps,
20 pedals, the Pedalboard, the Looper and the Rhythmic Acid groovebox (in
development), as VST3 everywhere, Audio Units on macOS, and standalone apps
for the amps, the Pedalboard, the Looper and Rhythmic Acid. Once built, see [DAWS.md](DAWS.md) for loading
them in your DAW.

| Platform | Formats | Compiler |
| --- | --- | --- |
| macOS 12+ (Apple Silicon or Intel) | VST3, AU, Standalone | Xcode / Command Line Tools |
| Windows 10/11 (x64) | VST3, Standalone | Visual Studio 2022 |
| Linux (x64; e.g. Ubuntu 22.04+) | VST3, Standalone | GCC 11+ or Clang 14+ |
| Android 7+ (phones and tablets, arm64) | Rhythmic Acid as an app (early test build) | Android Studio |

## macOS (VST3, AU, Standalone)

### 1. Install the tools

- **Xcode** from the App Store (or just the Command Line Tools:
  `xcode-select --install`).
- **CMake 3.22+** and, optionally, **Ninja** (faster builds):

  ```bash
  brew install cmake ninja
  ```

### 2. Configure and build

From the repository root:

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Prefer Xcode? Generate a project instead and open `build/OpenAudioPlugins.xcodeproj`:

```bash
cmake -B build -G Xcode
cmake --build build --config Release
```

The JUCE framework is compiled only once and shared by every plugin in the
collection, so the first full build takes about 5-20 minutes depending on your
machine, and later builds only recompile what changed. For quicker
edit-and-test cycles use `-DCMAKE_BUILD_TYPE=RelWithDebInfo`.

### Build just one plugin

Every plugin is a CMake target. Add `_VST3`, `_AU` or `_Standalone` for one
format, or `_All` for all of them:

```bash
cmake --build build --target DriveAmp_VST3        # just the Drive Amp VST3
cmake --build build --target DreamAmp_AU          # just the Dream Amp Audio Unit
cmake --build build --target Pedalboard_Standalone
cmake --build build --target OverdrivePedal_All   # every format of one plugin
```

| Group | Target names |
| --- | --- |
| Amps | `DriveAmp`, `CleanAmp` |
| Effect amps | `DreamAmp`, `DubAmp`, `SpaceDelayAmp`, `BlackMetalAmp`, `WarmRockAmp`, `SurfAmp`, `ShoegazeAmp`, `ArenaAmp`, `StereoJazzAmp`, `DoomAmp`, `CrunchAmp`, `EightBitAmp`, `KnightAmp`, `HeavyMetalAmp`, `SynthwaveAmp`, `WesternAmp`, `FunkAmp`, `PharaohAmp`, `SakuraAmp`, `PersianAmp`, `ChoirAmp` |
| Pedals | `CompressorPedal`, `BoostPedal`, `OverdrivePedal`, `DistortionPedal`, `FuzzPedal`, `ChorusPedal`, `FlangerPedal`, `PhaserPedal`, `TremoloPedal`, `DelayPedal`, `ReverbPedal`, `WahPedal`, `ShimmerPedal`, `TapeEchoPedal`, `PitchPedal`, `EnvFilterPedal`, `RotaryPedal`, `FreezePedal`, `SynthPedal`, `LoFiPedal` |
| Pedalboard | `Pedalboard` |
| Looper | `Looper` |
| Groovebox (in development) | `RhythmicAcid` |

### 3. Where the plugins end up

With the default `OAP_COPY_PLUGINS=ON` (macOS), every build also copies the
plugins into your user plug-in folders:

| Format | Location |
| --- | --- |
| VST3 | `~/Library/Audio/Plug-Ins/VST3/OAP <Name>.vst3` (for example `OAP Drive Amp.vst3`, `OAP Overdrive.vst3`) |
| AU | `~/Library/Audio/Plug-Ins/Components/OAP <Name>.component` |

The build products themselves are under `build/plugins/`:

| Plugins | Folder |
| --- | --- |
| Drive Amp, Clean Amp, Pedalboard, Looper, Rhythmic Acid | `build/plugins/<Target>/<Target>_artefacts/Release/` |
| Effect amps | `build/plugins/effectamps/<Target>_artefacts/Release/` |
| Pedals | `build/plugins/pedals/<Target>_artefacts/Release/` |

Each has `VST3/`, `AU/` and, for the amps, the Pedalboard, the Looper and
Rhythmic Acid, `Standalone/`.
The **Standalone** apps are handy for a quick test with your audio interface,
without opening a DAW.

To build Intel + Apple Silicon universal binaries, add
`-DOAP_UNIVERSAL_BINARY=ON` to the first configure command.

### 4. Check the Audio Units (optional)

Every plugin has the manufacturer code `Oapl` and its own plugin code:

```bash
auval -v aufx Drva Oapl   # OAP Drive Amp

# or all of them:
for code in Drva Clna Drem Dubx Spdl Blkm Wrmr Surf Shgz Aren Stjz Doom \
            Crch Chip Kngt Hvym Snwv Wstn Funk Phrh Skra Prsn Chir \
            Comp Bost Ovdr Dist Fuzz Chor Flng Phsr Trem Dlay Revb Wahx \
            Shim Tape Ptch Envf Rota Frez Synt Lofi Pdbd Loop; do
  auval -v aufx $code Oapl | tail -1
done

auval -v aumu Rhac Oapl   # OAP Rhythmic Acid is an instrument (aumu)
```

## Loading the plugins in a DAW

See **[DAWS.md](DAWS.md)**: formats and folders per platform, rescan steps for
Ableton Live, Logic Pro, GarageBand, REAPER, FL Studio, Cubase, Studio One,
Bitwig Studio and more, and how to set up a guitar track.

## Windows (VST3, Standalone)

1. Install **Visual Studio 2022** with the *Desktop development with C++*
   workload, and **CMake 3.22+**.
2. From a *Developer Command Prompt*:

   ```bat
   cmake -B build
   cmake --build build --config Release
   ```

3. Copy the plugins into the system VST3 folder. Plug-in copying is off by
   default on Windows because that folder needs administrator rights, so run
   this in a PowerShell window opened with **Run as administrator**, from the
   repository folder:

   ```powershell
   Get-ChildItem build\plugins\*\*_artefacts\Release\VST3\*.vst3 |
       Copy-Item -Destination "C:\Program Files\Common Files\VST3" -Recurse -Force
   ```

   (Or copy the `.vst3` folders from `build\plugins\…\Release\VST3\` by hand.)
4. Rescan in your DAW ([DAWS.md](DAWS.md)). The standalone apps are the `.exe`
   files under `…\Release\Standalone\`.

## Linux (VST3, Standalone)

1. Install a compiler, CMake, Ninja and the JUCE dependencies. On Debian or
   Ubuntu:

   ```bash
   sudo apt install build-essential cmake ninja-build pkg-config git \
       libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev \
       libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev \
       libxrandr-dev libxrender-dev libglu1-mesa-dev mesa-common-dev
   ```

   Other distributions: see
   [JUCE's Linux dependency guide](https://github.com/juce-framework/JUCE/blob/master/docs/Linux%20Dependencies.md).
2. Build exactly as on macOS:

   ```bash
   cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   ```

3. Copy the plugins to your VST3 folder and rescan in your DAW (REAPER, Bitwig
   Studio, Ardour, Carla…):

   ```bash
   mkdir -p ~/.vst3
   cp -r build/plugins/*/*_artefacts/Release/VST3/*.vst3 ~/.vst3/
   ```

## Android (Rhythmic Acid as an app, early test build)

JUCE's CMake API does not build for Android, so Rhythmic Acid has a Projucer
project for it: `plugins/RhythmicAcid/Projucer/RhythmicAcid.jucer`, with the
Android Studio project it writes already in `Builds/Android`. It is the same
groovebox as the standalone app. On a phone the panel fills the screen's
width and a rail on the right moves between its parts (**TOP**, **STEPS**,
**PLAY**, **ALL**); on a tablet the whole panel fits.

<p align="center"><img src="assets/rhythmic-acid-phone.png" width="70%" alt="Rhythmic Acid on a phone-sized screen, three times: the panel fills the width beside a rail of TOP, STEPS, PLAY and ALL buttons, showing the top (transport, LED screen, patterns), the steps (channels, sequencer, knobs) and the playing strip with the keyboard"></p>

1. Build the collection with CMake once (above), so JUCE is in
   `build/_deps/juce-src`: the Android project takes JUCE from there.
2. Install [Android Studio](https://developer.android.com/studio) and let it
   install the SDK on first start.
3. On the phone: **Settings > About phone**, tap **Build number** seven times,
   then switch on **Developer options > USB debugging**. Connect it with a
   cable and allow the computer.
4. In Android Studio: **Open** the folder
   `plugins/RhythmicAcid/Projucer/Builds/Android`. Let the Gradle sync finish
   (the first time it downloads Gradle, the NDK and CMake: a few minutes, and
   accept any licence or "install" prompt it shows).
5. Choose your phone in the device menu at the top and press **Run** (the
   green triangle). The app, *OAP Rhythmic Acid*, opens on the phone; allow
   the microphone if you want funny mode or the loop's *Input* to hear it.

The debug build is optimised (`-O3`) and built for arm64 only, so **Run**
gives a build that plays smoothly. Changed the source list or a setting?
Open the `.jucer` in the Projucer (or run `Projucer --resave RhythmicAcid.jucer`)
to write `Builds/Android` again; keep its file list in step with `shared/`. The Gradle wrapper
downloads the smaller *bin* distribution and waits up to two minutes for it
(`gradle/wrapper/gradle-wrapper.properties`); the Projucer writes the *all*
one with the default ten seconds, so set those two lines again after a resave.
"Could not install Gradle distribution ... Read timed out" means the download
was too slow: try **File > Sync Project with Gradle Files** again, or another
network (or switch the VPN off).

## Build options

| Option | Default | Meaning |
| --- | --- | --- |
| `OAP_BUILD_PLUGINS` | `ON` | Build the plugins. |
| `OAP_BUILD_TESTS` | `ON` | Build the DSP test runner. |
| `OAP_COPY_PLUGINS` | `ON` on macOS | Copy plugins to the plug-in folders after building (macOS: your user folders; Linux: `~/.vst3`; on Windows the folder needs administrator rights). |
| `OAP_UNIVERSAL_BINARY` | `OFF` | macOS: build for arm64 and x86_64. |
| `OAP_SHARED_JUCE` | `ON` | Compile JUCE once for all plugins. Set to `OFF` to give every plugin its own copy (slower; the stock JUCE setup). |
| `OAP_JUCE_PATH` | *(empty)* | Use a local JUCE checkout instead of downloading it. |

## Running the tests

```bash
cmake --build build --target oap_dsp_tests oap_plugin_tests
./build/tests/oap_dsp_tests_artefacts/Release/oap_dsp_tests
./build/tests/oap_plugin_tests_artefacts/Release/oap_plugin_tests
```

`oap_dsp_tests` runs about 1,500 checks in a couple of minutes: every amp, effect
amp and pedal at several sample rates and block sizes with random automation,
decay to silence, output levels, aliasing, cabinets and impulse responses,
gates and CPU use, and the looper engine (sample-exact playback, undo, tempo
sync, the auto loop and the rhythms, other threads working on the loop while
audio runs). Add
`--render demos` to also write example WAV files (a synthetic guitar played
through the Drive and Clean amps) into a `demos/` folder, or `--only looper`
(or `--only groovebox`) to run just the looper's (or Rhythmic Acid's engine)
tests.

`oap_plugin_tests` runs the Looper plugin the way a host does, audio on one
thread and everything else on another: the loop saved with the session and
restored, sample-rate changes, audio files, host tempo, the auto loop,
switches mapped to parameters, and the editor. It also checks Rhythmic Acid's
buses, outputs, MIDI, sidechain, saved state and editor (`--only rhythmicacid`
runs just those). It takes a few seconds.

With CTest: `ctest --test-dir build`.

The `oap_snapshots` tool renders the editor of every pedal, effect amp, the
Pedalboard, the Looper and Rhythmic Acid to PNG files (used for the documentation images):

```bash
cmake --build build --target oap_snapshots
./build/tests/oap_snapshots_artefacts/Release/oap_snapshots snapshots
```

## Licensing note

JUCE is dual-licensed under the **AGPLv3** and a **commercial JUCE licence**.
If this project is distributed under the AGPLv3 (or a compatible licence), the
free JUCE licence applies. Releasing the plugins under any other terms - for
example closed source - may require a commercial JUCE licence. Check
[JUCE's licensing page](https://juce.com/legal/juce-9-licence/) before choosing
the project licence.
