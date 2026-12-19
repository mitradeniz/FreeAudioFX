# OAP Rhythmic Acid (in development)

<p align="center"><img src="../assets/rhythmic-acid.png" width="100%" alt="OAP Rhythmic Acid's matte black panel: Ra's sun disk in the top corners, the Eye of Ra by the name, the transport with PLAY, REC and LOOP, the screen with the pattern, tempo, position, what each channel plays, the loop and the timing, the 16 patterns, the channels, the step sequencer with an acid line, the acid's SYNTH knobs and the PLAY strip with the keyboard"></p>

Rhythmic Acid will be the collection's groovebox: a sequencer, drum machines,
an acid line, a bass, a space pad and a sampler in one instrument, made for
acid, rave and sci-fi sounds. It runs as a plugin in your DAW (VST3, and AU
on macOS) and as a standalone app. Later it will listen to the instrument you
play and answer it (**funny mode**), and fit its rhythm to yours (**sync
mode**).

> [!NOTE]
> Rhythmic Acid is built in phases. **Phases 1-5 are in: the sequencer, the
> sound machines, the sampler, the mix, and playing live** (keyboard, key
> map, scale lock, live recording that learns your timing, MIDI learn,
> project files). That is everything planned for version 1.0; it now needs
> testing in DAWs before the first release. Phase 6 adds **funny mode** and
> the **tempo lock**, phase 7 **performing** (trig conditions, fills, song
> mode, scenes and a crossfader, stutter, tape stop, a DJ filter, build-ups,
> random lines), phase 8 the **RAVE** channel (hoover, stab, piano, organ
> with chord memory), phase 9 the **SCI-FI** channel (ring modulator, sample
> and hold, laser, metal), phase 10 the **SPACE** channel (brass, strings,
> choir, vocoder) and an **insert effect** on every channel, phase 11
> **outside gear** (MIDI out and thru, MIDI clock in and out, CV and gate),
> phase 12 **looping** (one-key recording into the pattern, an audio
> looper, beat repeat), the **timing help** and a simpler panel with a
> screen, phases 13-14 fixes, key learn and **styles**, phase 15 **any
> instrument on any channel** (two acid lines on one screen, say), phase 16
> the **mixer** page, phase 17 the **session** grid of clips and the
> **arrangement**, phase 18 **funny mode 2** (it follows your chords and
> builds the song on your energy, always in key and in time). Since then:
> **dark and hard styles** (dark techno, industrial, cyber noir, French
> electro; harder, faster techno, acid and rave), **kick and bass models**
> for a low end you feel on a big system (rumble, hard and boom kicks; sub,
> grit and reese basses) and **TIGHT LOW** on the master; and a small
> psychedelic **LED screen** that draws the sound.

- [What is already fixed](#what-is-already-fixed)
- [The sequencer](#the-sequencer)
- [The acid box](#the-acid-box)
- [The machines](#the-machines)
- [Instruments on the channels](#instruments-on-the-channels)
- [The channel strip](#the-channel-strip)
- [The sampler](#the-sampler)
- [The mix](#the-mix)
- [The mixer page](#the-mixer-page)
- [Session and arrangement](#session-and-arrangement)
- [The working panel](#the-working-panel)
- [Audio: quality, output, sound card](#audio-quality-output-sound-card)
- [The LED screen](#the-led-screen)
- [Playing live](#playing-live)
- [MIDI learn and projects](#midi-learn-and-projects)
- [Funny mode and the tempo lock](#funny-mode-and-the-tempo-lock)
- [Performing](#performing)
- [Looping](#looping)
- [Styles](#styles)
- [Outside gear](#outside-gear)
- [Notes and keys](#notes-and-keys)
- [Testing it in your DAW](#testing-it-in-your-daw)
- [What comes next](#what-comes-next)

## What is already fixed

These parts will not change any more, so projects you make now keep their
routing, automation and patterns:

- **12 channels.** Each plays one of eleven instruments: KICK, SNARE, HATS,
  PERC, ACID, BASS, PAD, SAMPLER, RAVE, SCI-FI and SPACE. They start in that
  order with channel 12 empty; any channel can take any instrument, and two
  channels the same one (see [Instruments on the channels](#instruments-on-the-channels)).
  While CV is on, channel 12's output carries CV and gate.
- **13 stereo outputs:** *Main*, then one per channel (*Kick* ... *Space*, *Channel 12*).
  A channel plays on the main mix unless its **Output** is set to *Own Output*
  and your DAW has that output switched on.
- **One sidechain input** (stereo or mono): the input funny mode will listen to.
- **Android:** the same groovebox as an app (an early test build); build it
  with Android Studio, see
  [building for Android](../BUILDING.md#android-rhythmic-acid-as-an-app-early-test-build).
  On a phone the panel fills the screen's width (big enough to touch) and a
  rail on the right moves the view: **TOP** (transport, screen, patterns),
  **STEPS** (channels, sequencer, the page of knobs), **PLAY** (down to the
  keyboard and the strips) and **ALL** (the whole panel, small). On a tablet
  the whole panel fits.
- **MIDI in and MIDI out** (notes, and MIDI clock both ways).
- **Parameters:** for each of the 12 channels its 26 sound settings (below),
  Mute, Output, Solo, Outside Only and Instrument; then Master Level, Tempo (the tempo of the own clock
  when the DAW gives none), **Pattern**, the mix's 16 settings, Record,
  Quantize, Scale Lock, Scale Root and Scale, funny mode's 9, the 13 of
  performing (Arrangement Mode among them), the 6 of outside gear and the 7 of looping. Every one
  can be automated, and every sound setting can also be locked on a step
  (a single snare hit into the reverb, say).
- **Patterns** are saved with your project, and so is the **sample** (as
  lossless FLAC inside the project).

## The sequencer

- **16 patterns** (A01-A16). A01 holds a demo groove, A16 a channel test
  (every channel once per bar on its own step: the first eight on the odd
  steps 1, 3 ... 15, RAVE, SCI-FI and SPACE on steps 2, 4 and 6); the others
  start empty.
- **A track per channel**, up to **128 steps** long. Tracks loop on their own
  length, so a 3-step perc against a 16-step kick drifts (polymeters), and
  each track has a **speed**: 1/8x, 1/4x, 1/2x, 3/4x, 1x, 3/2x or 2x.
- **Every step** has a note, a velocity, a length, a **probability**, **micro
  timing** (up to half a step early or late), up to seven **retrigs** (1/32 to
  1/128 apart), an **accent** and a **slide** (the note is held into the next
  one).
- **Parameter locks:** up to four sound settings (any of the channel's 20) for
  one step only. The next step plays with the channel's own settings again.
- **Swing** per pattern (50-75%), and **Euclidean rhythms**: spread any number
  of hits as evenly as possible over a number of steps, and rotate them.
- **Changing pattern** (with the Pattern parameter, the panel, or MIDI program
  changes 1-16) waits for the end of the bar, so the music never stumbles.
  With the transport stopped it changes straight away.
- Everything is **sample-accurate** and plays the same whatever your DAW's
  buffer size; a step with 50% probability makes the same choice every time
  the song plays.

### Editing the steps with the mouse

| Gesture | What it does |
| --- | --- |
| **Click** an empty step | Sets it (with the track's last note) |
| **Drag** from an empty step | Sets every step you pass over |
| **Click** a set step | Clears it |
| **Drag** a set step | Moves it, with its note, velocity, locks and all (a dashed frame shows where it lands) |
| **Right-click**, or **right-drag** | Clears the step, or every step you pass over |
| **Shift-click** | Edits the step in **STEP** |
| **Alt-click** (Option on a Mac) | The step's menu (edit it, give it a computer key) |
| The **mouse wheel** or a trackpad swipe over the steps | Turns the pages (1-8) |
| **SHIFT <** and **>** | Moves the whole track one step earlier or later; the step that falls off one end comes back at the other |
| **ALL TRACKS** | Shows every channel's steps as rows, one under the other, in place of the SOUND / STEP / TRACK page; click again for one channel |

In **ALL TRACKS** each row is a channel in its colour, with its name and its
light on the left (dimmed when muted), the notes on the steps of pitched
channels and the playhead running down every row. All the gestures work on
every row; the row you work on becomes the selected channel, and a click on
a name selects that channel. The page buttons, the wheel and SHIFT work as
in the single view.

<p align="center"><img src="../assets/rhythmic-acid-all-tracks.png" width="100%" alt="Rhythmic Acid's sequencer in ALL TRACKS: twelve rows, one per channel, each with its name and colour on the left and its sixteen steps, the acid lines' notes written on their steps and the playhead's column outlined in green"></p>

## The acid box

**ACID BOX** in the header opens the acid line the way the classic bassline
boxes write it, on a silver plate of its own. It edits the acid channel's
track in the pattern you edit (the same steps the sequencer shows), so what
you write here plays in the groove, in time with the DAW or the own clock.

<p align="center"><img src="../assets/rhythmic-acid-acid-box.png" width="100%" alt="Rhythmic Acid's ACID BOX: a silver plate with the ACID 1 and ACID 2 tabs, RUN/STOP and solo, eight knobs (tuning, cutoff, resonance, envelope, decay, accent, growl, volume), saw and square, the pattern, sixteen steps with their note, UP, DOWN, ACCENT, SLIDE and NOTE/TIE/REST, a keyboard with WRITE and TRANSPOSE, the acid line generator and the chain"></p>

- **The steps.** Each of the 16 steps (pages for longer tracks) shows its
  **NOTE**, **UP** and **DOWN** (an octave above or below C1-C2), **ACCENT**,
  **SLIDE** and its **GATE**: *NOTE* (a new note, half a step long), *TIE*
  (the note before goes on through it, without starting again) or *REST*.
  Click a step to choose it, drag its note up or down (or turn the wheel),
  click UP, DOWN, ACCENT and SLIDE, and click GATE to go NOTE, TIE, REST.
  A right-click makes a rest.
- **The keyboard.** *WRITE*: a key gives the chosen step its note (keeping
  its accent and slide) and moves to the next step, so you play a line in
  step by step; you hear each note. *TRANSPOSE*: a key moves the whole line
  from the next bar (C plays it as written; OCTAVE for more). **KEY
  TRANSPOSE** does the same with notes played on the channel (the PLAY strip,
  the computer keyboard, MIDI; C3 = as written) instead of playing them.
- **The sound.** TUNING, CUTOFF, RESO, ENV MOD, DECAY, ACCENT, GROWL (drive
  into the filter) and VOLUME, and SAW or SQUARE: the channel's own knobs.
- **RUN / STOP**, in time: STOP stops the line from the next pattern change
  while the rest plays on; RUN brings it back from the next change (and
  starts the own clock if nothing keeps time). **S** solos it.
- **ACID LINE GENERATOR.** GENERATE writes a new line as long as the track,
  in the SCALE LOCK's scale and root: **DENSITY** (how many steps play; the
  rest tie or rest), **SLIDES**, **ACCENTS**, **OCTAVES**. UNDO takes it back.
- **CHAIN.** Up to eight patterns (click a slot; a right-click ends the chain
  there). With **CHAIN ON** the acid line plays their tracks in turn, each to
  its next pattern change, then round again, while the other channels play
  on. The chain and the generator's settings are saved with the project.
- With two acid lines (ACID 1, ACID 2), the tabs choose which one the box
  shows. Without one, the box offers to put an acid on a free channel.

## The machines

Every channel plays one of these machines (its instrument). They are
original designs; the classic machines are only a guide to the kind of
sound. **Color** and **Shape** do something different on each:

| Instrument | Machine | Color | Shape |
| --- | --- | --- | --- |
| KICK | Four models (the **Model** knob): **Classic** (a sine whose pitch falls fast, with a click on top), **Rumble** (the kick and the dark low roar of underground techno behind it: the kick in a small dark room, filtered down to the lows and ducked under every new kick), **Hard** (the kick and its rumble driven into distortion, for industrial and hard techno), **Boom** (a long, nearly pure sub that falls a little in pitch, the 808 kind) | **Click** | **Punch** (how far the pitch falls) |
| SNARE | Two tuned heads and a burst of filtered noise | **Noise** (heads or noise) | **Snap** (how long the noise lasts) |
| HATS | Six detuned square waves and noise through a band-pass; a new hit cuts the last | **Tone** | **Open** (closed to open) |
| PERC | Two-operator FM: toms, bells, wood | **Ratio** of the modulator | **FM** amount |
| ACID | Saw or square into a resonant ladder filter (run at twice the sample rate), swept by an envelope; slides glide without starting the envelope again; accents open the filter further and build up over a run of accents | **Wave** (saw to square) | **Growl** (drive into the filter) |
| BASS | A mono synth that glides on slides, in four models: **Saw** (a saw, a second detuned saw and a square sub an octave down), **Sub** (a pure sine: the bass you feel on a big system more than you hear on laptop speakers), **Grit** (a saw and a square driven hard, the dark techno / EBM bass, with a clean sine under the dirt), **Reese** (three detuned saws beating against each other, with a clean sine under them) | **Sub**: the sub an octave down (Saw), the sine from the note to the octave below (Sub), the clean sine under Grit and Reese. The sines never go below 34 Hz, the lowest a big system plays with force: lower, they stay on the note | **Detune** (towards a reese; Grit: spreads its two waves; Reese: how far its saws beat); on **Sub** it warms the sine with a little overdrive so it also reads on small speakers |
| PAD | Eight voices of two detuned oscillators, saw or slowly moving pulse, with a stereo chorus | **Pulse** | **Spread** |
| SAMPLER | Plays its sample, or a slice of it (see [The sampler](#the-sampler)) | **Start** (a later start point in the slice) | **Lo-Fi** (fewer samples and bits, down to 2 kHz and 4 bits) |
| RAVE | Four models (the **Model** knob): **Hoover** (seven detuned saws and a sub an octave down that dive into the note, with vibrato), **Stab** (a decaying chord of saws), **Piano** (a bright house piano that decays), **Organ** (drawbars, percussion and key click) | **Bright** (spread of the hoover's saws, brightness of the others) | **Chord**: chord memory for Stab, Piano and Organ (single note, octave, minor, minor 7, major 7, sus); how far the Hoover dives |
| SPACE | Four models: **Brass** (two saws and a pulse through a filter that swells open with every note, like the big late-seventies polysynths), **Strings** (saws at the note and an octave up, as string machines divided them), **Choir** (saws through three vowel formants), **Vocoder** (the notes you hold, shaped band by band by the sidechain input: sing or play into it) | **Bright**: the brass's swell, the strings' upper octave, the choir's vowel (ooh to aah), the vocoder's sibilance | **Ensemble**: a three-voice chorus over all of them |
| SCI-FI | Four models: **Ring** (a ring modulator of the note and a second oscillator), **S&H** (a pulse whose pitch jumps at random, in time), **Laser** (a sine and noise falling from three octaves above), **Metal** (inharmonic FM with a long, darkening ring) | **Ratio**: the second oscillator's ratio (Ring, Metal), the range of the jumps (S&H), the noise (Laser) | **Motion**: a sweep of the ring's second oscillator, how often S&H jumps (1/32 to 1/4 note), how long the laser falls, how hard Metal's FM hits |

Every RAVE model is polyphonic (up to eight voices) except the hoover, which
plays one voice per key. **Tune** shifts a channel by up to two octaves; the steps' notes play the
drums at other pitches too (a kick on C1 is its normal pitch). **Decay**
lengthens or shortens the sound, **Attack** fades it in, **Accent** sets how
much an accented step adds and **Glide** how long a slide takes.

## Instruments on the channels

The channels start as KICK ... SPACE, with channel 12 empty (**+ ADD**).
Any channel can play any instrument, and several channels the same one: a
second acid line next to the first, two kicks, three pads.

- **Change a channel's instrument** with the small arrow on its tile (or
  right-click the tile) and choose one from the menu. Click an empty tile
  (**+ ADD**) to give it one. **Empty this channel** takes the instrument
  away (the channel goes quiet; its track stays).
- A new instrument starts with **its own sound** (or the sound of the style
  you chose last); the channel's level, pan, output and track stay as they
  were. The change is heard at once, and the old instrument stops where it
  was.
- Two of the same are numbered on the panel: **ACID 1**, **ACID 2**. Each
  has its own track, sound, sends and output.
- **STYLE** writes for the instruments you have: a second acid gets a line
  of its own, an empty channel nothing.
- The **key zones** (MIDI channel 1) play the first channel with the zone's
  instrument; funny mode's hits go to the first PERC, its echo to the first
  ACID. **MIDI channels 2-12** always play that channel, whatever it holds.
- The instrument is a parameter (*Instrument*), saved with the project. In
  the DAW, a channel's parameters keep the names of the instrument it
  started with (the host cannot rename them); the panel shows the right
  ones.

<p align="center"><img src="../assets/rhythmic-acid-instruments.png" width="100%" alt="Rhythmic Acid's panel with a second acid on channel 12: the tiles read ACID 1 and ACID 2, and the sequencer shows ACID 2's own line"></p>

## The channel strip

After the machine, every channel has:

- a **filter**: low-pass 24 or 12 dB, band-pass or high-pass, with
  **Cutoff** and **Resonance**, and a filter envelope (**Env Mod**) that
  opens it on every note (the acid line uses its own ladder filter instead),
- **Drive**,
- two **LFOs**, locked to the tempo (1/32 note to 16 bars): LFO 1 a smooth
  sine, LFO 2 a random step on every cycle. Each goes to the pitch, the
  cutoff, the level, the pan or the colour, as deep as **LFO Depth** says,
- **Level** and **Pan**,
- an **insert effect** (**Insert**: Chorus, Phaser, Distortion, Bitcrusher
  or Freeze, with **Insert Mix**), after the drive and before the fader.
  Freeze holds the channel's sound as a drone of grains, caught again 80 ms
  into every note; when the music stops (and no key is held on the channel)
  it fades out at once, so nothing is left hanging,
- **Delay** and **Reverb** sends and **Duck** (see [The mix](#the-mix)).

Sound settings are read every 32 samples, counted from the start of the
song, so a pattern renders the same at any buffer size.

## The sampler

The SAMPLER channel plays one sample, up to 30 seconds long. It starts with
a one-bar breakbeat that Rhythmic Acid makes with its own drum machines, cut
into 16 slices.

- **Slices.** The sample is cut into 1-32 equal slices. Note C3 plays the
  first slice, C#3 the second and so on (the steps show **S1**, **S2** ...).
  With one slice, the note is the pitch: C3 plays the sample as it is, C4 an
  octave up. **SLICES TO STEPS** lays the slices out on the sampler's track,
  in order and evenly spaced, so the sample plays as it was before you start
  moving slices around.
- **Pitch and length.** **Tune** transposes. **Decay** sets how much of the
  slice plays: x1 is the whole slice, x0.5 half of it, x2 plays on into the
  next one. Notes are one-shots: a new note cuts the last one with a 3 ms fade.
- **Start** begins later in the slice, **Attack** fades it in, **Lo-Fi**
  crushes it, and the channel strip (filter, drive, LFOs) works as on every
  channel. All of them can be locked on a step.
- **REVERSE** plays every slice backwards.
- **FIT** stretches the whole sample to 1, 2, 4 or 8 bars at the current
  tempo without changing its pitch, so a loop follows the song. The stretch
  is made of short overlapping grains that are lined up with each other; it
  suits drum loops and textures better than long held notes.
- **LOAD** opens WAV, AIFF, FLAC, Ogg (and MP3 where your system reads it); you
  can also drop a file on the panel. Samples keep their own sample rate.
- **REC IN** records the sidechain input, **RESAMPLE** records Rhythmic
  Acid's own main mix (for example a pattern you want to slice up). Choose
  the length first (**REC: 1 BAR** ... **REC: 8 BARS**, or **REC: FREE** to
  stop it yourself). While the clock runs, recording starts on the next bar,
  so the recording is exactly in time; without a clock it starts at once.
  Press the button again to stop, or to cancel while it waits for the bar.
  The recording becomes the new sample.

## The mix

Every channel on the main mix can send to two effects, made from the
collection's own pedals and run 100 % wet:

- **Delay:** *Digital*, *Analog*, *Ping-Pong* (repeats bounce left and right)
  or *Tape* (a tape echo with wow and flutter). The time follows the tempo:
  1/2 to 1/16, dotted and triplet. **Feedback** and **Tone**.
- **Reverb:** *Room*, *Hall*, *Plate*, *Spring* or *Shimmer* (a tail that
  rises an octave). **Decay** and **Tone**.

A channel's **Delay** and **Reverb** knobs (in SOUND > FX) set how much it sends.
They start at a little delay on the acid line and the perc, and reverb on the
pad and the snare. A channel on its **own output** is dry: it sends nothing,
so you can add your DAW's effects to it instead.

- **Duck** is sidechain ducking from the kick: every kick pushes the channel
  down, and it comes back within **Release** (the classic pump). It starts on
  for the bass and the pad. Nothing is analysed: the kick's notes drive it, so
  it is exact and costs nothing.
- **Solo** (**S** on each channel) leaves only the soloed channels playing,
  and sends MIDI out only for them.
- **Compressor:** one knob of glue for the main mix (0 = off).
- **Limiter:** keeps the main mix under -0.2 dBFS (on by default; it adds no
  latency and does nothing until the mix gets that loud).
- **Tight Low** (**TIGHT LOW** on the mixer's master, on by default) tidies
  the main mix's lows for a big sound system: it cuts what is below 28 Hz
  (rumble the speakers can't play but still have to push) and makes
  everything below 110 Hz mono, so the bass hits the middle of the room in
  one piece. The stereo above stays as it was, and the channels' own
  outputs are left alone.
- **Input:** the sidechain input as a channel of its own: **Level** and
  **Pan** put it into the main mix (off by default, so nothing is doubled),
  **Delay** and **Reverb** send it to the effects even with its level at zero
  (play your guitar through Rhythmic Acid's reverb only), and **Duck** lets the
  kick push it down too.

The effects rest when nothing has reached them for a second, and they wake
on the very sample that reaches them, so they cost nothing while unused and
render the same at any buffer size.

<p align="center"><img src="../assets/rhythmic-acid-mix.png" width="100%" alt="Rhythmic Acid with the pad selected (its Delay, Reverb, Duck and insert knobs in SOUND > FX) and the MIX strip: ping-pong delay at a dotted eighth, hall reverb, duck release, compressor, limiter and the input channel"></p>

## The mixer page

**MIXER** (top left, next to the name) shows the whole mix at once, like a
DAW's mixer: a strip for each of the 12 channels, then the input and the
master. **MIXER** again, **CLOSE** or **Esc** goes back to the panel.

- **Each channel:** its name and colour (and its insert, if one is on),
  **Delay**, **Reverb** and **Duck**, **Pan**, the **fader** with a meter
  beside it, **M** (mute), **S** (solo) and **OWN OUT** (its own output in
  the DAW). The meter reads the channel after its fader, on the fader's own
  scale (-12 dB in the middle); a line holds the last peak for a moment, and
  the light on top turns pink when the channel reaches full scale.
- **INPUT:** the sidechain as a channel (its Delay, Reverb, Duck, Pan and
  Level), with its meter.
- **MASTER:** the compressor (**COMP**), the **LIMITER**, the duck's
  release (**DUCK REL**), **TIGHT LOW** and the master fader, with the meter
  of the main output (after the looper and the limiter).
- These are the same settings as in SOUND > FX and the MIX strip, so
  everything moves together and can be automated. Double-click a knob or
  fader to reset it, right-click it for MIDI learn or a computer key. Click
  a channel's name to select it; an empty channel's strip reads **+ ADD**.

<p align="center"><img src="../assets/rhythmic-acid-mixer.png" width="100%" alt="Rhythmic Acid's MIXER page: twelve channel strips (KICK ... SPACE and a second acid) with delay, reverb, duck and pan knobs, faders with meters, mute, solo and own-output buttons, then INPUT and MASTER with the compressor and the limiter"></p>

## Session and arrangement

**SESSION** and **ARRANGE** (next to MIXER) let every channel play a
different pattern, like the Session and Arrangement views of a DAW. A
pattern's track on a channel is a **clip**: A05 on the ACID channel is
A05's acid line.

**The session grid** has a column for each channel and a row for each
pattern (A01-A16). Each cell shows its clip's steps; an empty cell is a
dot.

- **Click a clip** to play it on its channel. It starts on the next pattern
  change (with the change length, so in time with everything else), from
  its first step, also when it was already playing. The channel's other
  clips stop; the other channels go on with what they play.
- **Click an empty cell**, or the channel's **STOP**, to stop the channel at
  the next change; **STOP ALL** stops every channel.
- **A row's button** (right) plays the whole row: it chooses that pattern,
  and every channel follows the pattern again. Clicking a pattern in the
  panel (or its key) does the same, so it always brings every channel back.
  While every channel is stopped the screen says **ALL STOPPED**.
- The playing clip is lit, with a triangle and how far its track has got;
  a clip waiting for its turn blinks. Right-click a clip to play, stop or
  clear it. Clips are edited as usual, in the panel, by choosing their
  pattern.
- What the grid plays is not saved: a project opens with every channel
  following its pattern.

<p align="center"><img src="../assets/rhythmic-acid-session.png" width="100%" alt="Rhythmic Acid's SESSION page: a grid of clips with a column per channel and a row per pattern; row A02 plays, a RAVE clip from A03 and an ACID 2 clip from A01 play on their channels, the PAD is stopped; row buttons on the right and STOP buttons below"></p>

**The arrangement** lays the clips out along the bars, a row per channel.

- Choose a pattern as the **BRUSH**, then **drag** along a channel's row to
  paint it into those bars; **right-drag** erases. **Shift-click** a clip to
  take its pattern as the brush. Click a channel's name to select it.
- A run of bars with the same pattern is **one clip**: its track plays from
  its own start at the run's first bar (a two-bar line placed on bar 5
  starts on bar 5).
- **Click a bar number** to play from that bar: the gold marker moves
  there, and while it plays the arrangement jumps there on the next bar
  line. **Right-click** a bar number to end the arrangement there (the pink
  line); **BARS -** and **+** do the same a bar at a time (painting past the
  end makes it longer). It plays from the marker to the end, then from the
  marker again, so the marker and the end make a loop. **<** and **>** show
  the other bars (up to 128). **FROM SONG** lays out the SONG strip's song
  (every channel plays each entry's pattern); **CLEAR** empties it.
- **ARRANGEMENT MODE** plays it: it starts at the marker on the bar the
  clock starts in (wherever the DAW's playhead is), goes on bar by bar and
  every channel plays what the arrangement has in that bar, changing on
  the bar line. Changing its length does not move where it is. It goes
  before song mode, the session grid and the Pattern parameter. A white
  line shows where it plays, and the screen shows **ARRANGE**. With nothing arranged
  yet it changes nothing (the screen says **ARRANGE EMPTY**): the channels
  play the pattern as usual.
- The arrangement is saved with the project, and Arrangement Mode is a
  parameter that can be automated.

<p align="center"><img src="../assets/rhythmic-acid-arrange.png" width="100%" alt="Rhythmic Acid's ARRANGE page: a row per channel along 32 bars with clips from A02, A03 and A01 painted in, the end of the arrangement at bar 12, ARRANGEMENT MODE on and the playhead in bar 6"></p>

## The working panel

From the top: the transport, the screen and the patterns; the channels; the
sequencer of the selected channel; one page about that channel; and the
strip for playing. Only one page and one strip show at a time.

| Part | What it does |
| --- | --- |
| **Transport** | **PLAY** runs the own clock (the standalone app, or with the DAW stopped), **REC** records what you play into the playing pattern (with nothing running, it starts the clock too), **LOOP** records a loop, plays it, stops it (it shows what a click does next: *STOP LOOP*, *PLAY LOOP*; see [Looping](#looping)). By the title: who keeps time (*HOST PLAYS*, *OWN CLOCK*, *MIDI CLOCK*, *STOPPED*). Below: the **LED screen** (see [The LED screen](#the-led-screen)). |
| **Screen** | Everything at a glance: the playing pattern (and the next one), the tempo (drag it up or down to change the own clock's tempo, shift for fine steps, or double-click it to type it; in a DAW the DAW's tempo is used, so change it there), bar and beat; a bar for each channel that jumps when it plays (hollow: muted); what runs (PLAY, REC, the loop, a repeat, FILL, the song, funny mode); how early or late your last notes were, in ms; the sidechain input's level and whether the keys reach the panel; the loop's progress. What you just did (REC ON, UNDO ...) shows on it for a moment. |
| **Patterns** | 16 buttons: the playing one is lit, the next one blinks until the bar ends, the one you edit has a white frame. |
| **Channels** | Twelve tiles, named by their instrument: a light when the channel plays, solo (**S**) and mute (**M**); *OWN* when it plays on its own output. Click a channel to edit it (or press **1-9**, **0**); its arrow (or a right-click) changes its instrument, **+ ADD** puts one on an empty channel. |
| **Sequencer** | 16 steps and pages 1-8 for longer tracks (the wheel turns them). Click or drag to set steps, drag a set step to move it, right-click or right-drag to clear, shift-click to edit one in **STEP** (see [Editing the steps with the mouse](#editing-the-steps-with-the-mouse)). **ALL TRACKS** shows every channel's steps as rows, **SHIFT < >** moves the track a step earlier or later, **RANDOM** writes a new line or rhythm, **CLEAR** empties the track. Notes show on the steps of pitched channels; a pink dot means parameter locks, a white bar an accent, `~` a slide. |
| **SOUND** | The selected channel's sound in four pages of knobs: **SYNTH** (tune, decay, attack, its two own settings, accent, glide, the model), **FILTER** (cutoff, resonance, type, envelope, drive, level, pan), **LFO** (two LFOs) and **FX** (delay and reverb sends, duck, the insert effect, and **OWN OUTPUT**). Double-click a knob to reset it. |
| **STEP** | The selected step: trig, accent, slide, condition, note, velocity, length, probability, micro timing, retrigs and their rate, and four **PARAMETER LOCKS** (choose a setting, then its value for this step). |
| **TRACK** | The track's **LENGTH**, **SPEED** and the pattern's **SWING**, **EVERY TRACK** **16**, **32** or **64** (every channel's track at that length at once; new steps repeat what is there, and the pattern then changes every 2 or 4 bars), and **EUCLID** (pulses, steps, rotation). |
| **Strip** | **PLAY** (the instrument's own play surface, recording, timing help), **LOOP** (the looper, repeats), **PERFORM** (pad, stutter, tape stop, fill, scenes), **SONG**, **SAMPLER**, **MIX**, **FUNNY** and **EXT** (outside gear and the host checks). |
| **Header** | The Eye of Ra and the name (the Eye is also printed faintly all over the case). **MIXER**, **SESSION** and **ARRANGE** (pages over the panel: see [The mixer page](#the-mixer-page) and [Session and arrangement](#session-and-arrangement)), **ACID BOX** (see [The acid box](#the-acid-box)), **AUDIO** (quality, the output, the sound card and the CPU: see [Audio](#audio-quality-output-sound-card)), **STYLE** (see [Styles](#styles)), **SAVE** and **OPEN** a project file, **KEY MAP** and **FULL MAP**. In the corners Ra's sun disk burns: its flames flicker softly, it flares on the kick and burns red while recording. |

## Audio: quality, output, sound card

**AUDIO** in the header opens a page over the panel:

<p align="center"><img src="../assets/rhythmic-acid-audio.png" width="100%" alt="Rhythmic Acid's AUDIO page: ECO, HIGH and ULTRA quality buttons with what each does, the output with the limiter, its ceiling buttons, a level meter with peak, headroom and limiting, and the master fader, the sound card panel, and the sample rate, buffer, latency and CPU"></p>

- **QUALITY** (saved with the project, also a host parameter): how much the
  sounds that distort are oversampled, so their overtones do not fold back
  into harsh, out-of-tune noise.

  | | Acid filter | DRIVE, hard kick, grit bass | For |
  | --- | --- | --- | --- |
  | **ECO** | 1x | 1x | an old laptop, many plugins |
  | **HIGH** (default) | 2x | 1x | the sound as it always was |
  | **ULTRA** | 4x (with the oscillator and drive) | 2x | the cleanest highs, about a third more CPU |

  The distortion insert is always 4x oversampled. Measured on a high, driven
  acid note, ULTRA leaves about 12 dB less aliasing than HIGH, and the
  driven channels about 15 dB less.
- **OUTPUT**: the **LIMITER** and its **CEILING** (-0.2, -0.5, -1 or -2
  dBFS; -1 dB is safer for streaming and MP3), a meter with the peak, the
  **HEADROOM** left (how far the loudest moment stays under 0 dB) and how
  much the limiter is **LIMITING**, and the **MASTER** fader. When the
  limiter pushes more than 1 dB, the page says to lower MASTER for a cleaner,
  more open sound.
- **SOUND CARD**: in the standalone app, the audio device, its sample rate
  and buffer size, the input and output channels, the MIDI inputs and output,
  and **MUTE INPUT** (keep it on unless you listen on headphones: a
  microphone by the speakers howls). In a DAW the DAW chooses these (Ableton
  Live: *Settings > Audio*), and the page says where.
- **NOW**: the sample rate, the buffer (in samples and ms), the latency, the
  CPU the groovebox takes (the share of each buffer's time, and its peak) and
  where it runs. Crackles: raise the buffer to 256 or 512, or choose ECO. For
  playing live, 128 samples at 48 kHz (under 3 ms) feels instant.

The engine works in 32-bit floating point at the sample rate of the sound
card or the DAW (44.1-192 kHz are tested), and adds no latency of its own.

## The LED screen

<p align="center"><img src="../assets/rhythmic-acid-screen.png" width="100%" alt="Rhythmic Acid's LED screen: three geometric smiling faces with rainbow outlines, a spiralling kaleidoscope, a rainbow wave with a ring bursting out, two sun disks around the Eye of Ra, and the chequered tunnel twice, all with soft colour trails"></p>

Under the transport buttons sits a small matrix of colour LEDs (72 by 18
dots) that draws the sound of the main output, after everything. It moves
with the music in several ways at once:

- **Every beat** the picture breathes (in time with the clock, also where
  the kick rests), and **every bar** its colours jump and the scenes change
  their shapes (the kaleidoscope's mirrors, the tunnel's arms) and turn the
  other way.
- **Hits:** the kick, the snare and the hats from the channels, and the hits
  it hears in the sound itself (so a loop, a break or your guitar moves it
  too): rings burst out, the picture zooms, its colours split for a moment,
  sparkles come with the hats.
- **Level and bass:** louder music turns everything faster and makes its
  trails longer; the bass opens the faces' smiles, widens the Eye's pupil
  and grows the suns.
- **Trails:** every frame leaves a fading copy of itself that drifts
  outwards, turns slowly and changes colour, the classic psychedelic smear.
- **Bursts:** when the music suddenly rises above where it has been (a drop),
  the screen bursts with light and rings (at most every four seconds, and
  never a hard strobe).

| Scene | What it shows |
| --- | --- |
| **FACES** | Three geometric heads (a circle, a square and a hexagon) with rainbow outlines. They squash and bounce one after the other on every kick, shake on the hats, blink, wink on the snare and smile wider with the bass; when it gets loud their eyes start to spin. |
| **KALEIDOSCOPE** | A mirrored pattern (5, 6, 8 or 12 mirrors, a new number every bar) that twists into a spiral, turns faster when it gets loud and zooms in on the beat. |
| **WAVES** | The wave of the sound itself in rainbow colours, with its mirror image, over a plasma that moves with the mids; rings burst out on the kick and the snare. |
| **SUN** | Two sun disks whose rays spin faster and grow with the level, and between them the Eye of Ra: its colours melt, its pupil wanders, widens with the bass and swirls when it gets loud. |
| **TUNNEL** | A chequered spiral tunnel you fly into: faster when it gets loud, a jump forward on every kick, new arms every bar, a glow in the middle on the beat. |

**Click** the screen for the next mode, **right-click** for the list:
**AUTO** (the default: the scene changes every eight bars while the music
runs, every 16 seconds while it rests), one of the five scenes, or **OFF**.
With nothing playing it glows softly; while you record, its edges pulse
red. The mode is saved with the project. It measures the main output on
the audio thread with a few filters (lows below 150 Hz, highs above
2.5 kHz) and draws 30 frames a second, so it costs next to nothing.

## Playing live

The **PLAY** strip plays the **selected channel** (click a channel to choose
it), and its left part changes with the channel's instrument, so each is
played the way it should be:

<p align="center"><img src="../assets/rhythmic-acid-play-surfaces.png" width="100%" alt="The PLAY strip for each instrument: the acid line's octave of keys with ACCENT, SLIDE, DOWN, UP, SAW and SQUARE; the bass's octave with SLIDE and its four models; drum pads (the kit and the selected drum tuned); sixteen slice pads; RAVE's chord pads on the scale's degrees with the chord types and the model; SCI-FI's ribbon with its models; the pad's two octaves with HOLD; SPACE's two octaves with its models"></p>

| Instrument | What you play it with |
| --- | --- |
| **ACID** | One octave of keys, the way the classic bassline boxes are played: **ACCENT** (the notes you play are accented: the filter opens further and the accents build up), **SLIDE** (a note stays until the next one starts, so they glide: tap the keys one after another), **DOWN** and **UP** (an octave), **SAW** and **SQUARE** (the waveform). Recording keeps the accents. |
| **BASS** | One octave with **SLIDE**, **DOWN**, **UP**, and its models **SAW**, **SUB**, **GRIT**, **REESE** one click away. |
| **KICK, SNARE, HATS, PERC** | Pads. The top row is the kit: kick, snare, hats, perc and the sampler's first four slices, whichever drum you have selected. The bottom row is the selected drum tuned (-12, -7, -5, -2, its own pitch, +3, +5, +7 semitones): tuned kicks, toms from the perc. |
| **SAMPLER** | A pad for each slice (up to 16; the ones past the sample's slices are dark). |
| **RAVE** | Chord pads on the eight degrees of the scale lock's scale (A minor by default: A, B, C ... A), the chord types (**ONE**, **OCTAVE**, **MINOR**, **MIN 7**, **MAJ 7**, **SUS**) and the model (click it for the next one). |
| **SCI-FI** | A **ribbon** over two octaves: press and slide along it; and its four models. |
| **PAD** | Two octaves of keys with **HOLD** (a key stays on until you press it again) and **RELEASE** (everything off). |
| **SPACE** | Two octaves of keys and its four models. |

Lower on a key or pad plays louder. The keys start in each instrument's own
range: the bass from C1, the acid line from C2, the others from C3; drums
start at their own pitch, the sampler at its first slice. **OCT -** and
**OCT +** (or DOWN and UP) move them by octaves; the computer keyboard plays
the same notes.

**Scale lock** snaps what you play on the acid line, the bass and the pad to
a scale: choose the root and one of 12 scales (Major, Minor, Dorian,
Phrygian, Lydian, Mixolydian, Harmonic Minor, both pentatonics, Blues,
Phrygian Dominant). It starts on A Minor, switched off.

**Live recording.** Press **REC** (or **Return**) and play: every note is
written into the playing pattern on its channel's track, with its velocity
and how long you held it, and the pattern goes on looping, so you can add a
part on every round. With nothing keeping time, REC also starts the own
clock: one key, and you are recording into a loop. **UNDO** (or **R**) takes
back everything since you pressed REC, and pressed again puts it back.
**Quantize** says how far notes move onto the grid (100 %: exactly; 0 %: as
played, kept as micro timing).

**Sync mode** is built into recording: Rhythmic Acid learns how early or late
you tend to play (your habit, plus your system's latency) and takes that off
before it places a note, so you land where you meant to. The PLAY strip
shows what it has learned (for example *you play 18 ms late, from 12 notes*).
Swing is taken into account: a note on the swung place of an off-beat is on
time.

**The timing help** works while you play along, recording or not: a note you
play a little before its step (up to 30 ms, set with the slider next to
**TIMING HELP**) waits for the step and sounds right on it; a note on time or
late plays at once. It is recorded where you played it, so sync mode still
learns your timing. The screen shows how early or late every note was, and
the average (*TIMING 12 ms early, AVG 8 ms early*). Switch it off for notes
exactly as played.

### The key map

The computer keyboard plays as before (Live's layout: **A S D F ...** white
keys, **W E T Y ...** black keys), but now on the selected channel. **Z X C V
B** play the kick, snare, hats, perc and sampler, **1-9** and **0** select
the first ten channels,
**Space** starts the own clock, **Return** switches recording, **R** undoes
it, **N** and **M** change the octave. **Q** works like the transport's
**LOOP** (record, play, stop), and the
keys after **M** repeat while held: **Ö** the last beat, **Ç** the last half
bar, **.** the last bar (on a US keyboard **,** and **.** / **/**).

- Hold **Tab** (or click **KEY MAP**) to see every key on the control it
  plays, and every MIDI controller (in blue) on the knob it moves.
- **FULL MAP** opens the whole keyboard (Turkish Q layout). Click a key to
  change what it does: a note, a pad, selecting a channel, play, record,
  undo, an octave, the loop switch or a repeat. **RESET** brings back the default. The key map is saved with the
  project. (On a US keyboard, **;** and **'** play the notes of Ş and İ.)

<p align="center"><img src="../assets/rhythmic-acid-keys.png" width="100%" alt="Rhythmic Acid with the key map shown on top of the panel: keycaps on the keyboard, the channels and the transport buttons, and the PLAY strip with the keyboard, octave, record, quantize and scale lock"></p>

<p align="center"><img src="../assets/rhythmic-acid-keymap.png" width="100%" alt="The full key map page: a Turkish Q keyboard with each key coloured by what it does, the MIDI note zones and the learned MIDI controllers"></p>

## MIDI learn and projects

- **MIDI learn:** right-click any knob, button or menu on the panel and
  choose *MIDI learn*, then move a control on your MIDI controller. From then
  on it moves that setting. Right-click again to forget it; **Esc** cancels
  learning. Mappings are saved with the project, and the key map shows them.
- **Key learn:** the same menu has *Assign a computer key*: press a key and
  it moves that control. A switch toggles, **STUTTER**, **TAPE STOP** and
  **FILL** are held while the key is down, a menu steps to its next choice,
  and a knob goes to the top while the key is down and comes back when you
  let go (an FX throw, a filter sweep, the crossfader). Right-click a
  pattern button to give it a key, or alt-click (Option-click) a step to
  set or clear it with a key (on the page shown, of the channel selected). The screen asks for the
  key; **Esc** cancels. The keys are part of the key map and the project.
- **Projects:** **SAVE** writes everything (patterns, sounds, mix, the
  sample, the key map, MIDI mappings) into one `.rhythmicacid` file, and
  **OPEN** loads one, so a groove moves between DAWs and the standalone app.
- **Window size:** drag the bottom-right corner; the panel scales and keeps
  its shape. The first time, it opens as large as fits your screen.

## Funny mode and the tempo lock

Send your instrument (a guitar, a synth, a voice) to Rhythmic Acid's
**sidechain input** and open the **FUNNY** strip. Rhythmic Acid listens all
the time and shows what it hears: how loud you play, the note (and its
frequency), the key your notes add up to, the tempo of your playing, and
which pitch classes it has heard lately. It also hears **chords**: from
the whole spectrum, so a strummed chord counts, matched against major and
minor triads.

Switch on **FUNNY MODE** and it reacts. Everything it does stays **in
time** (it waits for the next sixteenth, beat or bar, so the time it takes
to listen never shows) and **in key**:

| Reaction | What it does |
| --- | --- |
| **Key follow** | The pitched instruments (acid, bass, pad, rave, sci-fi, space) move to the key you play, from the next bar, and keep their own mode. Your patterns are taken to be in the scale lock's key and scale (A minor by default): play in E minor and they move down to E minor; play in a major key and a minor pattern moves to that key's relative minor (C major: it stays in A minor; D major: B minor), so every note fits. Notes outside the key you play (a Phrygian or chromatic note) move to the nearest note in it. |
| **Chords** | The bass and the pad play the chord you play, from the next beat: their notes move with the chord's root (from the scale lock's root) and into the chord's three notes. Strum D major over an A bass line and the bass plays D, the pad the chord's notes. The last chord stays when you stop. |
| **Build** | The song builds up and breaks down with how hard you play. At every bar line it compares the last bar (how loud, how many notes) with how you usually play: harder takes it to the **peak** (after a bar of build-up with a fill at its end: RAVE and SCI-FI come in), softer to **calm** (only the hats, the pad and SPACE), steady (or not playing) to the **groove** (everything but RAVE and SCI-FI). Going down happens on the next bar line. |
| **Echo** | Play a phrase and stop for half a bar: the acid line answers it on the next bar, note for note on the sixteenths you played them, moved by octaves into its range (and into the key it hears). |
| **Hits** | Every note you start plays the perc on the next sixteenth (the knob sets how loud). |
| **Energy** | The harder you play, the further the acid line's, bass's and pad's filters open. |
| **Space** | While you play, the acid line, the bass and the pad step back to leave you room. |

The strip shows what each reaction does now: the key moved to, the chord
the bass and pad play, and the part BUILD is in with the energy of the
last bars against your usual. The reactions go by instrument, so they work
on whichever channels play them (with two pads, both follow the chords).

**Tempo lock** makes the own clock (the standalone app, or the plugin with
the DAW stopped) follow the tempo it hears, 70-180 BPM, and nudges it so
that its beats fall on your notes. A plugin cannot change the DAW's own
tempo: while the DAW plays, the DAW leads (in Ableton Live, its *Tempo
Follower* can follow an audio input instead).

The note and the echo need one note at a time; chords give a key and a
chord, but no single note.

<p align="center"><img src="../assets/rhythmic-acid-funny.png" width="100%" alt="Rhythmic Acid's FUNNY strip: funny mode, key follow, echo, chords, build and tempo lock buttons, hits, energy and space, what it hears (level, note, key, tempo, the pitch classes) and what each reaction does"></p>

## Performing

- **Trig conditions.** Every step has a condition (the menu at the top of
  the STEP panel): *Always*, *Fill*, *Not Fill*, *First* (only the first time
  round), *Not First*, or *A:B*: the A-th time of every B times round its
  track (1:2 plays every other time, 4:4 every fourth). A track's loops are
  counted from the pattern's start, so tracks of different lengths count
  their own.
- **FILL** (hold it) plays the *Fill* trigs and rests the *Not Fill* ones.
- **RANDOM** (in the sequencer) fills the selected channel's track: an acid
  line or a bass line in the scale lock's scale (with accents and slides),
  four on the floor with extra kicks, a snare with ghost notes, hats with open
  ones on the off-beats, perc, slices for the sampler, chords for the pad.
  Press it again for another one.
- **Song mode.** In the SONG strip, **ADD** puts the pattern you edit at the
  end of the song; click an entry to change how many times it repeats or to
  delete it. With **SONG MODE** on, the song chooses the pattern along the
  clock's timeline: in a DAW, the song follows the DAW's playhead, so you can
  jump around in the arrangement. After its end the song starts again. (For
  a different pattern on each channel, see
  [Session and arrangement](#session-and-arrangement); **FROM SONG** lays
  the song out there.)
- **Scenes and the crossfader** (PERFORM strip). **STORE A** keeps every
  channel's sound as it is now in scene A (1-8), **STORE B** in scene B. The
  **crossfader** then morphs between them, but only the settings that differ
  between the two scenes: everything else stays on its knob. Menus (filter
  type, LFO targets) switch half way.
- **Performance effects** on the main mix (channels on their own outputs are
  not touched): hold **STUTTER** to repeat the last 1/4, 1/8, 1/16 or 1/32
  note; hold **TAPE STOP** to slow everything down to a stop within a beat;
  drag the **XY pad** for a DJ filter (low-pass to the left, high-pass to the
  right, **RESO** sets its resonance) and an FX throw upwards (every channel
  sends more to the delay and the reverb); it springs back when you let go
  (hold Shift to leave it). **BUILD-UP** raises a high-pass and a noise riser.
  All of these are parameters, so your DAW can automate them and MIDI learn
  can put them on a controller.

<p align="center"><img src="../assets/rhythmic-acid-rave.png" width="100%" alt="Rhythmic Acid with the RAVE channel selected: its sound settings with Bright, Chord and the Model knob on Stab, and the PLAY keyboard"></p>

<p align="center"><img src="../assets/rhythmic-acid-space.png" width="100%" alt="Rhythmic Acid with the SPACE channel selected: Bright, Ensemble, the Model knob on Brass and the Insert knob on Chorus, and the MIX strip"></p>

<p align="center"><img src="../assets/rhythmic-acid-perform.png" width="100%" alt="Rhythmic Acid's PERFORM strip: the XY pad, stutter, tape stop and fill buttons, the stutter length, build-up, two scenes with STORE buttons, the crossfader and the filter resonance; the step panel shows the trig condition menu"></p>

## Outside gear

The **EXT** strip connects Rhythmic Acid to synths, drum machines and other
apps. In a DAW, the MIDI goes through the DAW's own MIDI routing (see
[Testing it in your DAW](#testing-it-in-your-daw)); the standalone app has
its own MIDI input and output settings.

- **MIDI OUT.** *Sequencer* sends a note for everything the sequencer plays,
  *Everything* also what you play live, on the keyboard or through MIDI, and
  what funny mode plays. Each channel uses its own MIDI channel (1 KICK ...
  11 SPACE), and every note ends exactly when its sound does, with the
  note it started with, even if you change the pitch in between. Switching
  it off sends *all notes off*, so nothing hangs.
- **OUTSIDE ONLY** (one button per channel) keeps a channel's notes going
  out but switches its own sound off: the channel then only plays your
  outside synth. Its pattern, locks and conditions work as before.
- **MIDI THRU** passes on what comes into the plugin, on the same samples.
- **CLOCK OUT** sends MIDI clock: *Start* (or *Song Position* and *Continue*
  when the DAW starts in the middle of a song), 24 ticks a beat on the
  samples they fall on, and *Stop*.
- **CLOCK IN** lets an outside MIDI clock lead: its tempo and its *Start*,
  *Stop*, *Continue* and *Song Position* run the sequencer, even when the
  DAW is stopped. The strip shows the tempo it hears, and the clock panel
  says *MIDI CLOCK* while it leads. If the clock stops coming for half a
  second, the DAW (or the own clock) leads again.
- **CV** puts one channel out as control voltage on the *Channel 12* output
  (channel 12 then plays on the main mix):
  pitch on the left side (0 V at C3, then 1 V per octave at the chosen scale:
  0.1 for interfaces that reach +-10 V, 0.2 for +-5 V, or 1/12 for one
  semitone per 0.01), the gate on the right (a drum channel gives a short
  trigger). This needs an audio interface whose outputs pass DC
  (DC-coupled); check your modular's level before you connect it.

**Ableton Link** is not in yet: the Link library is GPL licensed, so it
waits until the project's licence is decided.

<p align="center"><img src="../assets/rhythmic-acid-external.png" width="100%" alt="Rhythmic Acid's EXT strip: the MIDI OUT menu, MIDI THRU, CLOCK OUT and CLOCK IN buttons, the CV channel and scale menus, and an OUTSIDE ONLY button for each channel"></p>

## Looping

Three ways to loop, all in the **LOOP** strip and on keys:

- **Into the pattern:** **REC** (see [Playing live](#playing-live)): what you
  play becomes part of the pattern and loops with it.
- **The audio looper** records sound. **SOURCE** *Mix* loops Rhythmic Acid's
  own main mix (then mute the channels, change the pattern and play over it),
  *Input* loops the sidechain input (your guitar) into the mix. Press the
  transport's **LOOP** (or **Q**): with the clock running it starts on the
  next bar line and, with a **LENGTH** of 1, 2, 4 or 8 bars, closes by
  itself and plays; on *Free* (or with no clock) press again to close it.
  The next press stops it, and the one after plays it again; it never
  records over itself by accident. The **LOOP** strip's big loop switch
  works like a loop pedal instead: each press while it plays records
  another layer on top (overdub), two quick presses stop it, holding undoes
  the last layer (and clears it while stopped). **STOP**, **UNDO** and
  **CLEAR** do the same as buttons, **LEVEL** sets how loud the loop plays,
  and **TO SAMPLER** makes the loop the sampler's sample (the first 30 s),
  to slice it and play it from the sequencer. The loop is not saved with the
  project: send it to the sampler to keep it.

  The loop follows the music: it stops when the clock stops, and starts
  again from its beginning, on the bar line, when the clock starts. While
  a loop of the mix plays, the pattern rests (**REPLACES PATTERN**, on by
  default), so the groove is never heard twice; you can still play live
  over it, and the screen's loop sign reads **ONLY**. A loop that caught
  nothing but silence (recorded with the DAW stopped, say) never silences
  the pattern. Switch it off to play the pattern along with the loop (after
  choosing another pattern, say).
- **Repeat** (hold **REPEAT BEAT**, **REPEAT 1/2** or **REPEAT BAR**, or
  **Ö**, **Ç**, **.**): the last beat, half bar or bar of the main mix plays
  again, at the place in it the clock has reached, so it stays in time; let
  go and the groove carries on. It is the *Repeat* parameter, so the DAW can
  automate it.

<p align="center"><img src="../assets/rhythmic-acid-loop.png" width="100%" alt="Rhythmic Acid with a one-bar loop playing: the LOOP strip with the loop switch, stop, undo, clear, to sampler, source, length and level, the three repeat buttons, and the STEP page of the selected step"></p>

## Styles

**STYLE** (top right) gives every channel the sound of a genre, sets the
mix, the scale and the tempo, and can write a starter pattern. The menu
starts with the dark, hard and fast ones, then the hard classics; the
lighter styles are under **OTHER STYLES** at the bottom.

| Style | Tempo | What you get |
| --- | --- | --- |
| **DARK TECHNO** | 140 | a rumble kick, a dirty rolling bass with a clean sub under it (Grit), a big dark clap, metallic perc and metal hits, a distorted stab every four bars, Phrygian |
| **HARD TECHNO** | 150 | a hard kick with its rumble and a pickup into every other bar, rolling Grit sixteenths between the kicks (the minor second now and then), driven claps, crushed perc, a distorted stab; the snare blasts into every fourth bar |
| **BRUTALIST** | 160 | a crushed hard kick that doubles up and blasts into every fourth bar, a smashed clap in a concrete room, bit-crushed hats and ratchets, a galloping distorted bass, metal hits, a hoover that dives every four bars, Phrygian |
| **INDUSTRIAL** | 155 | a hard, distorted rumble kick, a sub on the off-beats, crushed metal perc, thirty-second hats, alarms; the clap blasts into every fourth bar |
| **NOIR RAVE** | 155 | a rumble kick, a reese bass on the off-beats, hoovers, dark strings, lasers, off-beat hats; snare blasts every fourth bar |
| **FRENCH ELECTRO** | 132 | a crunchy kick, a filthy octave-jumping bass that pumps hard under the kick (Grit, distortion, heavy ducking), distorted stabs, open off-beat hats, a squashed mix |
| **CYBER NOIR** | 100 | half time: a long boom kick, a huge snare, brass that swells and a string pad, pulsing sub eighths, a slow arpeggio with tape echo in the rain, long hall reverb |
| **TECHNO** | 134 | a rumble kick, clap, off-beat hats with ratchets, a rolling sub bass between the kicks, metal blips, a quiet pad; the snare blasts into every fourth bar |
| **ACID** | 132 | a screaming acid line (high resonance, accents, slides, distortion) over a rumble kick and a sub bass on the off-beats, Phrygian; snare blasts every fourth bar |
| **RAVE** | 145 | minor-chord stabs, a hard kick, a reese bass, lasers, two bars; the snare rolls from sixteenths into 64ths |
| **DRUM & BASS** | 174 | the chopped break, a reese bass, a pad |
| *OTHER STYLES:* | | |
| **SCI-FI** | 124 | ring-modulated lines, a choir, a half-time kit, tape echo and shimmer, Phrygian dominant |
| **DEEP HOUSE** | 122 | swung, minor-seventh piano stabs, a warm bass line, congas, Dorian, two bars |
| **MINIMAL** | 126 | a tight kick, ticking hats, a 13-step perc loop that drifts, a sparse bass |
| **TRANCE** | 138 | a plucked arpeggio, a rolling octave bass, strings, a hoover at the end of four bars |
| **BREAKBEAT** | 132 | the break, chopped into 16 slices and fitted to a bar, a wobbling bass, stabs |
| **AMBIENT** | 90 | strings, a slow pad, distant blips, no kick, long reverb and tape echo |

Each style has two ways: **Sounds and a starter pattern** writes the
pattern into the first empty pattern (from the one you edit on) and
chooses it, so nothing you made is overwritten; **Only the sounds** keeps
your patterns. The lines are written in the style's scale on the scale
lock's root (A by default). The style sets the tempo of the own clock (the
standalone app, or the plugin with the DAW stopped); in a DAW the DAW's
tempo leads, so the screen tells you the tempo to set there. The dark styles
are tuned for their speed: shorter kick tails and faster ducking, so the low
end stays tight at 150-160 BPM.

An instrument a style's groove does not use is never switched off: it gets a
quieter sound that fits the style and an empty track, so it still answers
when you play it or write steps for it. Everything a style sets is an
ordinary knob, so carry on from there; the style's name is saved with the
project.

The dark and hard styles live in the lows: most of their energy is below
100 Hz, so on laptop speakers they sound thin, and on a big system you feel
them. Check them on headphones or monitors with a sub (or watch a spectrum
analyser on the master). The rolls ("blasts") are trigs with retrigs and the
condition *4:4*, so they come every fourth bar; change them on the STEP page.

### A channel you cannot hear

When a channel cannot be heard, its tile says why in red, and so does the
PLAY strip while you play it:

| It says | Why | Bring it back |
| --- | --- | --- |
| **LEVEL OFF** | its fader is all the way down (older projects: a style turned it off) | raise its fader in the **MIXER**, or choose a style again |
| **MUTED** | its **M** is on | click its **M** |
| **NOT IN SOLO** | another channel is in solo | click that channel's **S** |
| **OUTSIDE ONLY** | it plays your outside gear only (EXT) | switch off *Outside Only* in the EXT strip |

## Notes and keys

MIDI notes play the channels through the default key zones (the same as the
key map will have):

| Notes | Plays |
| --- | --- |
| C1, D1, F#1, A1 | KICK, SNARE, HATS, PERC |
| C2-B2 | BASS, at the note's pitch |
| C3-B4 | ACID, at the note's pitch; hit harder than velocity 90 and the PAD plays too |
| C5-C6 | SAMPLER: C5 plays the first slice (or the sample at its own pitch) |

That is on **MIDI channel 1**; each zone plays the first channel with its
instrument (nothing, if no channel has it). On **MIDI channels 2-12** a note
plays that channel directly, at its own pitch: channel 2 the second channel
(SNARE at first) ... 9 RAVE, 10 SCI-FI, 11 SPACE, 12 channel 12 (the same
numbers MIDI out uses). Note names follow Ableton
Live (C3 = MIDI note 60); some DAWs call that note C4.

With the panel clicked, the **computer keyboard** plays the selected channel
(see [The key map](#the-key-map)). Shortcuts with Cmd or Ctrl are left to
the DAW.

Nothing is left hanging: a key ends every note it started (a hard hit's
key-up also ends its pad note), keys still held when the panel loses the
keyboard (you click another window) are let go, and MIDI **All Notes Off**
or **All Sound Off** from the DAW or a controller ends every note at once.

## Testing it in your DAW

1. **Outputs.** Load **OAP Rhythmic Acid** on an instrument (MIDI) track and
   start the transport: the demo groove plays on that track. Click KICK, open
   **SOUND > FX** and click **OWN OUTPUT**, then give the kick output a track
   of its own in your DAW (see the table). The kick should now play only there. Pattern A16 plays every
   channel once per bar, which makes each output easy to tell apart.
2. **Sidechain.** Send an audio track (your guitar, say) to the plugin's
   sidechain input. The **IN** meter on the screen should move.
3. **MIDI in.** Play notes from a MIDI keyboard or your DAW's own on-screen or
   computer keyboard. The channels light up; the EXT strip shows the last note.
4. **MIDI out.** In the EXT strip set **MIDI OUT** to *Sequencer*, take the MIDI coming out of the
   Rhythmic Acid track on a second MIDI track, and put any instrument there.
   Then switch on **OUTSIDE ONLY** for ACID in the EXT strip: the acid line
   should now come only from that instrument.
5. **Computer keyboard.** Click the panel and press keys. Note which ones your
   DAW keeps for itself (Space usually starts the DAW's transport).
6. **Standalone.** Open the app and click **PLAY**. Here the
   computer keyboard always reaches the plugin.
7. **Sampler.** Drop a WAV file on the panel and play C5-C6. Then send audio
   to the sidechain, choose **REC: 1 BAR**, start the transport and press
   **REC IN**: one bar is recorded from the next bar line.
8. **Live recording.** Choose PLAY, switch on REC, start the transport and
   play a few bars on the keyboard; check that the notes land where you meant.
   Try MIDI learn with a knob of your MIDI controller, and SAVE / OPEN a
   project.
9. **Funny mode.** Send your guitar to the sidechain, open FUNNY and check
   the note and key it shows. Switch on FUNNY MODE with ECHO, start the
   transport, play a short phrase and stop.
10. **Looping.** Press **Return** with the DAW stopped (the own clock starts)
    and play a few notes on the keyboard; press **R** to take them back. Then
    start the DAW, press **Q** and wait: one bar of the groove is recorded from
    the next bar line and plays on; mute the channels to hear it alone. Hold
    **.** to repeat the last bar. Play along on the keyboard and watch the
    timing on the screen.
11. **Outside gear.** Switch on **CLOCK OUT** and let a drum machine or a
    second app follow it. Then let it send its clock back with **CLOCK IN**
    (and CLOCK OUT off) and check that the tempo shows. With a DC-coupled
    interface, choose a channel under **CV** and send the *Channel 12* output
    to your modular.
12. **Instruments.** Click the arrow on channel 12's tile (**+ ADD**) and
    choose ACID: ACID 1 and ACID 2 should both play their own tracks. Change
    another channel's instrument and empty one. Then select each instrument and play its
    surface in the PLAY strip: the acid line with ACCENT and SLIDE, the drum
    pads, the slice pads, RAVE's chord pads, the SCI-FI ribbon, the pad with
    HOLD.
13. **Styles.** Choose **STYLE > Sounds and a starter pattern** for a few
    styles and listen; check that nothing you made was overwritten. Try
    DARK TECHNO, INDUSTRIAL, CYBER NOIR and FRENCH ELECTRO on headphones or
    a system with a sub, switch **TIGHT LOW** off and on in the mixer, and
    turn the kick's and the bass's **Model** knob. Click the **LED screen**
    through its scenes and watch it follow the kick and the bass.
14. **Mixer.** Open **MIXER**: move faders, pans and sends, mute and solo,
    and watch the meters; compare with SOUND > FX. Esc goes back.
15. **Session.** Open **SESSION** with the transport running: launch a clip
    from another row on one channel, a whole row, then STOP and STOP ALL.
    Every change should land on the next pattern change.
16. **Arrangement.** Open **ARRANGE**, paint a few bars (or **FROM SONG**),
    switch on **ARRANGEMENT MODE** and play from the DAW's bar 1; move the
    DAW's playhead and check that it follows.
17. **Funny mode 2.** With your guitar on the sidechain and FUNNY MODE on,
    switch on **CHORDS** and strum a few chords: the bass and pad should
    follow on the next beat. Switch on **BUILD**, play steadily for a few
    bars, then harder (a bar of build-up, then RAVE and SCI-FI come in),
    then softly (it calms down).
18. **Steps.** Drag across empty steps, drag a set step to another place,
    right-drag over a few to clear them, turn the pages with the wheel (or a
    two-finger swipe), and shift the track with **SHIFT < >**. Click **ALL
    TRACKS** and do the same on other rows while the pattern plays. In the
    standalone app drag the tempo on the screen up and down and double-click
    it to type one; in the DAW, the screen should ask you to change the
    DAW's tempo instead.
19. **Styles, quality, output.** Choose **STYLE > BRUTALIST** and **HARD
    TECHNO** with a starter pattern (the standalone app's tempo follows),
    then select ACID, RAVE, SCI-FI and SPACE and play them: each should be
    heard. Open **AUDIO**: switch between ECO, HIGH and ULTRA on a driven acid
    line and listen to the highs; set the ceiling to -1 dB and watch PEAK,
    HEADROOM and LIMITING; in the standalone app change the buffer and watch
    the latency and CPU. Check the app's icon in the Dock or the taskbar.
20. **Acid box.** Open **ACID BOX** with the DAW playing: write a line with
    WRITE and the keyboard, try UP, DOWN, ACCENT, SLIDE and TIE, press STOP
    and RUN (both should land on the next pattern change), TRANSPOSE a few
    keys, then KEY TRANSPOSE with your MIDI keyboard. GENERATE a few lines
    (UNDO one), and chain A01, A02, A01, A03 with CHAIN ON.

| DAW | A track for one output | Sidechain | MIDI out |
| --- | --- | --- | --- |
| **Ableton Live** | On an audio track, set *Audio From* to the Rhythmic Acid track, then pick the output (for example *Kick*) in the chooser below it. | Still to be checked: how Live offers it for instruments. | On a MIDI track, set *MIDI From* to the Rhythmic Acid track; still to be checked that the plugin's MIDI shows up there. |
| **Logic Pro** | Load the plugin's *Multi Output* version, then add aux channels with the **+** on the instrument's channel strip in the mixer. | The *Side Chain* menu in the plugin window's header, where Logic offers one. | As far as we know, Logic does not route MIDI from instrument plugins to other tracks; still to be checked. |
| **REAPER** | Use the plugin's pin connector (the I/O button) to send outputs to more track channels, then route those channels to other tracks. | Send audio to the track and connect it to the plugin's sidechain pins in the pin connector. | MIDI from the plugin goes on down the FX chain and through the track's MIDI sends. |
| **Other DAWs** | Look up "multi-output instruments" in your DAW's manual. | Look up "sidechain" for instruments. | Look up "MIDI output from plugins". |

What your DAW did is worth sharing in the project's GitHub Discussions: the
results decide how the finished panel and routing will work.

## What comes next

| Phase | What it brings |
| --- | --- |
| 0 | Host checks: outputs, sidechain, MIDI, keys (done) |
| 1 | The sequencer (done) |
| 2 | The channels and their machines: four drum machines, the acid line, the bass, the space pad; a filter, drive, envelope and two LFOs on every channel (done) |
| 3 | The sampler: slices, pitch, reverse, Lo-Fi, time-stretch, loading, recording from the input, resampling (done) |
| 4 | The mix: delay and reverb sends (with tape delay and shimmer), sidechain ducking from the kick, solo, the input channel, compressor and limiter (done) |
| 5 | Playing live: keyboard, scale lock, live recording that learns your timing (sync mode), MIDI learn, project files, the key map (on top of the panel and as a full page), a resizable window (done) |
| **1.0** | **The first release** |
| 6 | Funny mode: listening to your instrument (note, key, tempo) and reacting (key follow, echo, hits, energy, space); the own clock locking to its tempo (done) |
| 7 | Performing: trig conditions and fills, song mode, scenes and crossfader, XY pad (DJ filter, FX throw), stutter, tape stop, build-ups, random lines and rhythms (done) |
| 8 | RAVE: hoover, stab, piano, organ, chord memory; MIDI channels 2-12 play their channel (done) |
| 9 | SCI-FI: ring modulator, sample and hold, laser, metallic FM (done) |
| 10 | SPACE: brass, strings, choir, vocoder; an insert effect on every channel (done) |
| 11 | External gear: MIDI out and thru, MIDI clock in and out, CV/gate, channels for outside gear only (done; Ableton Link waits for the licence decision) |
| 12 | Looping: one-key recording into the pattern with undo, an audio looper (mix or input), beat repeat; the timing help; a simpler panel with a screen, pages and eyes (done) |
| 13 | Fixes and keys: nothing hangs when the music stops, the loop follows the music, every track at 16, 32 or 64 steps at once, key learn for any control, pattern or step (done) |
| 14 | Styles: techno, acid, rave, sci-fi, deep house, minimal, trance, breakbeat, drum & bass, ambient; their sounds and starter patterns (done) |
| 15 | Any instrument on any channel: change a channel's instrument, add one on the empty channel, two of the same on one screen (done) |
| 16 | A mixer page: a fader, pan, sends, mute, solo and a meter for every channel, the input and the master (done) |
| 17 | Clips and an arrangement: launch each channel's patterns as clips (session), and a timeline of bars per channel (done) |
| 18 | Funny mode 2: follows your chords, builds the song on your energy, always in key and in time (done) |
| - | Dark and hard: dark techno, industrial, cyber noir and French electro; harder, faster techno, acid and rave with blasts; rumble, hard and boom kicks; sub, grit and reese basses; tight lows on the master (done) |
| - | A psychedelic LED screen that draws the sound: faces, kaleidoscope, waves and rings, the sun and the Eye of Ra (done) |
