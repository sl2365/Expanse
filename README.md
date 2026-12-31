# Expanse

<div align="center">

[![Release](https://img.shields.io/github/v/release/sl2365/Expanse?style=for-the-badge-square&logo=github&logoColor=white&color=red)](https://github.com/sl2365/Expanse/releases/latest/download/Expanse.rar)
[![Release Date](https://img.shields.io/github/release-date/sl2365/Expanse?style=for-the-badge-square&logo=github&logoColor=white&color=yellow)](https://github.com/sl2365/Expanse/releases)
[![Latest Asset Downloads](https://img.shields.io/github/downloads/sl2365/Expanse/latest/Expanse.rar?style=for-the-badge-square&logo=github&logoColor=white&label=downloads-latest&displayAssetName=false&color=blue)](https://github.com/sl2365/Expanse/releases/latest)
[![Total Downloads](https://img.shields.io/github/downloads/sl2365/Expanse/total?style=for-the-badge-square&logo=github&logoColor=white&label=downloads-total&color=blue)](https://github.com/sl2365/Expanse/releases)

</div>

![Expanse](Resources/Expanse1.jpg)

![Expanse](Resources/Expanse2.jpg)

# Introduction

**Expanse** is a Windows x64 VST3 reverb and creative convolution effect by Dead Channel Audio. It combines twelve algorithmic reverb types, non-destructive impulse response (IR) editing and parallel Hybrid processing in one plugin, from compact acoustic spaces to expansive, evolving soundscapes.

### Features

- Twelve reverb types: Ambience, Chamber, Cloud, Designer, Granular, Hall, Plate, Resonator, Room, Shimmer, Spring and Vintage, with 48 SPACE profiles across eleven types.
- Reverb Designer with six independent geometry, reflection and feedback controls.
- Convolution using measured impulse responses or ordinary WAV files (multichannel files are folded to stereo), with dual IR blending, non-destructive editing and WAV export.
- Hybrid mode combining algorithmic and convolution reverb, with adjustable wet balance and separate feedback controls for each engine.
- Wet-signal envelope shaping, Freeze, ducking, modulation and tone controls.
- Measured decay and original/edited IR waveform displays.
- Three independent 32-step sequencers with 16 target slots each, a shared independent Gate, an independent Envelope follower and per-instance MIDI Learn.
- Portable preset, sequence, IR and theme management, a separate bank of 54 factory presets, customisable colours and GUI zoom from 75% to 300%.

Credits: Many thanks to Artvera for the logo and background graphics.

## Requirements

- Windows x64
- A 64-bit VST3 host
- A writable VST3 folder for portable data, if supported

## Usage

### Quick navigation

[Installation](#installation) · [Quick start](#quick-start) · [Signal flow](#signal-flow) · [Algorithmic reverb](#algorithmic-reverb) · [Convolution](#convolution) · [Hybrid](#hybrid) · [Live FX](#ir-modulation-stereo-and-character) · [Sequencer and Gate](#sequencer-and-gate) · [MIDI Learn](#midi-learn) · [Portable data](#portable-data) · [Build](#build) · [Testing](#testing)

### Installation

Download `Expanse.rar` using the Release badge above, extract it and place the `Expanse.vst3` bundle in your host's VST3 plugin folder. Rescan plugins in your host if required. Keep the `Expanse_Data` folder beside the bundle when moving or backing up the plugin; see Portable data below.

### Quick start

1. Load Expanse as an audio effect in your host.
2. Select ALGORITHMIC, choose Room and select a SPACE profile.
3. Adjust TIME, SIZE, PRE-DELAY and DIFF to suit the source.
4. Alternatively, select CONVOLUTION and load a WAV using A or B. Adjust the IR controls and allow preparation to finish.
5. Enable HYBRID MODE to combine both engines; use HYBRID to set their balance.
6. Set MIX and OUT to suit the source, leaving sufficient output headroom. For a send effect, start with MIX at 100%.

### Signal flow

The following diagram shows the main processing stages conceptually. Each engine has its own independent feedback return. Gate routing and protection stages are described in the relevant sections below.

```mermaid
flowchart TD
    I[Input] --> A[Algorithmic reverb]
    I --> B[Convolution reverb]
    A --> H[Engine selection or Hybrid balance]
    B --> H
    H --> F[Shared live FX]
    F --> Z[Freeze]
    Z --> S[Shape]
    S --> D[Ducking]
    D --> M[Dry wet mix]
    I --> M
    M --> O[Output]
```

### Algorithmic reverb

| Type | Character | SPACE profiles |
|---|---|---|
| Ambience | Close reflections | Booth, Natural, Reflective, Wide |
| Chamber | Clustered reflections | Cave, Echo Chamber, Small Chamber, Tunnel |
| Cloud | Evolving diffusion | Classic, Drift, Mist, Space |
| Designer | Custom geometry and feedback | None |
| Granular | Overlapping grains | Classic, Fragment, Scatter, Swarm |
| Hall | Large acoustic spaces | Arena, Auditorium, Cathedral, Church, Concert Hall |
| Plate | Recirculating tank | Bright, Classic, Dark, Metallic, Smooth |
| Resonator | Tuned modal ringing | Bells, Harmonic, Metallic, Strings |
| Room | Compact acoustic spaces | Bathroom, Bedroom, Garage, Living Room, Standard, Studio |
| Shimmer | Pitch-shifted tails | Classic, Ethereal, Luminous, Shadow |
| Spring | Dispersive metallic tails | Dub, Guitar, Single Spring, Twin Spring |
| Vintage | Classic digital coloration | 1970s, 1980s, 1990s, Digital |

#### Engine and parameter reference

ENGINE selects Algorithmic or Convolution. With HYBRID MODE enabled, both engines run and ENGINE selects the edit page. TYPE selects the algorithm (Room by default). Engine/type changes crossfade over 30 ms and clear the outgoing tail.

| Control | Function |
|---|---|
| SPACE | Changes internal geometry, absorption and voicing without moving visible controls. Not available for Designer. |
| TIME | Nominal base decay duration |
| SIZE | Scales reflection and feedback paths from 0.15–2.5× (50% = original scale) |
| PRE-DELAY | Onset delay, 0–500 ms |
| DIFF | Reflection smoothness and scattering |
| DENS | Reflection concentration and recurrence spacing |
| DAMP | High-frequency absorption |
| WIDTH | Mono to enhanced stereo, with compensation above 100% |
| ELY/LT | -100% early, 0% balanced (default), 100% late |
| LO CUT | Wet high-pass, 20 Hz (Off)–2 kHz, 12 dB/octave |
| HI CUT | Wet low-pass, 1–20 kHz (Off), 12 dB/octave |
| MD RTE | Wet modulation speed, 0.05–5 Hz |
| MD DPTH | Wet modulation intensity, 0–100% (Off at zero) |
| LO TIME / HI TIME | Low/high feedback decay multipliers, 50–200%; 100% neutral |

The fourteen common controls support presets, automation, MIDI Learn and sequencing. SIZE and PRE-DELAY can introduce pitch movement during modulation. LO/HI TIME change decay rather than output EQ; nominal feedback targets are capped at 30 seconds. DAMP and SPACE also affect high-band decay.

Wet filters and modulation affect only the algorithmic branch. Try MD RTE at 0.35 Hz and MD DPTH at 15–30% for subtle movement. Modulation is outside the feedback network.

#### SPACE profiles

| Type | Profile character (default in bold) |
|---|---|
| Room | Bathroom: hard; Bedroom: soft; Garage: reflective; Living Room: moderately absorbent; **Standard**: neutral; Studio: controlled |
| Hall | Arena: broad/sparse; Auditorium: compact; Cathedral: smooth; Church: reflective; **Concert Hall**: balanced |
| Chamber | Cave: irregular; **Echo Chamber**: reflective; Small Chamber: absorbent; Tunnel: bright/sparse |
| Plate | Bright: short/bright; **Classic**; Dark: absorbent; Metallic: resonant; Smooth: diffuse |
| Ambience | Booth: narrow/absorbent; **Natural**: balanced; Reflective: defined; Wide: spacious |
| Vintage | 1970s: dark/sparse; **1980s**: lush/modulated; 1990s: wide/dense; Digital: bright/unmodulated feedback |
| Spring | Dub: spaced; Guitar: compact/dark; Single Spring: bright/narrow; **Twin Spring**: wide |
| Granular | **Classic**: balanced; Fragment: short/narrow; Scatter: irregular/reversed; Swarm: dark/dense |
| Shimmer | **Classic**: balanced; Ethereal: slow/wide; Luminous: bright; Shadow: dark/subdued |
| Resonator | Bells: inharmonic; **Harmonic**: integer-spaced; Metallic: irregular; Strings: paired modes and body tail |
| Cloud | **Classic**: balanced; Drift: sparse/mobile; Mist: dark/diffuse; Space: slow/wide |

SPACE is saved and automatable. Changing it fades the wet output down over about 25 ms, resets the old tail and fades in over about 100 ms. Dry and convolution signals are unaffected. Vintage and Spring profiles are original voicings, not named hardware emulations.

#### Contextual controls

| Type | Control | Function |
|---|---|---|
| Shimmer | SHIFT | -12 to +12 semitones, default +12 |
| Shimmer | SHIM | Pitched recirculation, 0–100%, default 45% |
| Granular | G SIZE | Grain length, 0.15–2.5× normal |
| Granular | SCAT | Pickup spread, pitch variation and reverse grains |
| Spring | TENS | Higher tension shortens travel and raises resonances |
| Spring | DISP | Frequency-dependent dispersion and spring smear |

Granular and Spring controls default to 50%. Zero SHIFT or SHIM disables the pitched branch. Shimmer TIME controls the main tank; the pitched tail also depends on interval and amount. Try TIME 5–8 s, ELY/LT 70–100%, DIFF 75–100%, SHIFT +12 and SHIM 45–75%. These contextual controls support automation, MIDI Learn and sequencing.

#### Designer

Click the three-slider icon beside DUCK to replace the graph with six Designer controls. Click again to restore the graph. Designer has no SPACE profiles; save your configurations as ordinary presets.

| Group | Control | Function |
|---|---|---|
| Geometry | GEOM | Relative feedback path lengths and early timing; default 50% |
| Geometry | COUPLE | Energy exchange between paths; default 65% |
| Reflections | ER SHP | Early arrival envelope: first reflections at 0%, original at 50%, later reflections at 100% |
| Reflections | ER WID | Early stereo width: mono at 0%, original at 50%, expanded at 100% |
| Feedback | COLOUR | Mid-scooped at 0%, neutral at 50%, mid-focused at 100% |
| Feedback | DISP | Frequency-dependent feedback smear; 0% off (default) |

All six controls work simultaneously and support presets, automation, MIDI Learn and sequencing. SIZE scales the entire space independently; WIDTH controls overall stereo width. Compare geometry with a short pluck, MIX 100%, TIME 2–4 s and DIFF 25–50%. Use ELY/LT near either endpoint to isolate reflections or feedback.

#### Response display

The graph measures remaining stereo impulse energy from 0 to -60 dB on a fixed logarithmic 0–35 second axis. It includes wet filters, deterministic modulation and Shape, but not live input, gate, MIX/OUT, bypass or sequencer modulation. It is not a frequency response.

Measurements run asynchronously, with previews up to ten times per second at up to 32 kHz and settled measurements at host rate. Long responses may take longer. Rendering stops when the graph is hidden.

#### Reverb engine behaviour

| Type | Processing character |
|---|---|
| Room | Eight feedback delay lines, six early taps and four diffusion stages per channel |
| Hall | Sixteen delay lines, ten early taps and dense late diffusion |
| Chamber | Six delay lines, twelve clustered early taps and density-controlled scattering |
| Plate | Two-branch recirculating tank, eight early taps and dispersive allpasses |
| Ambience | Four short comb paths, ten early taps and close reflections |
| Vintage | Eight recirculating combs with era-dependent bandwidth and modulation |
| Spring | Three dispersive waveguides and four early taps |
| Shimmer | Eight-line diffuse tank with separate four-path pitch recirculation |
| Cloud | Two cross-coupled loops with six moving pickups per channel |
| Granular | Four-line scattering tank with eight overlapping variable-rate/reverse grains |
| Resonator | Sixteen tuned modal poles, independent early taps and output scattering |
| Designer | Eight configurable feedback paths with independent geometry and feedback character |

All types have separate early reflections. Only the selected type runs, except during a short crossfade. Loss compensation and peak protection restrain excessive buildup; resonant settings can still vary considerably in level.

Use a short click, snare or pluck at MIX 100% to compare DENS and DIFF. Reduce DIFF first to hear density differences. For Ambience, try TIME 0.2–0.6 s and an early-heavy balance. For Cloud, try TIME 5–10 s and high DIFF/DENS; for Granular, TIME 3–8 s and a late-heavy balance.

Resonator SIZE shifts tuning over two octaves, DENS adds modes, and TIME and band multipliers set decay. It is a tuned resonator, not a pitch-tracked harmoniser. Cloud and Granular use a 700 Hz feedback shelf; HI TIME also affects absorption bandwidth.

### Convolution

Select CONVOLUTION and click A or B to load a WAV. Measured IRs and ordinary audio samples are accepted. Click X beside a filename to clear its slot without deleting the file.

| Import property | Support |
|---|---|
| WAV formats | PCM 8/16/24/32/64-bit, IEEE float 32/64-bit, RIFF, RIFX, RF64/BW64, WAVE_FORMAT_EXTENSIBLE |
| Channels | Mono/stereo preserved; up to 256 channels folded to stereo by alternating channel order |
| Sample rate | 8–384 kHz; rates outside this range resampled |
| Duration | Up to 120 seconds, subject to a 12-million-frame source and host-rate safety budget |

Oversized files are cropped with a short fade. Status and help identify cropping, resampling and downmixing. Files are prepared off the audio thread; originals are never altered. If decoding fails, re-export as standard PCM or IEEE float WAV.

#### Fixed IR editing controls

| Control | Function |
|---|---|
| START | Skip 0–99% of retained source |
| LENGTH | Retain 1–100% of remaining duration |
| ATTACK / RELEASE | Fade in/out over 0–100% of retained duration; default 0% |
| CURVE | Fade curvature: -100% gentle, 0% linear, 100% steep |
| PRE-DLY | Add 0–500 ms leading silence |
| ELY/LT | -100% early, 0% unchanged, 100% late |
| PITCH | -12 to +12 semitones by band-limited resampling; changes duration |
| STRETCH | 50–200% duration with approximately preserved pitch; default 100% |
| REVERSE | Reverse transformed samples before fades; default Off |
| WIDTH | IR mid/side balance |
| LO CUT | 20 Hz (Off)–2 kHz high-pass |
| HI CUT | 1–20 kHz (Off) low-pass; bypass above 49% of source rate |
| LO EQ / HI EQ | ±12 dB shelves at 250 Hz and 4 kHz; high shelf limited to 40% of source rate |
| DIFF | Scatter reflections through six allpass stages; default 0% |
| DENS | Add up to 128 signed reflection taps; default 0% |

START/LENGTH crop before transformation; tone processing precedes the final fades. ELY/LT estimates the early/late split from the first significant arrival, usually 80 ms after onset. Short IRs use a shorter split. PRE-DLY counts against the duration budget.

DIFF and DENS preserve duration and channel count, with energy correction. High settings intentionally colour the response. Stretching can colour transient-rich or noisy material; listen to the result. Reduce LENGTH or STRETCH if the safety budget causes cropping.

Edits are non-destructive and prepared after controls settle (roughly 200–300 ms plus preparation). The previous valid response stays audible until a 250 ms wet-to-wet crossfade replaces it. Failed edits retain the previous valid response when possible. Fixed edits support presets, automation and MIDI Learn, but not sequencing. DIFF/DENS are excluded from Randomise.

#### Dual IR blend

BLEND mixes time-aligned WAVs before shared editing: -100% A, 0% equal blend, 100% B. One loaded WAV plays throughout the range. Different rates are reconciled at the higher prepared rate; shorter responses are zero-padded and mono is duplicated when blended with stereo.

Source levels affect balance before normalisation. Presets and DAW projects recall both files and BLEND. Place WAVs in `Expanse_Data/IRs` for portable relative paths; other files use absolute paths and are not embedded.

If one slot fails, the other remains usable. With neither valid, convolution passes dry audio. Silent WAVs produce no wet sound. Changing files or engines fades through dry rather than running two long convolution engines together.

#### Level and export

Convolution uses JUCE energy normalisation, +6.02 dB wet calibration and stereo-linked peak protection at 0.78 (about -2.16 dBFS) before Hybrid balance. This is not a final-output limiter. Normalisation means edits shape the response rather than set absolute gain.

Click the floppy-disc icon when the IR is ready to export a new mono/stereo 32-bit float WAV at the prepared source rate. Export includes fixed edits and a deterministic offline render of the six base FX controls, before normalisation. Chorus can turn mono into stereo.

A static WAV cannot reproduce live modulation or nonlinear processing of arbitrary input. Export excludes sequencer movement, protection, Shape, ducking, Freeze, MIX and OUT. Choose a new filename; the original is not overwritten.

### IR display

Select DECAY or WAVEFORMS above the left panel. DECAY measures remaining energy on a logarithmic time axis, extending beyond 35 seconds for longer IRs. WAVEFORMS compares original and edited samples on a shared linear time axis and peak reference, with separate stereo channels. The graph is read-only.

Both displays update asynchronously while visible. Preview means the graph is ahead of the playing kernel; export becomes available after preparation. Long IRs and pitch/stretch edits may take longer. Wet-to-wet crossfades can briefly increase CPU use and long tails may build gradually.

DECAY includes the base Shape estimate; WAVEFORMS excludes live FX and shaping. Scroll over either algorithmic or IR decay plot to zoom the vertical range between 0 to -60 dB and 0 to -15 dB without changing audio or the time axis.

Click FX beside DUCK to replace the graph with live controls; click again to restore the previous display. Graph previews pause while hidden. Display selection is editor-local.

### Hybrid

- Activate the HYBRID MODE LED or label. The ice-blue LED and short blue line between the engine radio indicators show that both engines are linked. HYBRID balance mixes the algorithmic wet signal (−100%) with the convolution wet signal (100%), with 0% at equal blend and smoothed linear transitions. Both receive the same input; The shared FX process the combined wet signal once, after HYBRID balance; they also work in either standalone engine.

  At either endpoint the unused branch sleeps after smoothing. When no valid IR is available, Hybrid plays the algorithmic reverb alone; switching or replacing kernels uses the existing short fade-through-dry mechanism.
- Use the two engine radios to switch edit views while linked. Both views keep the same layout whether linked or not; HYBRID stays visible at the identical upper-left position in both views; it is dimmed and disabled unless linked. Turning the link off selects the branch currently being edited. TYPE and SPACE stay in the algorithmic header; A/B, BLEND and IR export appear in the convolution header.

  BLEND still controls WAV A/B independently of HYBRID balance. The graph shows the algorithmic response on its page, and the IR decay or waveforms on the IR page; it does not measure the combined response. At intermediate balance values CPU can be higher than either engine alone. HYBRID balance is saved, host-automatable and MIDI-learnable, not a sequencer target.

### Independent feedback

FDBK sits directly below HYBRID on both edit pages. Each engine has its own 0–100% setting (0% off); in Hybrid, the two wet signals return only to their own engine inputs before the balance and global FX. Increasing FDBK creates longer, evolving or rhythmic recirculating tails, rather than changing the native TIME or IR duration. A 40 ms return delay, smoothed gain (maximum 0.85) and stereo-linked soft return bound keep the recirculated excitation controlled.

High feedback can sustain or strongly colour a tail. FDBK is saved, automatable, MIDI-learnable and independently assignable to the sequencer. Older presets default to 0% for both engines. The graphs and static WAV export continue to describe the base reverb or edited IR, not this live feedback loop. The host is told the tail may be indefinite while feedback is active or sequenced.

### IR modulation, stereo and character

FX opens the shared live effects panel in every engine mode. FX, DUCK and Designer views are mutually exclusive.

| Control | Function |
|---|---|
| CHORUS | Blend stereo modulated delays |
| RATE | Chorus modulation speed |
| DEPTH | Chorus modulation depth |
| DRIVE | Saturation; 0% bypass |
| BITS | 4–24-bit quantisation or OFF |
| LO-FI | Sample-rate reduction down to 1.5 kHz; 0% bypass |

All six support automation, MIDI Learn and sequencing without rebuilding the IR kernel. Character effects follow chorus and use an adaptive peak reference for quiet tails; BITS reserves 6 dB of virtual headroom. Neutral settings suspend processing after a short fade.

Shared FX process the combined wet signal in Hybrid. Export renders base FX settings, not evolving sequenced audio. Long IRs use zero-latency non-uniform FFT partitioning; short IRs use uniform partitioning. Routine optimisation does not reduce IR resolution or duration.

### Wet envelope, ducking and Freeze

- **SHAPE / SH TIME / SH REL:** Common live wet envelope in both edit pages, applied once after Hybrid balance. SHAPE offers Bloom, Gated, Natural, Reverse, Swell and Contour. Natural (default) bypasses the effect. Gated holds the tail while input is above the fixed −60 dBFS detector threshold, then holds for Shape Time and fades during Shape Release. Reverse rises quadratically for Shape Time then fades linearly during Shape Release.

  Swell rises and falls with smooth curves, using the two times independently. Bloom rises into a normal sustained tail. These onset-based shapes retrigger from the dry input. SH TIME (Shape Time) and SH REL (Shape Release) are logarithmic rotary controls from 10 ms to 10 s in 1 ms increments; default 1 s and 100 ms respectively. Editable values sit below their headings, in milliseconds below one second and seconds thereafter.

  SH TIME and SH REL are inactive for Natural; SH REL is also inactive for Bloom. Timing includes pre-delay. Reverse is a causal wet-envelope effect, not backwards audio or true reversed convolution; the existing IR REVERSE switch remains separate. Short underlying reverb tails cannot be extended by the envelope. SHAPE and its contextual controls are saved, automatable and MIDI-learnable; drag an eligible heading to a sequencer target.

  The Algorithmic and Convolution DECAY graphs show the base envelope, not a moving sequence. Convolution uses cached edited-IR energy in 0.25 ms intervals to estimate the shaped impulse decay without rebuilding the kernel. Natural shows the original edited-IR decay exactly. WAVEFORMS and WAV export remain the original/edited IR before live shaping. 

  In Contour, SH CURVE and SH GAIN replace those two controls in place.

- **Contour (SHAPE):** SH CURVE ranges from 0% (sharp, attenuates the later tail) through 50% (natural) to 100% (soft, lifts the middle and later reverberation before returning to unity at the reference duration). SH GAIN provides −12 to 6 dB of separate wet gain, default 0 dB. The two controls support editable values, presets, MIDI Learn, automation and sequencer assignment. The envelope is applied to the shared wet signal, not the feedback network.

  It retriggers from detected dry onsets with smoothed gain changes; reference duration follows Algorithmic TIME plus PRE-DLY, the edited IR duration, or a blend-weighted estimate in Hybrid. A stereo-linked safeguard limits contour-induced excessive peaks. It cannot create tail energy where none exists or independently reshape overlapping tails. The DECAY graphs show the base shaped, normalised impulse response; they do not display absolute gain or all dynamics of overlapping live input.

  WAVEFORMS and WAV export exclude this live envelope. Neutral Contour (50%, 0 dB) preserves Natural exactly in steady state.

- **Duck icon:** In the bottom-left corner of the main knob panel in both engine views. Opens or closes the shared ducking view in the left panel; it is an editor view, not an on/off switch. The left column contains SOURCE (INT / EXT), the middle column AMOUNT above THRESH, and the right column ATTACK above RELEASE.

  AMOUNT sets maximum gain reduction from 0 (Off) to 24 dB; THRESH (Ducking Threshold) sets the selected source peak threshold (−60 to 0 dBFS, default −24 dBFS); ATTACK 1–200 ms (default 10 ms) and RELEASE 10–2000 ms (default 250 ms) set the gain smoothing time constants. Start by raising AMOUNT to 12 dB, then adjust THRESH to suit the input level.

  Ducking uses the selected linked mono/stereo detector input and attenuates the combined wet signal after Shape, leaving the internal reverb tail and dry path intact. Close the duck view to restore the response graph; ducking remains active. All four knobs are saved, automatable, MIDI-learnable and sequencer targets.

  SOURCE defaults to INT (Internal), preserving earlier presets. EXT (External) uses the optional mono/stereo VST3 Sidechain input. Enable the sidechain in your host and route the desired trigger track to it; increase AMOUNT and adjust THRESH. The trigger is not mixed into the output or fed to the reverb. An inactive or silent external bus produces no ducking after release; it does not fall back to INT. SOURCE is saved, host-automatable and MIDI-learnable.

  Host auxiliary input routing support is required. Live ducking is not part of the static response graph or exported IR.

- **Freeze (snowflake icon):** global stereo wet-tail capture for Algorithmic, Convolution and Hybrid. The ice-blue snowflake indicates a hold. M (unlit) is Momentary; hold and release the button. T (lit) is Toggle; pressing the left mouse button immediately toggles the hold, and releasing it does not change the state. The two Freeze knobs are in the fourth column of the FX panel. **FRZ TIME** sets the maximum hold duration: INF (default) holds until released, otherwise 0.1–30 seconds with SYNC off.

  Turn on the small **SYNC** LED below FRZ TIME to choose musical note lengths from 1/32 through eight bars, or INF. Synced duration counts elapsed host-tempo beats from successful capture (not from a transport grid boundary); bar lengths follow the host time signature. If the host supplies no tempo or meter, 120 BPM and 4/4 are used. **FRZ BUF** sets the captured loop window from 20–1,000 ms (default 1,000 ms), regardless of SYNC.

  Adjust it during a hold to create shorter repeating textures or expand back into the original captured audio. A length-dependent overlap joins the seam (up to 80 ms), so the effective repeat period is slightly shorter than the captured window; a 10 ms crossfade smooths length changes. Both knobs are automatable, MIDI-learnable and sequencer targets. SYNC and Freeze mode/state are saved and automatable; captured audio is not saved.

  Freeze retains the most recent full second of stereo wet history for expansion, so a new or silent instance stays armed until sufficient history with at least 20 ms above −80 dBFS is available. New input does not enter a held capture; the live reverb continues underneath. At duration expiry or manual release, the existing 50 ms transition returns to live audio.

  SHAPE, DUCK, MIX, OUT and the wet/output sequencer gate still affect the held signal; for uninterrupted sustain select Natural SHAPE, ducking off and no wet/output gating. Freeze holds audio rather than the reverb feedback network; transient-heavy material can produce intentional rhythmic or pitched textures. Loading a preset/session, preparing audio, fully bypassing or losing the usable wet engine clears the capture. The static response graph and IR export remain unchanged.

  Host processing/transport behaviour determines whether a hold is rendered.

- **MIX / OUT:** blend the dry and processed signals and adjust output level. MIX uses an equal-power crossfade (each branch is approximately -3 dB at the centre), with unity dry and unity wet coefficients at the endpoints. OUT defaults to 0 dB (unity gain). All three engine modes have a fixed 4 dB wet playback calibration after existing wet peak protection and Shape, before ducking and MIX, outside the feedback loops.

  The calibration is not subject to another limiter. Algorithmic excitation reduction is reserved for excessive wet peaks; near-unity feedback loss compensation and engine peak protection remain. The increased wet gain and equal-power blend can exceed digital full scale, particularly with correlated signals or high OUT settings; leave headroom or reduce OUT as necessary. Dry-only output is unchanged. Existing presets retain their values but intermediate MIX positions can sound louder.

  The graph and exported IR omit the playback gain. Existing saved OUT values are retained when loading presets or DAW projects. The Mix Lock preserves the Mix setting when loading presets.

MIX at -100% gives the dry path (with OUT and applicable output gate); 100% gives only the wet signal. Mono hosts receive the average of the two wet channels. The internal Power switch crossfades to dry and clears the active reverb tail when fully bypassed. Native host bypass also clears the tail; MIDI CC capture remains available subject to host support. The selected reverb stays active at MIX 0% so returning to wet does not lose the current tail.

### Sequencer and Gate

The complete sequencer supports:

- Three simultaneous 32-step banks, each with 16 drag-and-drop targets and separate timing, waveform, Depth and Phase. SEQ 1 and the master are on at Init; SEQ 2/3 are off. Each bank starts with Sine.
- Separate Direction (Bounce, Forward, Once, Random, Reverse) and Direction Mode (Env Played, Env Step, Normal, Played, Step) per bank. Normal is the default; Host Sync determines tempo.
- Unipolar +, Bipolar and Unipolar - movement; Start/End, linked range, Attack, Release, Depth and Offset.
- Generated waveforms, saved user sequences, global theme colours and animated controls. Scroll WAVEFORM or USER to step through adjacent shapes or saved sequences. All dropdowns use the shared stepped wheel handler. The current choice remains selected; choose another item before reapplying the previous choice.
- One shared Gate row with Off, Short, Long and Rest step states, SHORT/LONG lengths, GT ATT/GT REL (0–100 ms, 0.1 ms increments, 2 ms default), nudging and randomisation. Gate runs with every SEQ bank and the master off; SEQ 1 supplies its clock.
- Gate routing: Input, Effect, Output or Off, selected using the four orange radio buttons.

Drag an eligible parameter label or supported switch to a target slot to assign it. Freeze, Power (internal Bypass), Shape Mode and Ducking Source support symmetrical switch/choice modulation in all three polarity modes. At 100% target depth, a shaped value of ±50% or more turns a switch on, and the Power LED follows that same rule (the underlying Bypass value remains inverted). ANIM shows the effective states without changing their stored values. A parameter can belong to only one slot among all three banks; Move transfers an existing assignment and Keep leaves it in place. Target Depth and Phase dials set amount and phase (0–360°) independently. Global CHORUS, RATE, DEPTH, DRIVE, BITS and LO-FI can be assigned to sequencer targets and are modulated in all engine modes. Assignments remain saved. Sequencer values do not write to IR parameters or trigger kernel preparation. The remaining IR editing controls (including WIDTH, filters, EQ, PITCH, STRETCH, LENGTH and BLEND) are not sequencer targets. User sequences use the `.expanseseq` extension; presets use `.expansepreset`.

#### Sequencer controls

Hold Shift before dragging a rotary control, a sequence step or a target-depth knob for five-times finer adjustment; hold Shift while scrolling for finer adjustment too. Drag precision is selected when the drag begins, so switching modifiers cannot jump the value during a drag. Discrete controls retain their minimum legal increment.

Scroll over a sequence step to adjust its value: scroll up moves the visible bar edge upwards and scroll down moves it downwards in all polarity modes, including Unipolar -. Hover or edit to see the step number and percentage alongside the usual help. DEPTH and OFFSET are bipolar rotary controls displaying one decimal place (e.g. -25.5%, 0%, 25.5%), including during Shift fine adjustment.

Negative DEPTH contracts every step toward neutral; positive DEPTH moves every step linearly toward full scale, including steps at zero. At 100% DEPTH with OFFSET at 0%, both unipolar modes reach full magnitude; bipolar steps retain their original sign (an exactly neutral step moves positive). Return DEPTH to 0% to recover the original shape; stored steps are never rewritten.

The small green LED to the left of SEQ controls master power independently of opening the panel. Each bank selector has its own 8 px green power LED; HOST SYNC is orange. In Normal mode, ONCE starts at a MIDI note-on and plays the selected range once, then restores the unmodulated values and releases Gate. Played runs from the start while a phrase is held; Step advances once per new MIDI phrase/chord and holds the selected step. Env Played and Env Step use the independent Envelope follower instead of MIDI. Envelope triggers rise at 50% and rearm at 45%. Step + Once holds the last step. Parameter modulation is evaluated per audio block; Gate uses sample-level timing. Route MIDI note events to the effect in your host.

With HOST SYNC enabled, ONCE and trigger modes follow host tempo rather than transport position. Zero SQ ATT and SQ REL, or Step/Env Step, bypass the generic destination ramp for active targets with nonzero target depth. Gate ATT/REL at zero bypass both smoothing stages on the corresponding edge, including reversals. Hard edges can intentionally produce clicks. Reverb, Freeze and convolution engine-specific transitions remain intact. MIX is displayed as -100% dry, 0% balanced and 100% wet.

Bipolar knob readouts show a minus sign only for negative values (for example -25%, 0%, 25%); positive values have no plus prefix.

### Envelope follower

Click ENV in the expanded SEQ panel to show the independent Envelope follower and its live input/envelope history. Its separate green power LED enables detection; INT selects the main dry input, EXT selects the optional host sidechain input. This source is independent of the Ducking Source selection. If EXT is selected but no sidechain is available, the follower is inactive.

- SENS: input sensitivity (-24 to 24 dB).
- ATT and REL: detector attack (1–500 ms) and release (1–2000 ms).
- HP and LP: detector-only filters (20 Hz–20 kHz).
- DEPTH: bipolar global modulation amount (-100% to 100%).
- 16 independent drag-and-drop effect targets, with bipolar depth and individual enable controls. The three sequencers can also target the six ENV knobs, ENV Power and ENV Source. ENV cannot feed back into itself, the sequencers or Gate.

The graph displays the last 1.28 seconds. Envelope and sequencer modulation combine in that order of evaluation: sequencer frames first, then the envelope's effect modulation. Env Played and Env Step consume the preceding audio callback's envelope edges to avoid feedback. SEQ/Gate continue running when ENV is selected; every bank and ENV retain independent power. The selected lower-panel view, bank and open state are recalled with the DAW instance, not effect presets.

### MIDI Learn

The header SEQ master LED and each bank LED have separate MIDI Learn hit regions and assignments. Bank selection changes editing only; all enabled banks continue playing.

MIDI Learn and existing assignments remain available when the plug-in’s own Power switch is off, as long as the host delivers MIDI CC messages. Native host bypass is separate; CCs are also captured in the bypass callback when the host invokes it. A host that suspends processing or stops forwarding MIDI while bypassed cannot be controlled by the plug-in.

Click the MIDI socket beside Random, left-click an outlined parameter, then move a hardware MIDI CC control. The CC badge appears at the bottom centre of its outline. Right-click an outlined parameter to clear its assignment. Click the MIDI icon again to leave Learn mode. Mappings remain active with the editor closed and are saved only in the individual plug-in instance’s DAW project state, not in effect presets or a global settings file.

New instances and older project states without a mapping start unmapped; the old MidiLearn.ini is ignored. In Learn mode the cursor is an arrow outside targets and a hand only inside their outlined circles or boxes. The host must deliver MIDI CC messages to the plug-in.

For the shared 32-step sequencer, enable SEQ and MIDI Learn, then click the outlined STEPS arrow pair or GATE arrow pair and move a hardware control transmitting absolute MIDI CC values (0–127). Each pair has its own CC assignment. Every increase of one CC unit rotates right by one cell; every decrease of one rotates left by one cell.

Larger changes rotate by the exact signed difference, wrapping across all 32 cells, even when intermediate messages arrive between updates. STEPS rotates values only; GATE rotates gate states only. Learning establishes the starting position without rotating the pattern; restored mappings use the first received value as their starting position. Mappings work with the editor closed while the host forwards MIDI. Right-click either outlined pair to clear it. Other MIDI controls remain unchanged.

Relative encoder modes are not supported for these nudges; configure the controller or host to send absolute CC values.

### Interface and presets

Knob captions use compact abbreviations where necessary. The information strip shows the full parameter name and description when hovering over the heading, knob or value.

- **Logo:** click the visible logo artwork to open the compact GUI Zoom menu and choose a zoom from 75% to 300%, in 25% increments. The window can also be resized using its corner. The menu header displays the current zoom even between the listed steps, and a tick marks an exact listed match. The current zoom is saved in the DAW instance, not an effect preset. Choose Set as Default to set the zoom for new instances.

- **Rotary travel and indicators:** TIME, FRZ TIME and both LO CUT knobs use smooth offset-logarithmic travel without a large minimum/Off/INF gap. HI CUT and HI TIME sit above LO CUT and LO TIME in Algorithmic mode. LO CUT fills from the right and decreases as cutoff rises. Bipolar WIDTH, LO/HI TIME, Convolution CURVE/STRETCH/PITCH/WIDTH/LO/HI EQ, BLEND, HYBRID and both ELY/LT controls draw from their neutral position.

  HYBRID, BLEND and ELY/LT show signed percentages but keep the same stored values, so saved presets keep their balance. Existing normalised host automation for remapped controls, SHAPE and sequencer target choices may need review.

- **THEME:** 0% shows the original background artwork, 50% blends it equally with the two-colour gradient, and 100% shows the gradient alone. The factory top/colour-bar colour is #61666D; the bottom is #45494E. The 7 px bar remains fully opaque at every setting unless Hide Bar is selected. Missing artwork shows the gradient. THEME and Hide Bar are saved in XML themes; target Depth/Phase arcs retain the top colour when the bar is hidden.

- **Theme Editor (gear):** opens a floating colour editor immediately to the left of the existing THEME knob. Drag its title strip anywhere on the desktop; it opens centred over the plugin and stays above it while editing. Select a component from the scrollable swatch list and use the colour picker.

  Type or paste a six-digit RGB hex code (with or without #) by clicking the full-width colour preview above the picker; complete valid values apply immediately, and incomplete or invalid text restores the current colour on Enter or focus loss. Right-click a swatch/name to Copy or Paste a colour. Reset colour / Reset all restore factory colours. Load lists shareable `.xml` themes recursively, using folder submenus.

  Save confirms and writes the associated named theme directly (or opens Save As if none has been loaded or saved). Save As chooses a new destination, confirming any overwrite. Set as Default explicitly writes the default theme. Editing or loading a theme updates every open Expanse instance; it is independent of DAW and effect-preset state.

  Right gradient top / colour bar exposes a Hide Bar checkbox at the upper right. The checkbox hides only the bar; Reset all restores it. All component colours, the THEME knob position, Hide Bar and the named-theme association are stored together in `Settings/ActiveTheme.xml` after changes. Restarting PHI or another host restores that complete last-used theme. Named themes and the explicit default are never automatically overwritten. Older named themes with missing colours or options use factory values rather than values from a previously selected theme.

- **Power:** enable or bypass processing.

- **Parameter resets:** middle-click an applicable knob or slider to restore its factory Init value; left-double-click restores the current saved preset value (Init if unavailable). This includes sequencer target Depth/Phase dials. THEME is a GUI-only control and both gestures restore its 50% default.

- **Preset browser:** browse folders, favourites, save, copy/paste, and step through presets. The normal header remains visible and usable, including the engine selectors, TYPE and applicable SPACE, applicable WAV/BLEND controls and Freeze. While the preset browser is open, MIX replaces THEME in the header; closing the browser restores THEME. Mix Lock is hidden while browsing and restored to the original upper-right panel position when the browser closes.

  SAVE and SAVE AS ask for confirmation before replacing an existing preset. Choose Overwrite to replace it or Cancel (Escape) to leave it unchanged. New preset files save without confirmation. Right-click a preset in the list (including Favourites) and choose Delete to move it to the Recycle Bin after confirmation. Cancel or Escape leaves the preset unchanged. Deleting the loaded preset keeps the current sound but clears its file association.

- **Factory bank (separate download):** 54 editable algorithmic presets, grouped by all twelve reverb types. Extract the `Expanse_Data` folder beside the installed `Expanse.vst3` bundle, merging folders without replacing any existing preset files. If the Factory folder already contains your own edits, keep them or extract the new bank under a different folder name within `Presets`. Open the preset browser and select `Factory`, then a type folder. No WAV files are required. The bank does not change the plugin's Init defaults. Start with a lower MIX for inserts or enable Mix Lock at 100% for sends.

- **Randomise:** applies to the currently displayed edit page, including when Hybrid is linked. Algorithmic randomises the eight core settings within useful ranges. Convolution randomises its existing eighteen IR/FX knobs within conservative ranges (the six FX now affect both engines); the selected WAVs, BLEND and REVERSE are retained. Allow the existing background worker to finish preparing the edited IR. Both pages leave shared SHAPE, Freeze, ducking, HYBRID balance, MIX, OUT and the sequencer unchanged.

- **SEQ:** show or hide the sequencer without changing its zoom or settings. The circular Link button joins Start and End. Drag Freeze or Bypass directly, drag either Ducking Source button or its SOURCE heading, or drag the SHAPE heading into TARGETS. With ANIM on, the power and Freeze indicators, SHAPE dropdown and INT/EXT source LEDs show the live sequence values; disabling ANIM restores their saved display. SHAPE editing knobs continue to follow the saved choice so they remain available for editing. Freeze, Bypass, Shape Mode and Ducking Source are sequencer destinations; discrete choices mirror the visible step magnitude in all polarity modes. At full target depth, ±50% and above selects On for binary switches.

- **Preset recall:** missing parameters and values in older Expanse presets use factory defaults. Saving the recalled preset writes the complete current parameter set.

#### Shared interface controls

- GUI Zoom: choose a percentage or resize the window. Only **Set as Default** changes the global `Settings/ZoomDefault.txt` preference. Host state restores each instance’s zoom independently of effect presets.
- Sequencer 1/2/3 colours are global Theme Editor roles; they are independent of sound presets. Gate cells use the Sequencer 1 colour. Envelope detector input and follower/target trace have independent theme roles.
- MIDI Learn: WAVEFORM and USER can be assigned just like other dropdowns. CC values select items across the available list; USER uses the current file list and safely ignores an empty list. Sequence actions run on the message thread even with the editor closed.



### Portable data

The running plugin creates a `Presets/Default/INIT.expansepreset` factory starting point when absent, without replacing an existing INIT. Choose it in the browser to reset the sound. It creates its data directory beside its VST3 file or bundle. The name is derived from the compiled product name: `Expanse_Data`. Settings, Presets, Sequences, Themes and IRs are separate subfolders. `Settings/ActiveTheme.xml` stores the complete last-used global theme; `Settings/Theme.xml` is the explicit default used if no valid active snapshot exists. Load lists named XML files recursively in `Themes`, with nested folder submenus.

If the portable Settings folder cannot be created or is not writable, component themes use `%APPDATA%/Dead Channel Audio/Expanse_Data/Settings` (and its sibling Themes folder) only as a fallback. The build does not create the data directory or install the plugin. Back up the data folder with the plugin.

## Build

The released VST3 does not require a build. This source package is v1.86.0. To compile from source, use the following setup.

Place the project at `_Projects\Expanse` beside `_Projects\_Tools`. Keep the final artwork in `Resources\logo.png` (280 × 43 recommended) and `Resources\background.png` (preferred, 910 × 470 recommended; `background.jpg` remains a fallback) in the project folder. The background is optional; missing or invalid artwork falls back to the surround gradient at the artwork end of THEME. Rebuild after replacing either artwork file. Source-update archives exclude Resources to preserve local artwork.

Save your PHI session before building. Double-click `- Build.bat`; it forcibly closes any running `PolyHostInterface.exe` instance before building, so unsaved host changes may be lost. Close other VST3 hosts normally if they are using Expanse. The script expects:

- CMake at `_Projects\_Tools\cmake\_4.5.1\bin\cmake.exe`
- JUCE 9.0.4 at `_Projects\_Tools\JUCE\_9.0.4`
- Visual Studio Community 2026 x64

The portable binary is written to `dist\Expanse.vst3`. If the build fails, send `Results.log`.

## Testing

After compiling from source, scan the VST3 in your host and verify the following:

- Algorithmic: audition all twelve reverb types and their applicable SPACE profiles. Try varying TIME, SIZE, PRE-DELAY, DIFFUSION and the contextual controls with a short dry note or percussion hit.
- Convolution: load a WAV, adjust the IR controls, allow the edited response to settle, and verify the decay/waveform displays, IR export, live FX and their sequencer targets.
- Hybrid: link both engines, vary the HYBRID balance and switch edit pages without interrupting the active routing.
- Shared controls: check MIX, OUT, Power, SHAPE, ducking, Freeze, parameter resets, automation, MIDI Learn, sequencer modulation and gate routing.
- Presets and settings: check preset and sequence recall, Mix Lock, colour editing and hex paste, theme Save/Save As/Load, GUI zoom and default settings.
- Host operation: compare processing load with the editor open and closed, check multiple instances, reopen the GUI and verify normal host shutdown.

Release history and implementation changes are documented in [Changelog.md](Changelog.md).
