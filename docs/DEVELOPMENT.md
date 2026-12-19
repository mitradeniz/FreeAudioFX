# Developer guide

## Repository layout

```text
FreeAudioFX/
├── CMakeLists.txt              # top level: JUCE, shared code, plugins, tests
├── cmake/
│   ├── OapJuce.cmake           # compiles JUCE once (oap_juce) for every plugin
│   └── OapPlugin.cmake         # oap_add_plugin() - common plugin settings
├── shared/
│   ├── dsp/                    # amp DSP blocks (header-only, mostly plain C++17)
│   │   ├── Filters.h           # TPT one-pole, RBJ biquads, envelope follower
│   │   ├── TubeStage.h         # triode curve, preamp gain stage, power amp with sag
│   │   ├── ToneStack.h         # passive TMB tone stack (Yeh/Smith model)
│   │   ├── NoiseGate.h         # hysteresis/hold noise gate
│   │   ├── CabinetModel.h      # filter-based cabinet voicings
│   │   └── CabinetSection.h    # voicings + user IR convolution, click-free switching
│   ├── fx/                     # effects library (plain C++17, no JUCE): every pedal
│   │   ├── Effect.h            # ParamSpec, EffectInfo, Effect base class, registry API
│   │   ├── FxDsp.h             # delay line, LFO, SVF, all-passes, oversampler, mix laws
│   │   ├── FxEngines.h         # FDN reverb, spring reverb, pitch shifter
│   │   ├── *Effects.cpp        # the 20 effects, grouped by family
│   │   └── Registry.cpp        # display order, lookup, factory
│   ├── amps/                   # effect amps
│   │   ├── AmpModel.h          # what an effect amp is: voicing, effects, FX knobs, colours
│   │   ├── AmpModels.cpp       # the effect amps
│   │   ├── EffectAmpEngine.*   # the signal path built from a model
│   │   └── EffectAmp{Processor,Editor}.*  # generic plugin wrapper and faceplate
│   ├── looper/                 # looper (plain C++17, no JUCE)
│   │   ├── LooperEngine.*      # record, play, overdub, undo, tempo sync, auto loop; lock-free towards other threads
│   │   ├── Rhythm.*            # the guide rhythm: clicks and drum grooves, synthesised
│   │   └── LoopUtils.h         # sample-rate conversion of a loop, waveform overview
│   ├── groovebox/              # Rhythmic Acid's engine (plain C++17, no JUCE)
│   │   ├── Channels.*          # channels, their sound parameters and units
│   │   ├── Pattern.*           # banks, patterns, tracks, steps, locks; Euclid; saving
│   │   ├── AcidBox.*           # the acid box: notes, ties and rests on a track; the acid line generator
│   │   ├── Sequencer.*         # patterns + clock -> the notes of one block
│   │   ├── Machines.*          # kick and bass (four models each), snare, hats, FM perc, acid, pad, sampler, rave, sci-fi, space
│   │   ├── Sampler.*           # samples, slices, the default break, the clock-synced recorder
│   │   ├── Mix.*               # delay/reverb send buses, kick ducking, tight lows, glue compressor, limiter, performance effects
│   │   ├── Live.*              # scales, the sync quantizer, the live recorder's queue
│   │   ├── Listen.*            # input analysis (level, onsets, YIN pitch, key) and tempo tracking
│   │   ├── SynthDsp.h          # band-limited oscillators, ladder filter, half-band oversampling, envelopes, noise
│   │   ├── Styles.*            # styles: sounds, mixes, scales and starter patterns
│   │   ├── Visuals.*           # the LED screen: the main mix measured for it (SoundFeed) and its scenes (LedScene)
│   │   └── GrooveboxEngine.*   # clock, sequencer, key zones, channel strips, outputs, sidechain, recording, mix
│   ├── art/                    # one SVG artwork per amp (generated, embedded into the plugins)
│   ├── plugin/                 # AmpProcessorBase, PedalProcessor, PedalboardProcessor, LooperProcessor, RhythmicAcidProcessor, KeyMap
│   └── ui/                     # look-and-feel, knobs, switches, cab panel, pedal, board, looper and Rhythmic Acid editors
├── plugins/
│   ├── DriveAmp/Source/        # DriveAmpEngine (DSP), parameters, processor, editor
│   ├── CleanAmp/Source/        # CleanAmpEngine (DSP), parameters, processor, editor
│   ├── effectamps/             # 10 targets from one source file
│   ├── pedals/                 # 20 targets from one source file
│   ├── Pedalboard/
│   ├── Looper/
│   └── RhythmicAcid/           # the groovebox (an instrument: MIDI in/out, 13 outputs, sidechain)
├── tests/                      # console test runners: DSP (amps, effects, effect amps, looper, groovebox) and plugin layer
├── tools/
│   ├── Snapshots.cpp           # renders editors to PNG for the docs
│   └── art/make_amp_art.py     # draws the amp artwork (shared/art/*.svg)
└── docs/
```

The DSP always lives in classes that know nothing about the plugin wrapper:
the amp **engines** (`DriveAmpEngine`, `CleanAmpEngine`, `EffectAmpEngine`),
the **effects** in `shared/fx` and the **looper engine** in `shared/looper`.
Processors only read parameters and call `process()`, and the tests drive the
DSP directly.

The pedals, the effect amps and the Pedalboard are **data-driven**: their
parameters, editors and saved state are generated from an `EffectInfo` or an
`AmpModel`, so most new plugins need no UI or wrapper code at all.

## Adding a pedal

1. Write the effect in the matching `shared/fx/*Effects.cpp` file: a class
   derived from `fx::Effect` with a static `describe()` returning its
   `EffectInfo` (id, name, category, one-line description, enclosure colour,
   advanced flag, and at most six `ParamSpec`s), plus `prepare()`, `reset()`
   and `process()` for one or two channels.
2. Register it in the file's `add…Effects()` function and add its id to the
   **end** of `displayOrder` in `Registry.cpp` (the Pedalboard's *Pedal*
   parameters store positions in this list, so inserting in the middle would
   change pedals in saved sessions).
3. Add one line to `plugins/pedals/CMakeLists.txt`:

   ```cmake
   oap_add_pedal(MyPedal myeffect "OAP My Effect" Myfx "What it does" Fx Modulation)
   ```

That's it: the pedal plugin, its stompbox editor and its Pedalboard slot all
come from the description. The effect is also available to the effect amps.
Run the tests: `FxTests.cpp` automatically stress-tests, level-checks and
benchmarks every registered effect.

## Adding an effect amp

1. Add a function to `shared/amps/AmpModels.cpp` that fills an `AmpModel`, and
   list it in `allAmpModels()`:
   - `voicing`: input high-pass, bright and pre-mid EQ, one to four
     `TubeStage` settings (gain, bias, coupling, bandwidth), Gain knob range,
     tone stack (`bassman`, `british`, `blackface`), post EQ, power amp sag,
     4x or 8x oversampling, an optional gate and the default cabinet;
   - `effects`: effects from the library, before or after the amp, with the
     parameters that stay fixed;
   - `fxControls`: two to five extra knobs (`ParamSpec`s), and
     `applyControls`, which maps them onto the effects' parameters every block;
   - `look`: background, faceplate and accent colours.
2. Give it artwork (see [Amp artwork](#amp-artwork) below): a scene in
   `tools/art/make_amp_art.py` named after the amp's id, and an entry in the
   style table in `shared/amps/EffectAmpEditor.cpp` (ornament and faceplate
   opacity).
3. Add one line to `plugins/effectamps/CMakeLists.txt`:

   ```cmake
   oap_add_effect_amp(MyAmp myamp "OAP My Amp" Myam "What it sounds like")
   ```

4. Run the tests. `EffectAmpTests.cpp` checks that every effect and parameter
   name in the model exists, that every FX knob changes the sound, stability,
   decay to silence and loudness. Adjust `voicing.outputTrim` until the
   default level lands in the collection's window (clean amps around -19 dB
   RMS, driven ones around -15 dB RMS), and use `gainCompensation` /
   `masterCompensation` if the top of the Gain or Master range gets too loud.

## Amp artwork

Every amp head is covered by an illustration: a 1200 x 400 SVG in
`shared/art/<id>.svg`, embedded into the plugins with `juce_add_binary_data`
and drawn behind a see-through faceplate. The SVGs are generated by
`tools/art/make_amp_art.py` (plain Python, no dependencies), which has one
function per scene built from small helpers (stars, glows, mountains, palms,
flames, bolts, blossoms and so on):

```bash
python3 tools/art/make_amp_art.py   # rewrites shared/art/*.svg
```

The scene is scaled to cover the whole amp, anchored at the top. Put the main
motif around x = 705 near the top (between the logo and the brand on every
amp) and keep the logo area and the brand area calm; the top and bottom bands
show the art fully, the faceplate shows it faintly.

The theme's **ornament** frames each control so it looks like part of the
artwork: `halo`, `neon`, `pixel`, `thorns`, `ornate`, `stitch`, `petals`,
`star`, `rays`, `bolts`, `pentagram`, `orbit`, `sparkles` or `rose`
(`AmpLookAndFeel::paintOrnament`). With an ornament the knobs are drawn a
little smaller so neighbouring rings never overlap. Render every editor with
`oap_snapshots` to check the result.

## The Looper

The Looper is the one plugin whose audio thread shares data with other
threads all the time, so its parts are split strictly by thread:

- **`looper::LooperEngine`** (plain C++17) is everything the audio thread
  does: the state machine behind the switches (click, double-click, hold),
  recording, the varispeed play and record heads, copy-on-write undo, the
  tempo grid, the auto loop (count-in, fixed length, one automatic layer per
  loop cycle) and the guide rhythm (`looper::RhythmGuide`, which turns the
  beat grid into clicks and drum hits). Its audio-thread functions never
  allocate, lock or wait.
  Other threads use `serviceMemory()` (hands over loop memory ahead of the
  recording) and `copyLoop()` / `loadLoop()` / `doubleLength()` /
  `halveLength()`, which ask the audio thread for a *hold* through a few
  atomics: a read hold lets playback continue, an exclusive hold stops it,
  and a hold is refused while something is being recorded. If no audio block
  has started for a second, audio isn't running: the caller then locks the
  audio thread out with a try-lock that the audio thread never waits on, and
  does the work itself. Read the comments in `LooperEngine.h` before
  changing any of this, and run the looper tests under ThreadSanitizer
  afterwards (they build without JUCE:
  `g++ -fsanitize=thread tests/LooperTests.cpp shared/looper/LooperEngine.cpp`
  plus a three-line `main`).
- **`LooperProcessor`** adds what a plugin needs: parameters, the host's
  tempo, switch events from the editor (a FIFO) and from mapped parameters,
  and a background thread that copies the loop whenever it has changed,
  makes the waveform overview and compresses the copy (FLAC), so that
  `getStateInformation()` can return the loop without waiting. The state is
  a small binary container: the parameter XML, then the audio.
- **`LooperEditor`** only reads `LooperProcessor::getStatus()` and the
  overview 30 times a second and sends switch events; it never touches the
  engine.

## Rhythmic Acid (the groovebox)

Rhythmic Acid is built in phases (see its manual). The parts so far:

- **`groovebox::Channels`** defines the 12 channels (8 used in v1) and their
  sound parameters. Sound parameters are normalised everywhere (host
  parameters, parameter locks, the engine), and the conversions to real units
  live in `Channels.cpp`, so the plugin's parameters and the engine always
  agree. Parameter numbers are stored in patterns: only append.
- **`groovebox::Pattern`**: a `Bank` of 16 patterns, a `Track` per channel
  (up to 128 steps, its own length and speed), `Step`s with note, velocity,
  length, probability, micro timing, retrigs, accent, slide and up to four
  parameter locks. A bank is about 600 KB, so it lives on the heap.
  `serialise()` / `deserialise()` store only the steps that differ from a
  blank one.
- **`groovebox::Sequencer`** turns a bank and the clock into the notes of one
  block. Consecutive blocks are joined into one timeline, and every note gets
  its sample from a single rule (`sampleOf()`), so each note falls into
  exactly one block whatever the block sizes, even when it lies on half a
  sample (44.1 kHz at 120 BPM). A jump on the timeline (the host relocates or
  loops) ends the notes still sounding and restarts from the bar the new
  position is in; a tempo change re-anchors the rule. Pattern changes wait for
  the playing pattern's change length. Probability is a hash of the step's
  place on the timeline. Note-offs carry their note-on's id, so the end of an
  earlier note never cuts a newer one. Nothing allocates (events are sorted by
  insertion sort).
- **`groovebox::Machine`**s make the raw sound of a note (one per channel,
  created once, allocation only in `prepare()`). Mono machines end a note only
  when the note-off carries its id; slides reach them as `legato` note-ons
  (from the step's slide flag, or overlapping live keys). The sampler reads a
  `SampleData` it never owns: the engine hands it the current one at the start
  of every block (`setSample()`), and a different pointer stops its voices
  before anything is read, so the old sample may be freed once the audio
  thread has moved on. Its time-stretch overlaps Hann-windowed grains and
  starts each grain where it best continues the playing one (WSOLA), which
  keeps steady tones at their pitch.
- Channels 9-11 (RAVE, SCI-FI, SPACE) are machines with four models each,
  chosen by the `paramModel` sound parameter (its choices are named per
  channel, `modelName()`); the engine passes the model in `MachineControls`.
  The RAVE machine's chord memory starts a voice per chord tone, all ended
  by the key's id. MIDI channel 1 goes through the key zones, MIDI channels
  2-12 straight to that channel (`Note::channel`). The SPACE machine's
  vocoder reads the sidechain through `MachineControls::sidechain` (the
  piece's copy of the input, set before every slice). Every strip owns one
  instance of each insert effect (the collection's Chorus, Phaser,
  Distortion, Lo-Fi and Freeze pedals), runs the chosen one between the
  drive and the fader with its own dry/wet blend (exactly dry at 0 %), and
  does not rest while an insert is on.
- **`groovebox::Recorder`** records into memory the message thread allocates
  when it arms it. The audio thread starts on the next bar line (by the same
  clock as the sequencer, or at once without one), stops at the asked length,
  and hands the result back through an atomic state; the message thread takes
  it. The engine feeds it the sidechain (before the outputs are cleared) or
  the main mix (after rendering).
- **`groovebox::Engine`** owns the clock (the host's transport, or an own
  clock), the sequencer, the default key zones for MIDI notes and a channel
  strip per channel: machine, filter (with envelope), drive, a DC blocker,
  level and pan, and the routing (every channel writes either to its own
  stereo pair or, when it has none, to the main mix). Sound settings
  (parameters, a note's locks, two tempo-locked LFOs) are turned into
  `MachineControls` every 32 samples counted from `prepare()`, and whatever
  changes inside a slice is smoothed per sample; machines and strips decide
  to fall silent per sample. Together that keeps the output the same at any
  block size, which the tests check sample by sample. A note's parameter
  locks replace the channel's settings for that note only. The sidechain is
  read before any output is written, because in a plugin its buffers are the
  same as the main output's. Levels leave 3 dB of headroom for the mix.
  The engine works in pieces of at most 512 samples (`maxChunk`, what the
  mix's buffers hold), splitting the host's block, the notes and the clock.
- **The mix** (`Mix.*`): every strip on the main mix adds into the delay and
  reverb `SendBus`es after its fader, pan and ducking; the buses run the
  collection's own Delay / Tape Echo and Reverb / Shimmer at 100 % wet and
  add their returns to the main mix, then `TightLow` (when on: a 4th-order
  Butterworth high-pass at 28 Hz on both sides, and a Linkwitz-Riley
  high-pass at 110 Hz on the side, with the all-pass it sums to on the
  middle, so the stereo above is kept; it rests after half a second of exact
  silence, found per sample), the `BusCompressor` and the `Limiter` (no
  look-ahead, exactly transparent below its ceiling) work on it. `MixSettings`
  starts with the tight lows off, so the engine is neutral; the plugin's
  `tight_low` parameter starts on.
  A bus wakes on the first non-zero sample sent to it (setting the effect's
  parameters before its reset, so its smoothing starts there) and rests after
  a second of silence in and out, both found per sample: with the effects
  themselves independent of how they are called, the whole mix renders the
  same at any block size. Ducking is an envelope started by the kick's notes,
  rendered per sample for the piece and read by every strip (and the input
  channel). The input channel is the sidechain, copied before the outputs are
  cleared; its sends are taken before its level.
- **`RhythmicAcidProcessor`** is an instrument with 13 stereo outputs (main +
  12 channels) and a sidechain input, which it marks as an auxiliary input for
  VST3 hosts (`getPluginHasMainInput()` returns false). The message thread
  owns the bank (edits go through `editPattern()`); every change is published
  as a fresh copy through an atomic pointer, and the bank the audio thread
  lets go of is handed back through a second one and freed on the message
  thread, so the audio thread never locks or frees. The audio thread takes a
  new bank only once the previous one has been collected. MIDI program
  changes choose the pattern at once and the Pattern parameter follows. The
  sample goes the same way as the bank: the message thread keeps the current
  one (a `shared_ptr` for the editor and saving) and hands the audio thread
  its own copy through an incoming and a retired atomic pointer. The state is
  the parameter XML plus the bank (base64) and the sampler: its settings, and
  the sample as 24-bit FLAC (base64) unless it is the default break, which is
  made again on loading.
- **Playing live** (`Live.*`): live notes can name their channel (`Note::channel`,
  from the panel's keyboard and the key map) or go through the key zones.
  Scale lock snaps live notes of the pitched channels and remembers the shift
  per held key, so the key-up ends the right note. While `record` is on and
  the clock runs, a live note is placed by the `SyncQuantizer` (which learns
  the player's average distance from the grid, swing included, and takes it
  off) and pushed into a single-producer/single-consumer `RecordQueue` with
  its step, micro timing and velocity; its key-up pushes its length. The
  processor's timer writes them into the bank under the bank lock and
  publishes one copy.
- **Funny mode** (`Listen.*`, `Engine::listen`): the `InputAnalyzer` runs on
  the sidechain copy of every piece: a fast and a slow envelope (above 100 Hz)
  find note starts, YIN at half the sample rate finds the pitch (confirmed
  over two frames), pitch classes fade over ten seconds and are matched
  against Krumhansl-Kessler key profiles; the `TempoTracker` autocorrelates
  the rise in level per 256-sample hop over six seconds (preferring the faster
  of two tempos that score alike). Reactions never act at once: hits and the
  echo are scheduled as notes on the clock (`Generated`, merged with the
  block's notes and played like live notes on a channel, but never
  recorded), key follow takes effect at the next bar line, and energy and
  space follow the input's level. The tempo lock sets the own clock to the
  tracked tempo and nudges it with the phase of note starts near a beat (a
  small tempo change, so the sequencer re-anchors instead of jumping).
- **Performing:** a step's `condition` is checked against its track's loop
  count (`n / length`) and the fill flag before its probability. The bank
  also holds eight `Scene`s and the `song` (bank format 2; format 1 still
  loads). In song mode the engine asks for the next entry's pattern one
  change length ahead (`songEntryAt (beat + change)`), so the sequencer
  switches exactly on the entry's boundary; the song is laid along the
  clock's timeline. `Engine::param()` lets the crossfader morph whatever
  differs between scene A and B (locks still win). `PerformFx` keeps four
  seconds of the main mix for stutter (the first pass plays live and is
  recorded, then it loops with a short crossfade) and tape stop (a read head
  slowing to a standstill), then a DJ filter and the build-up; with all of it
  off it only records, and the mix passes untouched.
- **Outside gear:** the engine keeps the note each voice id was sent with
  (`sounding`), so every note-on it plays and every note-off it ends is
  listed for the block (`getRelease()`), the off naming the same note even
  when a lock or scale changed the pitch in between; the processor turns
  those into MIDI out (per sequencer note or for everything). An *outside
  only* channel triggers as usual but its strip is silent. CV and gate go on
  channel 12's own stereo pair (`cvChannel`, `cvPerOctave`; drums give a
  10 ms trigger). MIDI clock out is written from the block's start beat
  (`getBlockStartBeat()`) on the ticks' own samples; MIDI clock in counts
  ticks since *Start* / *Song Position*, smooths the tick interval and, while
  ticks keep coming, overrides the host's tempo and position in
  `readTiming()`. MIDI thru is copied before the buffer is cleared and added
  back after the plugin's own MIDI.
- **Looping and the timing help:** `PerformFx` keeps ten seconds of the
  main mix; a *repeat* loops the stretch (beat, half bar, bar) before the
  one the clock is in, read from the place the clock has reached, and
  freezes the history while it plays so a long hold never overwrites it.
  The timing help (`Engine::helpTiming`) measures every live note-on against
  the steps around it (swing included); one that comes up to
  `timingWindow` early is recorded at once (where it was played) but heard
  on its step: inserted into the piece's notes in time order, or scheduled
  like funny mode's notes when its step lies in a later piece, and its
  note-off moves by as much. The audio looper is the Looper plugin's
  `LooperEngine`, owned by the processor: it runs after the engine on the
  main mix (in place, *Mix*) or on a copy of the sidechain made before the
  engine writes the outputs (*Input*, added to the mix), with the
  groovebox's clock as its timing; it only runs once it has been switched
  on, its memory is serviced by the timer, and its switches come from the
  panel through a FIFO. It follows the clock: when the clock stops the
  processor taps the looper's stop switch, and when it starts again it taps
  the loop switch, so playback starts over on the bar line. The transport
  LOOP button and the Q key are not a pedal: they record, then play, then
  stop (`pressLoop()` sends stop instead of a second loop press, so they
  never overdub); the LOOP strip keeps the pedal's switches. While a loop of
  the mix plays, `Settings::patternSilent` keeps the sequencer's notes from
  starting (live notes still play). Recording keeps a copy of the pattern its take
  starts writing into, for UNDO (swapped back and forth). The Freeze insert
  only holds while the clock runs or a key is held on its channel, and fades
  out at once otherwise.
- **Styles** (`Styles.*`): a style is a function from an instrument
  (`Role`) to its sound settings (starting from the instrument's defaults), a
  mix, a scale, and a starter pattern written per instrument with a seeded
  random source, for the channels' instruments as they are (two acid channels
  get different lines). `RhythmicAcidProcessor::applyStyle()` sets the host
  parameters and writes the pattern into the first empty one. Styles are
  appended (the saved style is an index). The rolls are ordinary trigs with
  retrigs and the condition *4:4* (`roll()`, `rollsEveryFourth()`), placed so
  the claps on two and four stay on every bar.
- **Android:** `plugins/RhythmicAcid/Projucer/RhythmicAcid.jucer` builds
  Rhythmic Acid as a standalone app with the Projucer's Android exporter (the
  CMake API has no Android support). It lists the plugin's sources by hand
  (the plugin file, processor, key map, editor, `groovebox/`, `looper/` and
  `fx/`), so **add new source files there too** and resave it; the written
  `Builds/Android` and `JuceLibraryCode` are committed so Android Studio can
  open them directly. It takes the JUCE modules from `build/_deps/juce-src`.
  The debug configuration is optimised and arm64-only, and both build types
  are signed with Android Studio's own debug key.
- **The LED screen** (`Visuals.*`): `SoundFeed` runs on the audio thread
  after the looper: two-pole splits at 150 Hz and 2.5 kHz, peak followers
  (3 ms up, 150 ms down), hit detectors on the lows and highs (a fast
  envelope above 1.8 times a 250 ms one, 60 ms apart) and the mix decimated
  to about 1.6 kHz into a ring of atomics; any thread reads a `Picture`.
  `LedScene` (message thread, 30 frames a second) turns the picture, the
  beat, the bar and the kick's, snare's and hats' trigger counts into a
  72 x 18 frame: a beat pulse from the clock's phase scales every dot, a hit
  (trigger or heard) spawns a ring and a zoom, a level 0.3 above its 2.5 s
  average bursts (at most every 4 s). Each frame first warps the previous one
  (zoom about the centre, a small turn whose direction flips every bar, a
  hue rotation, a decay that is longer when loud) into a trail, draws the
  scene over it (brightest wins), splits red and blue on a strong pulse, and
  keeps the result for the next frame; deterministic for the same input.
  The panel writes it into a 72 x 18 image (alpha = the brightest channel,
  so unlit dots show the dark under them) and draws it sharp, then a cached
  mask of black around round dots (made once at four times the size), then
  the same image again, smooth and at 40 %, as glow. `screen` in `<Play>`
  keeps the mode.
- **The PLAY strip's surface** (`RhythmicAcidPanel::Keyboard`): one
  component that lays out cells (keys, pads, a ribbon, buttons) for the
  selected channel's instrument whenever the instrument, the channel or the
  octave changes, and draws and hit-tests them itself. Every mouse source
  (finger) keeps its own note. SLIDE holds a released note until the next
  one starts (300 ms at most) so the engine's overlapping-keys legato
  glides; ACCENT sends `Note::accent` through `playKeyNote()`, which the
  engine plays as an accented note and recording writes as an accented step.
  Model, chord-type and waveform buttons set the channel's parameters.
  `noteFor()` starts the bass at 36, the acid line at 48, others at 60.
- **Step gestures:** `stepAt()` finds the step (and in ALL TRACKS the row)
  under the mouse; `pressStep()` starts a `StepGesture` (paint on an empty
  step, erase with the right button, `pressedOn` on a set step), `dragStep()`
  paints or erases what it passes (any row in ALL TRACKS, the pressed one's
  row otherwise) or turns `pressedOn` into a move, and `releaseStep()`
  clears a step that was only clicked or copies the moved `Step` whole and
  blanks the old one. Every change goes through `processor.editPattern()`
  like the other edits. `shiftTrack()` rotates the steps inside the track's
  length. ALL TRACKS (`allTracks`) paints the rows over the middle page
  (`paintAllTracks`, `rowStepBounds`) and hides the middle page's
  components in `showMiddle()`. `dragOverSteps()` replays a gesture for the
  tests.
- **The acid box:** `groovebox/AcidBox.*` sees a track as notes, ties and rests (`gateOf`, `setGate`: a
  tie is a step the note before still covers, made by lengthening that note; a note is
  `acidGateTicks` long) and writes lines (`acidLine`, `AcidLineSettings`, around `acidBaseNote`
  36). The engine transposes a channel's sequencer notes (`setTranspose`; taken on the next bar
  line, at once without a clock; `ChannelSettings::keysTranspose` turns live notes on the
  channel into transposes, C3 = 0) and runs the chain (`Settings::chainChannel/chainLength/chain`):
  it asks the sequencer for each pattern in turn and asks for the next as soon as
  `Sequencer::hasTaken()` says the last was taken, so each plays to its next pattern change;
  a channel stopped in the session stays stopped. RUN is `followPattern()`, STOP
  `launchClip (c, -1)`. `RhythmicAcidPanel::AcidBoxPage` (view 5) edits through
  `editPattern()`; its hooks for the tests are `clickAcidBox()`, `pressAcidBoxKey()` and the like.
  `AcidBoxTests.cpp` covers gates, lines, transpose and the chain.
- **Quality** (`groovebox::Quality`, `Settings::quality`, `MachineControls::quality`, the
  `quality` parameter): ECO runs the acid ladder at the base rate, HIGH at twice it (the
  old sound, sample for sample), ULTRA runs the acid oscillator, drive and ladder at four
  times the rate and the hard kick's shaper, the grit bass and every strip's drive at
  twice, each brought back down with `synth::HalfBand`: a polyphase IIR half-band (two
  all-pass chains, 8 coefficients from the elliptic design for a 0.05 transition band;
  flat to 0.9 of Nyquist, over 100 dB down above 1.1 of it, a few samples of delay).
  `testQuality` measures the alias below a driven high note.
- **Limiter ceiling and readouts:** `MixSettings::ceiling`, `Limiter::setCeiling()` and
  `takeLowestGain()`; `Engine::takeLimiterGain()`; the processor's `ceiling` parameter
  (-0.2 / -0.5 / -1 / -2 dB, also for the looper's limiter), `takeOutputPeak()`,
  `takeLimiterGain()`, `getCpuLoad()` / `takeCpuPeak()` (block time over block length,
  timed in `processBlock`) and `getBlockSize()`.
- **The AUDIO page** (`RhythmicAcidPanel::AudioPage`, view 4): quality and ceiling buttons
  set their parameters, the limiter and master are attachments, and the sound card panel
  is a `juce::AudioDeviceSelectorComponent` in a viewport. The shared UI library is built
  once for every plugin, so it cannot include the standalone wrapper: the plugin's entry
  point (`plugins/RhythmicAcid/RhythmicAcidPlugin.cpp`, compiled per plugin) sets
  `standaloneDevices` / `standaloneMuteInput` on the processor from
  `juce::StandalonePluginHolder::getInstance()`, which is null inside a DAW.
- **Styles:** an instrument a style's groove does not use goes through `spare()` (a quieter
  sound that fits the style) instead of being switched off; `styleMenuOrder`,
  `numDarkStyles` and `styleIsOther()` order the STYLE menu; `applyStyle()` sets the
  `tempo` parameter too. Style numbers are saved: only append (HARD TECHNO 14, BRUTALIST
  15, NOIR RAVE 16). The panel's `silentReason()` names why a channel is silent.
- **The app icon:** `oap::ui::drawRhythmicAcidIcon()` draws it; the snapshot tool writes
  `rhythmic-acid-icon.png` (1024 px), committed as `plugins/RhythmicAcid/icon.png` and given
  to `oap_add_plugin (... ICON icon.png)`, which passes it to JUCE as `ICON_BIG` (the
  macOS .icns and the Windows .ico are made from it at build time).
- **The tempo on the screen** (`bpmBounds()`): a drag sets the `tempo`
  parameter (half a BPM a pixel, a tenth with shift), a double-click opens a
  `TextEditor` over it; while a DAW or an outside MIDI clock leads, it only
  says so on the screen.
- **The compact layout:** on iOS and Android (`compactAllowed`) the editor
  fills the screen; when the whole panel would show at less than 0.72 of
  its size (a phone) it scales the panel to the width left of a rail of
  four buttons and translates it to the part asked for (`showSection`:
  rows 0, 250 or the bottom, gliding by a 60 Hz timer); ALL fits it whole.
  It keeps clear of the display's safe area. Desktop builds never use it
  (tests switch it on with `setCompactLayoutAllowed`).
- **Kick and bass models:** the kick and the bass read `MachineControls::model`
  like RAVE, SCI-FI and SPACE (`hasModels()`); model 0 (Classic, Saw) is the
  old sound sample for sample. Rumble feeds the kick into four delay lines
  (21-39 ms) mixed by a Hadamard matrix with a 240 Hz pole in the loop and a
  feedback for a T60 of 1.3 s times Decay, low-passes the result twice at
  110 Hz and ducks it for 50 ms on every kick. Hard drives the kick plus its
  rumble through a waveshaper whose input is divided by its own envelope
  (so every part is driven alike and still decays). Boom is a slow sine with
  a little saturation. The non-classic kicks fade the old kick out over a
  few ms instead of resetting its phase. The bass's sine subs use `subOf()`:
  an octave down only while that stays at or above 34 Hz.
- **Instruments on the channels:** `Role` is a channel's instrument
  (`reserved` = empty); `roleOf (c)` is only the one it starts with, and the
  names, defaults and models in `Channels.h` take a `Role`. Each channel
  carries `ChannelSettings::role` (from the host parameter `chN_instrument`).
  Every strip makes all twelve machines up front (about 1.3 MB for all twelve
  strips at 96 kHz), so switching on the audio thread only resets the old and
  new machine, the strip's filter state, locks and held notes, and points
  `strip.machine` at the new one: nothing is allocated. Everything that used
  to go by channel number goes by instrument now: the kick's ducking, the
  lines that funny mode and the scale lock move, CV's pitched or drum gate,
  the key zones (`noteTarget (note, velocity, roles)`: the first channel
  with the zone's instrument) and funny mode's hits and echo (the first
  PERC and ACID). `setInstrument()` resets the channel's sound settings
  from Tune on to the instrument's (or the last style's), keeping level and
  pan.
- **Funny mode 2** (`ChordListener` in `Listen.*`, `Engine::listen`,
  `Engine::funnyPitch`): the input is averaged down to about 12 kHz, and
  every 512 of those samples a 4096-point radix-2 FFT (Hann) of the last
  third of a second is taken; its peaks from 70 Hz to 1.1 kHz add up to
  pitch classes (smoothed), scored against the 24 major and minor triads
  (root weighted 1, third and fifth 0.85; a chord without a third goes by
  the key). A chord is taken after winning two hops in a row. Chord
  follow takes it on the next beat line; `funnyPitch` moves a bass or pad
  note by the interval from the scale lock's root and snaps it to the
  triad (`snapToChord`). Key follow keeps the pattern's mode
  (`isMinorScale`): same mode, the heard root; otherwise the relative key;
  then notes snap to the heard key's natural scale. Build accumulates each
  bar's level (while playing) and note starts, smooths it bar to bar and
  compares it with a slow average (5 % a bar) to pick a tier; a channel
  rests (`resting`) when its instrument's tier (`tierOf`) is above the
  current one. A rise spends a bar with `fillNow` (its last beat) and
  `buildUpNow` (towards the peak) fed to the sequencer and `PerformFx`.
- **Clips and the arrangement:** the sequencer keeps a `Source` per
  channel: follow the playing pattern, a clip (a pattern and its `origin`,
  the beat its step 0 falls on) or stopped. `Settings::clips` (from the
  processor's atomics, written by the session grid) are requests with a
  serial; a request that differs from a channel's source is taken at the
  next multiple of the playing pattern's change length, in the same loop as
  pattern changes, so `process()` still cuts the block at boundaries and
  plays each piece channel by channel (`playTrack`). In arrangement mode the
  pieces end on every bar line instead and `arrangeAt()` takes each
  channel's pattern for that bar from `Bank::arrangement`, with the clip's
  origin at the first bar of its run. The arrangement has its own position,
  not the host's bar number: `arrangeBarAt()` counts bars from an anchor
  (a beat on a bar line and the bar it plays), set when the clock starts or
  arrangement mode is switched on (at the start marker, `startBar()`) and
  when the panel asks for a jump (`Settings::arrangeJump`, a bar and a
  serial, taken at the next bar line). Past the last bar it goes round from
  the marker, so changing the length never moves the playhead; the bar it
  plays is published for the panel (`getArrangePosition()`).
  Recording and the timing help use the channel's own source
  (`patternOf`, `stepsAt`). Bank format 3 adds the arrangement and format 4
  its start marker (older formats still load).
- **Meters:** `renderStrip` keeps the peak of what it adds to the output
  (after fader, pan, ducking) and raises `channelPeaks[c]` once per call;
  the panel takes it (`takeChannelPeak`, an exchange with 0). The processor
  measures the main output after the looper (`takeMainPeak`). The mixer page
  (`RhythmicAcidPanel::MixerPage`) is a set of ordinary attachments to the
  channel, input and mix parameters, so it needs nothing of its own in the
  state.
- **MIDI learn:** the audio thread passes controller messages through a FIFO;
  the timer binds the next one to the parameter being learned and moves
  bound parameters with `setValueNotifyingHost`. Bindings, the key map
  (`KeyMap`, keys named by the character they type), the keyboard octave and
  the window size are part of the state; `saveProject()` / `loadProject()`
  write and read that state as a file.
- **`RhythmicAcidPanel`** is the working panel (1200x900): it keeps a copy of
  the pattern it edits and refreshes it 30 times a second, and never touches
  the engine. It shows one middle page (SOUND in four pages of knobs, STEP,
  TRACK) and one strip at a time; the screen is painted from the processor's
  getters (transport, loop status, timing report), and the two sun disks in
  the top corners (flickering flames that flare on the kick) are animated
  by the same timer. **`RhythmicAcidEditor`** is the plugin window around it: it
  scales the panel with a transform to the window's size (fixed aspect ratio,
  resizable from the corner). The panel listens to its children's mouse
  events to offer MIDI learn on right-click, using a map from each control to
  its parameter.

`oap_add_plugin` takes `SYNTH`, `MIDI_INPUT`, `MIDI_OUTPUT` and
`KEYBOARD_FOCUS` for instruments like this one, and `ICON icon.png` (a 1024 px
PNG beside the plugin's CMakeLists) for an app icon.

## Adding a completely new plugin

1. Create `plugins/MyEffect/` with `Source/` and a `CMakeLists.txt`:

   ```cmake
   oap_add_plugin(MyEffect
       PRODUCT_NAME    "OAP My Effect"
       PLUGIN_CODE     Myfx          # 4 characters, exactly one upper-case letter, unique
       DESCRIPTION     "What it does"
       VST3_CATEGORIES Fx
       SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)
   ```

2. Add `add_subdirectory(plugins/MyEffect)` to the top-level `CMakeLists.txt`.

> [!IMPORTANT]
> Never change a released plugin's `PLUGIN_CODE`, effect or model **id**, or
> parameter IDs: hosts use them to find the plugin and to restore sessions and
> automation.

## Real-time rules for DSP code

- No memory allocation, locks, file or console I/O in `process()`. Allocate in
  `prepare()`.
- Smooth every parameter that changes gain or filter coefficients.
- Non-linear stages run oversampled; linear filters run at the base rate where
  possible.
- Handle any block size, including blocks larger than the size given to
  `prepare()` (some hosts do this).
- Guard against denormals (`juce::ScopedNoDenormals` in `processBlock`, and
  flush decaying states to zero).
- Report latency and tail length to the host.
- Portability: the code is built with GCC, Clang and MSVC on three platforms.
  Don't pass explicit template arguments to `juce::jmax`/`jmin`/`jlimit`
  (some instantiations don't exist on ARM); use `std::max<T>` instead.

## Tests

`tests/` builds two console runners. `oap_dsp_tests` tests the DSP directly:

- `DspTests.cpp`: biquads, the tone stack model, cabinets and IRs, the Drive
  and Clean amps (stability at 44.1-192 kHz and block sizes 1-2048, silence,
  gate, levels, distortion amounts, aliasing, click-free cabinet switching, CPU),
- `FxTests.cpp`: the effect building blocks and every effect (parameter specs,
  stress with random automation, decay to silence, levels, CPU),
- `EffectAmpTests.cpp`: every effect amp (model validity, stress, silence,
  calibrated levels, FX knobs, gates),
- `LooperTests.cpp`: the looper engine (sample-exact playback and loop point,
  overdub layers, undo/redo, the switch gestures, stop modes, speed and
  reverse, tempo sync, the auto loop and count-in, every rhythm pattern and
  time signature, memory limits, and copying / loading / resizing the loop
  from another thread while audio runs, starts and stops) and the loop
  helpers. `oap_dsp_tests --only looper` runs just these.
- `GrooveboxTests.cpp`, `SequencerTests.cpp`, `MachineTests.cpp`, `SamplerTests.cpp`, `MixTests.cpp`, `LiveTests.cpp`, `FunnyTests.cpp`, `PerformTests.cpp`, `ExternalTests.cpp`, `StylesTests.cpp` and `VisualsTests.cpp`:
  Rhythmic Acid's engine, sequencer and machines (steps on the exact sample at any block size and on half samples,
  odd tempos and sample rates, swing, micro timing, retrigs, probability,
  polymeters and speeds, pattern changes on the bar, transport stops, loops
  and jumps, slides, parameter locks reaching only their note, the own clock,
  outputs and the fallback to the main mix, MIDI notes through the key zones,
  the sidechain, silence, Euclidean rhythms and saving banks; every machine
  sounding and falling exactly silent, wild settings, acid pitch, slides and
  accents, kick pitch drop, the kick's rumble (low, ducked), hard and boom
  models, the sub's pitch and floor, grit and reese, open hats, the pad's chord and chorus, filter
  types, drive, both LFOs, and CPU; slices played sample for sample, pitch,
  reverse, Start, Decay, Lo-Fi, the stretch's length, pitch and evenness,
  other sample rates, the choke, recording on the bar line, free recording,
  resampling, and swapping samples while one plays; the delay's timing and
  ping-pong, the reverb's tail, rest and wake, dry own outputs, ducking,
  solo, the input channel and its sends, the tight lows (sub-sonic cut, mono
  bass, stereo kept above, exact rest), the LED screen (bands and hits heard
  where they are, every scene in range, dim at rest and bright with the
  music, faces smiling with the bass, rings on a kick or a heard hit, the
  beat's pulse, AUTO every eight bars, OFF dark, the same frame for the same
  input), compressor, limiter, and all of the
  mix at any block size; scales, the sync quantizer learning a late player
  and keeping swing, live recording's steps, micro timing and lengths, scale
  lock and notes sent to a channel; pitch, note starts, key and tempo heard
  from the input, hits, echo, key follow, space, and the tempo lock landing
  the kick on outside clicks; trig conditions and fills, the song on its
  boundaries, scenes and the crossfader, stutter repeating exactly, tape
  stop, the DJ filter, build-up, random lines in key, and saving format 2 as
  well as reading format 1; note-ons and note-offs listed for MIDI out with
  matching notes, outside-only channels, CV pitch and gate; the repeat in
  time and letting go; the timing help within and across blocks, its
  readout, and notes too early or late for it; the freeze insert letting go
  when the music stops; every style's sounds in range, its starter pattern
  in key and playing, and the same seed writing the same line).
  `oap_dsp_tests --only groovebox` runs just these.

`oap_plugin_tests` (`PluginTests.cpp`) tests the plugin layer: it runs the
Looper like a host does, with its audio on a separate thread, and checks the
session state (the loop is saved and restored exactly, also at awkward
moments and from broken data), sample-rate changes, audio files, host tempo
and time signature, the auto loop, switches mapped to parameters, bus
layouts and the editor. `RhythmicAcidPluginTests.cpp` checks Rhythmic Acid
as a host sees it: buses and parameters, a channel moving to its own output
and back to the main mix when the host switches that output off, MIDI in,
the MIDI out test, program changes, the computer keyboard, the own clock, the
sidechain, editing patterns while audio runs, pattern changes on the bar, the
saved state with its patterns, the sampler (loading a WAV file, playing it,
saving it as FLAC with the project, recording the sidechain on the bar line,
resampling, slices to steps), the mix (solo, the input channel), the key map
and keys for a channel, live recording into the bank, MIDI learn, project
files, funny mode hearing the sidechain, scenes, random tracks and the song
in the project, outside gear (MIDI thru, clock out on its samples, an outside
clock running the sequencer, CV on channel 12, outside-only channels),
looping (a bar of the mix recorded from the bar line and played with every
channel muted, the input looped, the loop to the sampler, REC starting the
clock and UNDO), the timing help, and the editor with its keys
(`oap_plugin_tests --only rhythmicacid`).

Run them after every change to the DSP or to a processor. For host-level testing,
[pluginval](https://github.com/Tracktion/pluginval) is recommended:

```bash
pluginval --strictness-level 10 --validate "path/to/OAP Drive Amp.vst3"
```

## Tuning the sound

The voicing constants live at the top of each engine's `.cpp` file and in its
`prepare()` method (Drive and Clean amps), in the model entries in
`AmpModels.cpp` (effect amps), and in each effect's class in `shared/fx`.
Change them, rebuild the Standalone app or the plugin, play, repeat, then
re-run the tests so the level and stability checks still pass.

## Commits

The project is public, so commit messages are in English: a short imperative
subject ("Add tape echo pedal", "Fix denormals in the spring reverb"), a blank
line, then what changed and why.
