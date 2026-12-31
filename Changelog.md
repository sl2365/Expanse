## v1.86.0 — Template v0.1.91 Envelope follower, direction modes and hard steps (2026-12-31)

- Port the exact shared ENV panel, detector, independent target slots, trigger helpers, direction/mode control and clock logic from Template v0.1.91. Reuse the existing detector-only sidechain bus independently of Ducking; retain Expanse's engine/IR DSP.
- Append eight ENV controls to target choices 73–80. Add independent ENV modulation of implemented effect destinations, retaining the existing 1–72 IDs and host/preset schema completion. Migrate legacy Played direction to Forward + Played; default Normal for missing modes. Save schema 54 and per-instance lower-panel state. Preserve global themes, MIDI mappings and named presets.
- Interpret internal Bypass as Power during sequencer modulation only. Keep Freeze, Shape and Duck Source drag/animation; add ENV power/source drag/animation. Preserve mirrored switch thresholds and bipolar centre detents; use exact shared smooth knob travel and prevent clipped LED halos.
- At zero SQ ATT/REL, or in Step/Env Step with active nonzero target depth, set generic Mix, Output and Bypass ramps directly. Extend Gate times to 0–100 ms and apply exact zero-time pulse edges. Retain product-specific reverb, convolution, Freeze and other intrinsic transitions.
- Standalone regression checks: 786,796 hard-step/Gate cases, 1,260 Power/Bypass cases, plus MIDI phrase, envelope trigger, clock and detector checks passed using the shared math headers. Windows JUCE build, GUI, DAW and live audio verification remain pending.

## v1.85.8 — Build warning fix (2026-12-30)

- Rename local property-set references in the editor to avoid MSVC C4458 shadowing juce::Component::properties. No behavior changes.

## v1.85.7 — Discrete sequencer target animation (2026-12-30)

- ANIM now paints the actual sequenced Freeze and Bypass states, active INT/EXT ducking source and current Shape choice. The Power LED is inverted relative to Bypass. The visual override never changes the underlying button or dropdown values; disabling ANIM or removing modulation restores the saved display. Shape editing controls continue to follow the saved mode.
- Confirmed that all four target values already feed the respective audio processing paths; no DSP changes. Windows build and live host visual/audio verification are pending.

## v1.85.6 — Freeze toggle on press (2026-12-30)

- Freeze in Toggle mode switches immediately on left mouse-down; mouse-up does not toggle it again. Momentary mode retains press/hold/release behavior. Starting a sequencer target drag restores the state from before the press.

## v1.85.5 — Discrete sequencer drag sources (2026-12-30)

- Make Freeze, Bypass and the INT/EXT Ducking Source controls directly draggable into the existing sequencer TARGETS area. The SHAPE and SOURCE headings show the existing `::` drag marker and provide the same gesture. Retain their click and MIDI Learn behavior; releasing a momentary Freeze hold before a drag prevents it staying latched.
- Clarify the target panel's empty-state instruction and README. The four target entries and modulation behavior added in v1.85.4 were present but could not be assigned from these controls by dragging. Windows host gesture and build verification remain pending.

## v1.85.4 — Template v0.1.86 selector, detent and Link parity (2026-12-30)

- Complete older presets from immutable factory defaults when parameters, values, schema or waveform fields are missing; write the complete current state on save. Preserve verified target catalogues from schemas 51 and 52.
- Use Template v0.1.86 centre-detent slider behavior for real signed bipolar controls and encoded MIX/balance knobs; remove the old fixed-radius catch while retaining Shift precision and legal parameter increments.
- Append sequencer targets for Freeze, Bypass, Shape Mode and Ducking Source without renumbering previous choices. Mirror binary and choice response across positive and negative steps, and test thresholds against the visible shaped sequence before target depth.
- Match the Template circular 18 px Link button artwork and circular hit/MIDI Learn outline. Give the compact 16 px radio rows one pixel of glow clearance above and below while preserving their centres.
- Standalone selector, preset completion and centre-detent checks passed. Windows JUCE build and PHI visual/audio testing are pending.

## v1.85.3 — Complete global theme (2026-12-16)

- Match Simulant's shared theme store: all Expanse instances use one live palette, and editor changes refresh other open instances. Atomically store the complete last-used palette, THEME knob position, Hide Bar and named-theme association in `Settings/ActiveTheme.xml`; poll for changes made by another host process. Flush pending edits when an editor closes.
- Load the active snapshot on startup, falling back to the explicit `Settings/Theme.xml` default. Named themes remain independent and are only overwritten by explicit Save. Missing colours/options in an older theme use Expanse factory values. Legacy `Settings.ini` ThemePercent/HideBar fields no longer override the active theme; the INI retains view preferences only. No DSP or sound-preset changes. Windows build and PHI multi-instance/restart verification pending.

## v1.85.2 — Remember Hide Bar between sessions (2026-12-16)

- Store the live Hide Bar choice in the existing portable `Settings/Settings.ini` immediately when it changes. Restore it when the editor opens, while retaining Hide Bar in saved XML themes and keeping it independent of effect presets and DAW sound state. An existing Settings.ini without HideBar leaves the loaded default theme setting intact. Windows build and PHI restart behaviour remain to be confirmed.

## v1.85.1 — Build correction (2026-12-16)

- Restore the APVTS listener inheritance and Freeze parameter callback omitted in the initial v1.85.0 merge. This resolves the reported C2664 listener registration/removal errors and retains Freeze generation updates. Rename the Theme XML parse result to remove the reported C4457 warning. Windows rebuild remains to be confirmed.

## v1.85.0 — Template v0.1.80 sequencer, Gate and theme (2026-12-16)

- Port the exact shared three-bank 32-step sequencer and independent Gate controls, Phase/Depth target dials, exclusive target ownership, Gate envelope routes and compatible state loading from Template v0.1.80. Keep Expanse's existing 54 destination choices stable; append bank and Gate choices 55–68. Existing DSP and IR paths remain product-specific.
- Match the Template dropdown chevrons and sequencer visual states. Replace three-stage theme blending with the shared artwork-to-two-colour gradient; keep a full-opacity outline-free bar with an independent Hide Bar checkbox. Store Hide Bar and the THEME knob setting in theme XML. Prefer `Resources/background.png` with the original JPEG as fallback.
- Create `Presets/Default/INIT.expansepreset` from factory state when missing; never overwrite an existing INIT. Continue using the updated Expanse README layout.
- Source integration and static checks performed; Windows/JUCE build, host visuals and audio listening remain unverified.

## v1.84.4 — Factory theme gradient (2026-12-12)

- Set Right gradient top / colour bar to #61666D and Right gradient bottom to #45494E. Both are exact independent RGB endpoints. Preserve all other palette roles, theme settings, saved custom palettes and DSP. Windows build and host visuals remain unverified.

## v1.84.3 — Internal gain and equal-power MIX (2026-12-12)

- Remove the redundant shared wet limiter so fixed 4 dB wet calibration is no longer cancelled by gain recovery. Keep the gain after existing engine/FX/Shape protection, outside feedback. Raise the algorithmic dynamic excitation threshold to 0.78–1.5; preserve static feedback-loss compensation and existing engine peak guards. Use equal-power dry/wet mixing, with original endpoints, OUT default at unity, unchanged stored parameter values and unchanged Hybrid balance. Standalone C++17 warning-as-error tests passed: 144 paired algorithmic scenarios at 44.1, 48, 96 and 192 kHz (all twelve engines; one profile each, including Cave and Strings), 10,001 equal-power checks, fixed wet calibration and retained convolution/algorithmic protection checks. Median centre-MIX increase was 3.01 dB. Nine tested wet peaks exceeded unity, with maximum 1.2362 (+1.84 dBFS); no final full-scale limiter is imposed, so reduce OUT if necessary. Windows build, actual convolution FFT, host levels and listening remain unverified.

## v1.84.2 — Internal wet output calibration (2026-12-12)

- Restore OUT default/reset to 0 dB; apply 4 dB internal calibration to the shared wet path after Shape and before Duck and MIX, outside feedback. Reuse stereo-linked 0.78 peak protection and 120 ms recovery. All modes benefit; loud peaks may receive less boost. Dry-only and bypass remain unchanged, as do saved parameter values, IR export and graph measurements. Standalone C++17 checks at four sample rates passed: 400,000 shared stereo peak cases and 800,000 existing convolution/FX stereo equality comparisons; gain, linked recovery and non-finite handling checked. Windows build and host listening remain unverified.

## v1.84.1 — Default output level (2026-12-12)

- Raise the OUT factory default and Init reset to 4 dB (approximately 1.585x linear gain). Retain unity at 0 dB, existing saved output settings, range, centre detent, smoothing and all reverb DSP. Allow sufficient output headroom. Windows build and host listening remain unverified.

## v1.84.0 — Sequencer wheel direction correction (2026-12-12)

- Correct Unipolar - step scrolling so up moves the visible bar edge up and down moves it down, consistent with Unipolar + and Bipolar. Preserve Shift fine adjustment, stored step format, all other controls and DSP. Host interaction verification outstanding.

## v1.83.14 — DEPTH/OFFSET one-pixel alignment correction (2026-12-12)

- Lower both DEPTH and OFFSET headings and rotaries by 1 design pixel. Preserve dimensions, 68 px spacing and all other behaviour. Host visual verification outstanding.

## v1.83.13 — DEPTH/OFFSET optical alignment (2026-12-12)

- Raise both sequencer DEPTH and OFFSET headings and rotaries by 2 design pixels to improve alignment with ON. Preserve 68 px row spacing, control sizes and all other layout and behaviour. Windows/host visual verification outstanding.

## v1.83.12 — Sequencer depth, alignment and MIDI cursor (2026-12-12)

- Positive DEPTH interpolates every step toward its full-scale endpoint, including zero steps, without changing stored steps. Zero and negative behaviour is retained; existing positive settings intentionally change.
- Align DEPTH and OFFSET 6 px lower with the sequencer ON label, keeping their spacing.
- Resolve the MIDI Learn cursor dynamically using the actual target outline and refresh it when targets change; preserve assignment and click behaviour.
- Use the identical shared Template preset/header layout helper, including the preset-browser MIX slot. Use Template native painting for non-draggable top-bar captions. No changes to other header controls or existing preset-panel bounds.
- Windows build and host UI verification outstanding.

## v1.83.11 — Shared interface, per-instance MIDI and depth expansion (2026-12-12)

- Positive sequencer DEPTH now smoothly expands intermediate magnitudes even with full-range waveforms, without rewriting step values. Centre and negative settings preserve existing arithmetic. Existing positive DEPTH settings intentionally change their modulation shape.
- Match Template v0.1.52 preset/header geometry, top-bar knob radius, 24 px bypass circle and hit test, 0% centre readouts and MIDI Learn hover cursor. Port host-instance-only MIDI maps, ignore global INI, and preserve Expanse Freeze expiry polling. Existing browser panel and SEQ geometry already match.
- Windows compilation and actual host interactions remain unverified.

## v1.83.10 — Sequencer Depth/Offset readouts (2026-12-11)

- Display DEPTH and OFFSET as signed percentages with exactly one decimal place, including during Shift fine adjustment. Match GUI and host parameter formatting; no explicit positive sign. Widen the text area while retaining rotary size and centre. Existing parameter IDs, resolution, Shift gestures, DSP and presets remain unchanged. Source and ZIP checks only; Windows build and visual confirmation outstanding.

## v1.83.9 — Shared precision controls and header alignment (2026-12-11)

- Add Shift+drag and Shift+scroll precision to plugin rotaries, sequence steps and individual target depths, with one-fifth sensitivity and unchanged parameter resolution. Latch drag precision at mouse-down; retain ordinary editing, saved resets and native host gestures.
- Move THEME and browser MIX 10 px right; BYPASS and version 5 px right. Trim the centred header knob label margins to avoid overlap.
- Use the shared CMake 4.5.1 executable. Retain JUCE and the existing build workflow.
- Existing sequencer interface, ONCE, MIDI Learn, DSP, automation mappings and presets unchanged. Windows build and host checks outstanding.

## v1.83.8 — Bipolar value formatting (2026-12-11)

- Remove explicit plus signs from positive bipolar knob readouts, retaining negative signs, precision, units and existing input parsing. No parameter, DSP, layout or preset changes. Source comparison and ZIP checks only; Windows build and visual confirmation remain outstanding.

## v1.83.7 — Independent branch feedback (2026-12-10)

- Add independent Algorithmic and Convolution FDBK controls below HYBRID, 0–100%, default 0%. Each branch recirculates its own wet signal via a 40 ms return, smoothed gain and stereo-linked bounded return before global processing. Convolution crossfades share the same return; no kernel rebuild is required. Inactive branches reset their return history. Append parameters and sequencer targets 53–54; preserve previous stored IDs and schema 51. Missing feedback controls default to zero. Graphs and export exclude live feedback. Normalised target-selector automation may need adjustment. Resources excluded.

- Standalone C++17 warning-as-error validation at 44.1/48/96/192 kHz: 72 cases, including 48 engine renders, 12,167,200 exact channel comparisons (neutral algorithmic or per-sample vs chunked feedback return), and 5,473,440 finite enhanced algorithmic frames. Actual JUCE convolution FFT, Windows build, GUI and listening remain unverified.

## v1.83.6 — 2026-12-10

- Fix MIDI Learn overlay grouping: header SEQ power and panel ON have separate outlines and hit areas, sharing one MIDI parameter and CC assignment. Preserve grouped radio/nudge targets. Reduce SEQ width from 52 to 46 px, retaining the 8 px LED, right edge and adjacent button gaps. GUI only; Windows build and host interaction remain unverified.

## v1.83.5 — 2026-12-10

- Move the independent green header SEQ power LED to the left of the text and reduce its diameter from 10 to 8 px. Preserve button size, hit area size, adjacent spacing, panel ON LED and all sequencer behaviour including ONCE. GUI only; Windows compilation and visual confirmation remain outstanding.

## v1.83.4 — 2026-12-10

- Add scroll editing and live step-value help, arrow cursor, signed MIX display, green SEQ power LED in header and panel, orange HOST SYNC, small bipolar Depth/Offset knobs, and note-triggered ONCE direction.
- Sort visible direction choices without changing existing stored choice IDs.
- Sort SHAPE menu without renumbering choices, set DAMP factory default to zero, match HYBRID rotary arc to its blue indicator, and compact WAV filename and export controls.

## v1.83.3 — Contour and rotary control refinement (2026-12-10)

- Add global Contour SHAPE with contextual SH CURVE (0–100%, neutral 50%) and SH GAIN (−12 to +6 dB, neutral 0 dB), reusing the existing two rightmost SHAPE slots. Smooth, onset-driven wet envelope outside feedback; duration follows nominal Algorithmic TIME + PRE-DLY, edited IR length, or Hybrid balance. Sharp attenuates the tail; soft adds a bounded lift before returning to unity. Stereo-linked protection limits contour-induced peaks. Natural and all existing shapes retain their previous DSP. Both controls are saved, automatable, MIDI-learnable and sequencer targets; append target choices 51 and 52 and SHAPE choice index 5 without renumbering existing values. Neutral defaults inserted for older released states (schema 51). Normalised graph includes Contour curvature; absolute gain is not plotted. Overlapping input tails are shaped together, not independently.
- Replace aggressive power-skew mapping for TIME, FRZ TIME and both LO CUT knobs with continuous offset-logarithmic travel. First increments occupy approximately 0.48%, 2.12% and 0.78% of the respective dial travel. Preserve real units, saved values, parameter IDs, and INF/Off meanings. Existing normalised host automation and sequencer sweeps may behave differently for remapped parameters; added SHAPE and target choices can change normalised choice automation.
- Algorithmic HI CUT above LO CUT; HI TIME above LO TIME. Reverse both LO CUT indicator arcs. Centre-origin indicators for Algorithmic WIDTH/LO TIME/HI TIME, Convolution CURVE/STRETCH/PITCH/WIDTH/LO EQ/HI EQ, header BLEND, HYBRID and both ELY/LT knobs. BLEND/HYBRID/ELY/LT display and accept −100% to +100%, while retaining the stored 0–100 range. Both ELY/LT factory defaults centre at 0% displayed (existing saved values untouched). Preserve all other positions and knob geometry.

## v1.83.2 — Freeze control alignment (2026-12-09)

- Swap FRZ BUF and FRZ TIME in the fourth FX column so SYNC sits directly below FRZ TIME. All other geometry, DSP, sequencing, automation and presets unchanged.

## v1.83.1 — Freeze buffer and tempo sync (2026-12-09)

- Move global FRZ TIME from beneath HYBRID into a fourth FX column, above FRZ BUF; retain the existing six FX positions in their original order (tighter 62 px column pitch, unchanged knob sizes/row heights). Add a small SYNC LED below FRZ BUF. The remaining DUCK and main-panel geometry is unchanged.
- FRZ TIME retains 0.1–30 s and INF (default). With SYNC enabled, the same saved parameter selects exact musical note lengths from 1/32 to eight bars, including INF. The hold clock integrates host-tempo beats from actual capture and uses host time signature for bars; fallback 120 BPM/4/4. Tempo sync is independent of sequencer sync. Switching SYNC reinterprets the same saved knob position. Timing is not quantised to the next beat or bar boundary.
- FRZ BUF controls the active captured loop window from 20–1,000 ms, independent of SYNC. Retain the original one-second capture for real-time expansion and preserve the exact default audio at 1,000 ms. Shorter windows use proportionate seam overlap; 10 ms complementary crossfades between two read cursors smooth rapid length changes. No new audio-thread allocations or changes to the reverb engines, IR processing, or global character FX.
- Append `wetFreezeBuffer` and `wetFreezeSync` host parameters and Freeze Buffer sequencer target 50; retain target 49 and schema 51. Both knobs support MIDI Learn, automation, presets and sequencing; SYNC supports MIDI Learn, automation and presets. Existing presets get 1,000 ms/SYNC off defaults. Host automation of normalised sequencer target selectors may need adjustment due to the appended choice. Resources excluded.
- Standalone C++17 warning-as-error tests at 44.1, 48, 96 and 192 kHz: 1,520,400 exact baseline stereo sample comparisons, 84 duration tests (including eight bars, non-4/4 and tempo changes) and 24 loop-length/resize cases passed. Windows JUCE/VST3 compilation, actual host routing/automation, visual appearance and subjective audibility remain unverified.

## v1.83.0 — Global Freeze duration (2026-12-09)

- Add global FRZ TIME beneath HYBRID on both engine edit pages, using identical compact geometry. 0 = INF (default), 0.1–30 s in 0.1 s steps, skew centre 3 s. Append host parameter `wetFreezeTime` and sequencer target 49; schema 51 and previous target IDs unchanged. Restore missing parameter to INF for released presets. Duration counts from successful capture, not from arming; live sequencer/automation changes adjust the maximum elapsed hold. Manual release can stop sooner in either gesture mode. Existing one-second capture, seam and 50 ms fade remain unchanged. Sample-clocked expiry latches until request changes; a generation-tagged acknowledgement via existing processor timer clears the Freeze switch off the audio thread, including with editor closed. No new audio allocations or convolution/algorithmic DSP changes. Host may override the switch through automation. Standalone C++17 warning-as-error tests passed at 44.1, 48, 96 and 192 kHz: 24 finite duration, dynamic change and manual release scenarios; 1,520,400 exact stereo comparisons for INF. The added sequencer choice preserves stored choice indices, but host automation using normalised target-selector values may need adjustment. Windows build, host automation and on-screen behaviour remain unverified. Resources excluded.

## v1.82.9 — Convolution control layout (2026-12-09)

- Reorder the Convolution main dial grid: START | ATTACK | LENGTH | PRE-DLY | PITCH | DENS | LO CUT | HI EQ | SH TIME above CURVE | RELEASE | STRETCH | ELY/LT | WIDTH | DIFF | HI CUT | LO EQ | SH REL. Retain the reserved Hybrid balance column, 55 px pitch, existing dial dimensions and shared SHAPE column. GUI-only change; all DSP, parameter IDs, presets, graph/worker behaviour and Template unchanged. Static index/layout and archive checks passed; Windows compilation and actual host visuals remain unverified. Resources excluded.

## v1.82.8 — Convolution workload and click mitigation (2026-12-09)

- Pace background Convolution IR work using the measured elapsed render/build time: retain the existing 100 ms poll for inexpensive edits, use a 100–750 ms adaptive cooldown for expensive work, and defer further automatic IR work while a ready kernel or active 250 ms wet crossfade is awaiting/advancing through audio processing. Lock-free handoff activity markers are updated at transition boundaries and once per processed transition chunk; no per-sample atomic increment, locks, or allocations added. If callbacks stop making progress for 500 ms, allow work again so stopped transports do not block editing. Explicit new-file and export requests remain serviced independently. Recheck the latest fixed edit before starting FFT preparation; retain a superseded measurement for display/reuse instead of building an already-outdated kernel. Preserve the exact edited IR samples, full-resolution graph, gain protection, partition settings, 250 ms crossfade arithmetic, and all live FX.
- Restrict Convolution graph invalidation to the same scaled 250 × 170 px panel used by the Algorithmic graph; skip redundant full-editor repaint and skip graph painting while hidden. Labels retain normal component repainting. Continuous previews remain available while dragging; expensive edits can update less frequently and final audio adoption can take longer. No GUI geometry, parameter IDs, presets, algorithmic tank DSP, IR export or Template changes.
- Standalone C++17 warning-as-error tests: 15 scheduling/handoff cases, 128 transition scenarios (3,040,800 stereo sample pairs), concurrent 30,000-publication stress, ASan/UBSan on the scheduling/handoff tests, 144 exact baseline edited-IR render hashes, 624 timing/balance/bounded edit cases and 100 global FX cases (2,850,750 stereo sample pairs) passed. Actual JUCE FFT processing, Windows VST3 compilation, host CPU and crackle resolution remain unverified. This targets plausible workload spikes; the precise cause of the reported clicks has not been confirmed. Resources excluded.

## v1.82.7 — Convolution timing control alignment (2026-12-09)

- Move the Convolution PRE-DLY/ELY/LT column between ATTACK/RELEASE and PITCH/STRETCH; START/LENGTH and ATTACK/RELEASE move one column left. Preserve all remaining column positions, dial dimensions, headings and shared SHAPE geometry. GUI-only layout change; no DSP, parameter, preset or Template changes. Static layout and ZIP checks passed; Windows compilation and visual verification remain outstanding. Resources excluded.

## v1.82.6 — Convolution timing and global FX (2026-12-09)

- Add Convolution PRE-DLY (0–500 ms, default 0) and ELY/LT (0–100%, default 50) as fixed worker-side IR edits. PRE-DLY pads the edited response with leading silence within the existing memory budget. ELY/LT uses a linked onset estimate and smooth early/late transition centred at up to 80 ms; shorter IRs use a proportional split. Both are included in graph measurement and WAV export, with neutral settings sample-exact. They support presets, automation and MIDI Learn, not sequencer modulation. Append both host parameters, preserve existing IDs/target order and schema 51, and supply missing defaults for released presets.
- Make the six existing live FX global after engine-specific calibration and Hybrid balance, before Freeze, SHAPE, DUCK and MIX/OUT. A single shared instance processes the combined wet signal, including on both standalone engines. Preserve live FX parameter IDs/target choices and exact neutral bypass; use a unity-gain stereo-linked peak safeguard when effects are active. Existing non-neutral FX presets may sound different because the effects now operate on the combined calibrated wet signal. WAV export still renders a static convolution-only snapshot, not a Hybrid render. Algorithmic tank DSP unchanged.
- Use eight Convolution grid columns, matching Algorithmic; PRE-DLY above ELY/LT in the first available column, preserve SH TIME/SH REL positions. FX button available on all engine pages, DUCK/FX/Designer mutually exclusive; Designer button follows FX. Reduce DUCK width from 36 to 30 px without changing the 20 × 20 px aspect-preserving icon renderer or button height. Preserve aligned FX/DUCK knobs. Suspend graph work while FX is open. No Template change.
- Standalone C++17 warnings-as-errors tests: 144 baseline/candidate IR renders produced identical hashes at neutral new settings; 624 timing, early/late and bounded-length cases across six source rates passed. 100 shared FX signal scenarios at four sample rates and five simulated blend positions passed (2,850,750 stereo sample pairs); neutral bypass exact. Actual JUCE host routing, kernel preparation, Windows build, GUI and listening remain unverified. Resources excluded.

## v1.82.5 — Smooth convolution edits and FX alignment (2026-12-09)

- Replace the fade-through-dry on settled fixed IR edits with a 250 ms complementary smoothstep wet-to-wet crossfade between the old and new prepared kernels within the same file/host generation. Both receive the same gated input during the transition; mix before the existing live chorus/character, calibration/peak protection, Hybrid balance, Freeze, SHAPE, DUCK and MIX/OUT. Preserve the algorithmic branch of Hybrid and do not reset common wet processing during an edit. The outgoing convolution history fades naturally over the transition; the incoming engine starts with empty history, so long tails/leading silence can still cause a gradual level change. File changes, engine changes and unavailable IRs retain the existing routing fade.
- At most two convolution kernels process simultaneously; newer prepared edits wait in the existing replaceable ready slot until the transition finishes. Worker-side preparation and destruction remain off audio, with a lock-free handoff and reserved retirement slot. Cancel the crossfade on sleep, host bypass, release or prepare. Temporary dual FFT processing during the transition may increase CPU use; no extra per-sample work in the settled convolution DSP path. No changes to IR editing, export, graph measurements, normalisation, parameter IDs, state schema or algorithmic engines.
- Align all six FX knobs with the DUCK grid: headings at y=67 and y=138 (22 px upward), matching centre positions x=61/143/225 and 82 px cells. Preserve CHORUS/RATE/LO-FI above DRIVE/DEPTH/BITS, original dial size, DUCK layout and buttons. No Template change.
- Actual standalone C++17 handoff tests with mock kernels passed 128 transition scenarios, 3,040,800 stereo sample pairs and concurrent 30,000-publication stress; exact endpoints, bounded blend, no mock kernel construction/destruction on audio, cancellation, generation mismatch and latest-edit replacement verified. GCC warnings-as-errors and ASan/UBSan passed. Real JUCE FFT processing, Windows VST3 compilation, audible transition quality, host CPU and GUI remain unverified. Resources excluded.

## v1.82.4 — Unified Convolution FX (2026-12-09)

- Remove the IR/LIVE selector and host parameter `irChorusMode`; reserve its internal array index only to keep all remaining parameter/target mappings unchanged. Released schema 51 presets/host states retain all other values; ignore the retired mode, so previously baked IR FX now play live and may sound different. Retain original LIVE chorus/character DSP, wet calibration, fixed IR edits and all twelve algorithmic engines. All six FX knobs stay editable, including RATE/DEPTH at zero chorus, and remain sequencer targets. Kernel preparation and graph measurements exclude live FX, so adjusting them cannot request a new IR kernel.
- Replace FX display radio with the standard theme-aware 26 × 26 text toggle at (320, 200), immediately beside DUCK. DECAY/WAVEFORMS remain the display radios. FX and DUCK are mutually exclusive; closing either returns the selected graph. FX knob order: CHORUS/RATE/LO-FI over DRIVE/DEPTH/BITS. Keep other control positions unchanged.
- WAV export snapshots the prepared fixed edits and current base FX settings separately. Render the six effects offline with the same LiveChorus/LiveCharacter classes, peak-relative input reference and deterministic silence pre-roll. Preserve edited duration and exact neutral samples; chorus can expand a non-silent mono IR to stereo. Export is a static approximation, not a capture of the evolving sequencer or nonlinear live processing of arbitrary input. No double application in the live kernel, no audio-thread allocations added. Existing WAV import, graph scheduling and level safeguards unchanged.
- Standalone C++17 warning-as-error comparisons passed: 288 exact edited-IR hashes against v1.82.3 LIVE across six source rates, 1,440 deterministic FX export cases (finite samples and valid WAV size), 24 control-response comparisons, and neutral export equivalence. Actual JUCE worker integration, Windows VST3 build, DAW routing/automation, visual fit and subjective listening remain unverified. Resources excluded.

## v1.82.3 — Convolution FX layout and stronger IR enhancement (2026-12-09)

- Replace the ENHANCE display with FX. Move CHORUS/RATE/DEPTH and DRIVE/LO-FI/BITS into a three-column left panel; move DIFF/DENS into the main fixed IR grid. Arrange the fourteen fixed IR dials in seven 63 px columns; use the exact Algorithmic SH TIME/SH REL positions and centre REVERSE/IR status in the footer. Keep FX MODE beneath HYBRID so it remains visible in every Convolution view. Preserve standard font/label geometry, radio styling, graph and DUCK exclusivity, and preset-browser visibility.
- All six FX controls work in IR and LIVE; IR bakes the effects into the edited impulse response, LIVE processes the wet signal and alone supports sequencer modulation of those targets. In IR mode disable/dim RATE and DEPTH when CHORUS is zero and RATE when DEPTH is zero; LIVE remains editable for sequencing. Preserve existing SHAPE-dependent dimming.
- Strengthen DIFF from four to six allpass stages with longer delays (3.7–47.9 ms), and DENS from five to seven signed two-tap stages (up to 128 taps, 3.1–47.3 ms), with greater maximum delayed contribution. Short IRs scale the delays to fit; retain duration, channel count, end taper, energy correction and exact neutral bypass. Enhancements remain fixed worker-side IR edits in both FX modes; no audio-thread changes, parameter/schema changes or additional targets. Existing nonzero DIFF/DENS settings will sound different.
- Standalone C++17 warning-as-error tests of the actual IR edit pipeline with a mock buffer passed 1,536 IR/LIVE cases across six sample rates (8–384 kHz), mono/stereo, impulses, sparse reflections, decaying noise and short IRs, and sixteen control combinations. Neutral samples remain exact and fixed enhancement is identical in both FX modes with other FX neutral. For a 400 ms single impulse at 48 kHz, max DIFF energy centroid shifts from 24.0 to 131.6 ms, max DENS from 13.0 to 65.6 ms; these are not subjective audibility measurements. Full Windows VST3 build, actual host layout, audible convolution playback and CPU remain unverified. Resources excluded.

## v1.82.2 — Optional convolution diffusion and density (2026-12-09)

- Add optional Convolution IR DIFF and DENS (0–100%, default 0%) in a new ENHANCE radio view of the left panel, preserving the existing main grid and DUCK panel. DIFF uses four short allpass stages, DENS five cascaded sparse signed FIR stages (up to 32 taps), with slightly different stereo timings, bounded end taper and linked energy correction. Both operate on the existing worker after pitch/stretch/reverse and before tone, modulation, character and final envelope; no new per-sample live DSP or kernel duration/channel expansion. Zero settings return immediately with exact legacy samples. The edits are included in graphs and WAV export. DECAY/WAVEFORMS retain continuous previews; ENHANCE hides the graph, so kernel preparation waits for settled controls as usual.
- Append `irDiffusion` and `irDensity` after all existing host parameters, retain schema 51 and insert neutral defaults in older released presets/host states. Both use standard dial, reset, automation and MIDI Learn wiring; no new sequencer targets or randomisation. Existing level protection, twelve algorithmic engines, live effects and loader scheduling unchanged.
- Standalone C++17 warning-as-error tests passed 960 combinations of six rates (8–384 kHz), mono/stereo, five input cases and four positions of each control; ASan/UBSan passed. Eight mock-JUCE worker comparisons with v1.82.1 produced identical neutral IR/decay hashes. New mock-JUCE worker test passed enhancement preview, combined edit, final graph, exact exported IR samples and hidden-view neutral reset. Real JUCE convolution playback, Windows compilation, actual GUI layout, host automation/MIDI and subjective sound/CPU remain unverified. Resources excluded.

## v1.82.1 — Convolution wet-level calibration and peak protection (2026-12-09)

- Retain JUCE energy normalisation and apply a +6.02 dB (2x) wet calibration to the convolution branch after LIVE effects and before Hybrid balance and common wet processing. New independent stereo-linked 0.78 peak safeguard with immediate gain reduction and 120 ms exponential recovery, no sample-loop allocations, no input-referenced tank attenuation. Reset with convolution lifecycle. This changes the playback level of existing Convolution and Hybrid presets, not their schema, underlying IR, graph, exported WAV or decay timing. MIX and OUT remain freely adjustable; protection is not a final-output clipping guarantee. All twelve algorithmic engines and GUI remain unchanged.
- Standalone C++17 warning-as-error level-control tests passed 32 signal scenarios (6,081,600 stereo sample pairs) across 44.1/48/96/192 kHz, including silence, low-level exact 2x gain, large/invalid samples, linked stereo gain, ceiling and recovery/reset checks. ASan/UBSan passed. Existing mock-JUCE IR worker regression passed eight continuous previews, matching settled graph, blend reversal/export, hidden graph and file replacement. These do not exercise the actual JUCE convolution FFT or VST3 processing; Windows build, PHI audition and CPU/dropout behaviour remain unverified. Resources excluded. Next consider optional diffusion/density only after auditioning this level calibration; preserve original IR character.

## v1.82.0 — Live convolution graph (2026-12-09)

- Add live Convolution and Hybrid/Convolution DECAY and WAVEFORMS updates while controls move. The existing low-priority IR worker polls at 100 ms intervals and measures the latest full-resolution edit without FFT preparation or audio-kernel publication. Display-only status is separate from the prepared kernel, with a Preview indication and export disabled until the final edit is prepared. Reuse the last matching measured samples for settled kernel preparation; no duplicate edit transform in that case. Coalesce changes, preserve the existing two-stable-poll kernel commit and stale-kernel rejection, and stop requesting previews while the graph is hidden or the editor closed. Long IRs and expensive transforms may take longer; 10 Hz is a request ceiling, not a guaranteed display rate. The audio algorithm, IR editing arithmetic, normalisation, partitioning, live FX and all twelve algorithmic engines are unchanged.
- Standalone C++17 warning-as-error worker harness using mock JUCE file/buffer/convolution classes and the actual IR decoder, transform, graph and loader code passed eight consecutive previews without intermediate kernel preparation, matching final preview/settled graph, returning to the prepared blend and exporting, hidden-graph commit and file replacement during preview. Eight baseline/candidate initial-kernel input sample and decay hashes match exactly across varied IR transformations. Real JUCE FFT, Windows VST3 compilation, PHI responsiveness and CPU/dropout behaviour remain unverified. Resources excluded.

## v1.81.7 — Live response graph and Designer/Resonator refinement (2026-12-09)

- Restore live algorithmic graph updates during knob movement, up to ten requests per second (immediate on type/profile changes), with previews at up to 32 kHz and a final host-rate render. Cache separate preview and full-rate selected-engine instances to avoid repeated rate-dependent allocations; retain background priority, denormal protection, yielding and hidden-graph cancellation. The graph is an asynchronous measured impulse response, so long decays can still take longer to draw. Convolution graph continues to represent the prepared IR; no changes to IR kernel scheduling.
- Refine Designer and Resonator, completing the twelve-type voicing pass. Designer gains wider centre-preserving SIZE geometry, size-dependent input/output scattering, richer intermediate density and reduced damping; preserve GEOM, COUPLE, ER SHP, ER WID, COLOUR and DISP ranges and topology. Use loss-dependent excitation, adaptive excitation and stereo-linked wet peak safeguard. Resonator retains modal ratios and base tuning sweep, uses expanded spatial reflection/body geometry and diffusion; non-Strings modes gain input scattering and brighter decay. Strings preserves original modal damping and tuning and centre-size body timings; no additional input scattering in Strings. Modest wet trim and existing adaptive excitation/peak protection apply to all four Resonator profiles. Very small spaces can remain quieter to control resonance. All other ten engines, GUI geometry, parameters, preset schema and Convolution audio are unchanged.
- Standalone C++17 warning-as-error checks and 248 paired render scenarios across 44.1/48/96/192 kHz passed, including 208 revised-engine scenarios (48 contextual endpoint renders) and 40 exact unchanged-engine render hashes. Maximum tested revised wet peak 0.780000031 (rounding); at 48 kHz SIZE 50/TIME 2 s, total impulse energy increased 1.35–3.50 dB and late energy increased 2.61–5.11 dB. Worker continuous-preview, full-rate repeat, cancellation and type-change tests passed. These are standalone measurements, not confirmation of subjective sound, GUI responsiveness, crackle resolution or Windows VST3 build. Resources excluded.

## v1.81.6 — Background workload and header alignment (2026-12-09)

- User approves the sound of v1.81.5 but reports intermittent random crackles across modes. Prioritize diagnosing shared realtime/GUI workload before further Designer/Resonator voicing. Decay graph renders only after five unchanged 30 Hz timer ticks, at the actual response rate, retaining the previous graph while controls move. Cancel superseded requests and prepare only the selected engine for offline measurement; keep all-engine preparation for the live path. Private response and convolution worker threads use below-normal Windows priority and x64 denormal protection; the graph yields briefly after 8 ms work bursts. No live DSP algorithm, gain, parameter, preset schema or processor changes. Graph may update later after edits. This addresses a plausible CPU-spike source, not a reproduced host crackle or a confirmed fix.
- Move ALGORITHMIC, CONVOLUTION and HYBRID MODE group +8 design px (x=226, width=96 to preserve right edge at 322); Hybrid connecting line follows radio bounds. Preserve logo size, radio styling and row positions. Move Freeze button and M/T toggle including LED -5 px (x=574 and 603), keeping their original size, spacing and colour. Adjacent controls unchanged.
- Standalone baseline/candidate comparisons: 48 identical live render hashes and 48 identical graph response hashes across all twelve algorithms and 44.1/48/96/192 kHz, including selected-engine comparison and graph cancel/restart. Windows build, actual DAW crackle diagnosis, CPU/dropout testing and GUI appearance remain unverified. Resources excluded. If crackles remain, compare editor closed vs open at unchanged settings and try a larger audio buffer, then inspect the shared live processing path. Next voicing stage remains Designer and Resonator; preserve Strings character.

## v1.81.5 — Ambience, Granular and Spring sound refinement (2026-12-09)

- Refine Ambience, Granular and Spring across their twelve existing SPACE profiles. User approves v1.81.4; keep the seven already refined engines, Designer, Resonator and Convolution unchanged. Use the centre-preserving 0.15–2.5x SIZE scale and size-dependent non-feedback diffusion. Expand prepared buffers to cover the larger paths and granular history; preserve existing named voicings, grain duration/scatter controls, spring tension and dispersion. Add shared late-input scattering, richer intermediate damping/density, revised wet calibration, loss-dependent excitation and the existing stereo-linked adaptive excitation/0.78 peak safeguard. Ambience uses a gentler loss threshold to retain compact long tails; Granular uses a smoothstep-shaped grain window and stereo width compensation. Spring retains independent dispersive feedback paths. No new sample-loop allocations or parameter/state/GUI changes.
- Standalone C++17 -Wall -Wextra -Wshadow -Werror builds passed for baseline and candidate. 336 final impulse, sustained sine and extreme-automation scenarios across 44.1/48/96/192 kHz; all finite, maximum tested wet peak 0.77999997139. 84 paired 48 kHz baseline comparisons: at SIZE 50 and TIME 2 s, total energy rises 0.80–4.38 dB; late energy after 0.5 s rises 3.64–7.87 dB across the twelve profiles. At TIME 8 s, total energy rises 0.55–4.89 dB. Early-only energy-centroid SIZE 100/0 ratios at TIME 0.25 s: Ambience 3.79–6.21, Granular 14.79–15.77, Spring 3.63–6.70. 64 additional min/max contextual control comparisons (G SIZE, SCAT, TENS, DISP, all profiles and rates) passed finite and normalized difference tests. Final harnesses flush denormals as the plugin does. These tests measure standalone DSP, not perceived loudness or final host peak level; Windows compilation, listening, host CPU/memory and long-duration stability remain unverified. Resources excluded. Next stage: Designer and Resonator, preserving the approved Strings character.

## v1.81.4 — Vintage, Cloud and Shimmer sound refinement (2026-12-09)

- Refine Vintage, Cloud and Shimmer only, across twelve existing SPACE profiles. User confirms v1.81.3 acoustic level balance is much better after checking Algorithmic mode and Natural shape. Keep Room, Hall, Chamber and Plate exactly unchanged; defer Ambience, Designer, Granular, Resonator and Spring to later stages.
- Use centre-preserving 0.15–2.5x SIZE geometry, size-scaled late-input and non-feedback diffusion, four additional decorrelated input allpasses per channel, stronger intermediate density and less aggressive intermediate damping. Preserve each engine topology, named voicings, Shimmer pitch network and Cloud's fixed in-loop diffusion timings. Expand delay allocations in prepare only; bound Cloud's modulated tap reads to positive delay with limited excursion at small SIZE. Increase wet calibration and selectively adjust low-level profiles (Vintage Digital and Cloud Space); retain Cloud's energy compensation with a higher floor and width compensation. Reuse v1.81.3 level management with adaptive excitation and stereo-linked 0.78 peak ceiling, plus loss compensation for Vintage/Shimmer. No additional per-sample transcendental functions or allocations. Peak protection is before later effects, MIX and OUT, not a final clipping guarantee.
- Standalone C++17 -Wall -Wextra -Wshadow -Werror compilation passed. 408 completed final scenarios: 360 impulse/sustained tone/noise and automation renders at 44.1/48 kHz, plus 48 shorter extreme automation renders at 96/192 kHz. All finite, maximum measured wet peak 0.780000031 (float rounding). Full high-rate sustained matrix timed out and remains incomplete. 108 paired 48 kHz comparisons with v1.81.3: at SIZE 50, TIME 2 s, all 12 profiles gain total impulse energy (0.95–5.44 dB); late energy after 0.5 s rises 0.79–11.47 dB. At TIME 0.25 s, early energy-centroid timing ratio SIZE 100/0 spans 2.65–6.57. These are numerical tests, not perceived loudness or verified final host output. Windows compilation, listening, host CPU and memory remain outstanding. Existing parameter IDs/schema and GUI unchanged; Resources excluded.

## v1.81.3 — Acoustic wet-level rebalance (2026-12-09)

- Restore acoustic wet calibration from 2.5 to 3.15 (+2.01 dB), restore the original SPACE wet trims, and narrow the strongest-path loss compensation thresholds to 0.025/0.015 (Chamber 0.035/0.025). Preserve all SIZE, diffusion, SPACE voicing, feedback coefficients and decay targets.
- Add per-engine stereo-linked level management: an input-referenced wet-peak detector reduces new tank excitation only during excessive buildup; a separate wet peak safeguard limits exceptional peaks to 0.78 before downstream effects, MIX and OUT, with smooth release. This is intentional dynamic gain control, not a guarantee against clipping after later gain stages. No audio-thread allocation or per-sample transcendental calculation; the other eight engines and convolution remain unchanged.
- Standalone C++17 warning-as-error builds passed. 120 paired 48 kHz sustained comparisons (TIME 2 s, SIZE 0/50, 20 profiles, sine/noise at 0.25 peak): median wet RMS gain +3.31 dB vs v1.81.2; SIZE 50 median +3.24 dB. Cave 440 Hz SIZE 0 wet peak 0.78 vs 4.70041 in v1.81.1 and 0.276839 in v1.81.2. 40 paired 48 kHz impulse comparisons at SIZE 50: median total energy +3.26 dB (TIME 2 s), +5.07 dB (TIME 8 s); median late energy after 0.5 s +4.87/+10.72 dB respectively. 960 sustained scenarios at 44.1/48 kHz and 80 extreme automation scenarios at 44.1/48/96/192 kHz passed; high-rate sustained matrix timed out, incomplete. Maximum tested guarded acoustic output 0.78. No claim of perceived loudness or final host output safety; Windows build, listening and CPU verification outstanding.

## v1.81.2 — Acoustic wet-level and resonant buildup correction (2026-12-09)

- Reduce the four acoustic engines' fixed wet calibration from 3.4 to 2.5 (-2.67 dB); temper above-unity profile trims using their square root. Preserve SIZE geometry, SPACE scattering/brightness, early tap timings, diffusion stages, feedback gains and nominal decay targets.
- Add smoothed, coefficient-derived late-tank excitation compensation based on the smallest loss among the low/high feedback gains. Use square-root energy compensation and a stronger near-unity coherent-resonance correction, with stronger Chamber compensation for its Householder modes. No new limiter, no per-sample transcendental operations or allocation. Very small/long-decay combinations may sound quieter deliberately. No parameter, preset, GUI, convolution or other engine changes.
- Reproduced overload in Chamber/Cave at SIZE 0, TIME 2 s, PRE-DLY 0, DIFF/DENS 75%, DAMP 50%, WIDTH 100%, ELY/LT 70%, LO/HI TIME 100%, 48 kHz: 2 s of mono-in-both-channels 440 Hz sine at 0.25 peak caused a 4.70041 wet peak; revised 0.276839 (24.6 dB lower). This demonstrates driven resonant buildup, not proof of self-oscillation. 120 paired standard-setting sustained tests at 48 kHz, 1192 completed additional sustained sine/noise cases (partial broader matrix, 44.1/48/96/192 kHz) plus 80 one-second extreme automation scenarios covering all 20 profiles at all four rates passed finite-output checks. Worst peak among the additional sustained tests including half-second release: 0.585214; worst automation peak 0.818358. C++17 -Wall -Wextra -Wshadow -Werror compilation passed. These tests are not a universal peak guarantee or DAW audio validation. Windows compilation and actual listening remain outstanding.

## v1.81.1 — Acoustic SIZE and SPACE refinement (2026-12-09)

- Expand SIZE for Room, Hall, Chamber and Plate to a centre-preserving 0.15–2.5x geometry scale, including input/output diffusion timings. Recalculate recirculation gains from actual loop duration; keep Plate in-loop allpasses fixed. Increase prepared delay capacities to cover new maxima; no realtime allocation. SIZE changes geometry and reflection buildup, TIME remains nominal decay.
- Refine Room and Plate SPACE profiles for stronger differences in geometry, brightness, early/late energy, effective density and width. Keep current names, parameter ranges, IDs, defaults and preset format. Other eight algorithms and convolution untouched.
- Disable/dim SH TIME (rotary, heading and value) in Natural mode, including preset and automation changes; retain existing SH REL conditions. No wet-envelope DSP change.
- Standalone C++17 warning-as-error compilation and 960 short renders at 44.1/48/96/192 kHz, plus 40 four-second 192 kHz extreme renders passed. At TIME 0.25 s, early-only energy centroid ratios (SIZE 100/0) across spaces and rates: Room 1.95–6.33, Hall 3.45–8.83, Chamber 2.80–8.76, Plate 3.32–7.77; v1.81.0 ratios 1.02–1.48, 1.18–2.16, 1.10–2.63, 1.41–1.83 respectively. Natural SH TIME bypass confirmed. These are numerical measures, not listening validation or proof of exact RT60. Windows compilation, GUI and subjective listening outstanding. Retain v1.81.0 for comparison.

## v1.81.0 — Acoustic reverb sound refinement candidate (2026-12-09)

- First sound-quality pass for Room, Hall, Chamber and Plate, across their 20 existing SPACE profiles. Keep the existing reflection geometries, parameter IDs, presets and GUI; intentionally change the acoustic wet sound.
- Add four short decorrelated input allpasses per channel before late-tank excitation, controlled by DIFF. Early tap paths retain their original timing. More effective density coupling and excitation at intermediate DENS values; preserve sparse and dense endpoints. Retune intermediate DAMP high-band losses and cutoff for more high-frequency life while retaining the strongly damped endpoint. Plate also increases intermediate pickup density.
- Increase wet output calibration from 2.0 to 3.4 (+4.61 dB), and late pickup level by 1.25 (+1.94 dB), both outside feedback. Retain existing feedback safety bounds and TIME targets. Louder settings may need lower MIX or OUT.
- Standalone comparisons of 20 spaces at 44.1, 48 and 96 kHz: total impulse energy +5.56 to +8.37 dB; energy after 0.5 s +9.07 to +14.28 dB. 240 extreme-setting/automation scenarios passed at these rates. These are objective energy measurements, not subjective listening validation. Windows build, host audition and longer high-rate stress tests remain outstanding. Other eight engines, convolution and sidechain unchanged. Retain v1.80.1 as the comparison baseline.

## v1.80.1 — Duck SOURCE alignment (2026-12-08)

- Move the entire SOURCE radio column down one design pixel to align its visible heading with AMOUNT and ATTACK. Retain INT/EXT spacing, knob and meter geometry and all DSP, parameters and routing.
- Source-diff and ZIP integrity checks passed; Windows compilation and host visual confirmation outstanding.

## v1.80.0 — External sidechain ducking (2026-12-08)

- Optional VST3 Sidechain input (mono/stereo, disabled by default). INT / EXT source selector in a third, left-hand DUCK column using the standard compact radio style, full strip help, unchanged gain reduction meter. EXT detects auxiliary audio only; no signal releases to unity. Main audio, internal ducking, wet processing order and existing parameter identities remain unchanged.
- Append saved, host-automatable and MIDI-learnable Ducking Source choice; missing choice in existing schema-51 presets/host states explicitly defaults to Internal. No changes to sequencer targets, theme or Resources. Host routing support required.
- Standalone C++17 tests compiled with warnings as errors: 144 detector/DSP scenarios and 2,359,296 exact sample comparisons across four sample rates, right-channel triggering, disconnect/recovery and INT switching, ASan/UBSan. Static parameter order, existing factory preset schema, and nominal GUI geometry checks passed. Windows VST3 compilation, actual JUCE bus negotiation, DAW routing, preset recall and visual verification outstanding.

## v1.79.11 — WAV import compatibility (2026-12-08)

- Remove the initial 30-second import/edit rejection and mono/stereo-only restriction. Accept longer files with a bounded 120-second/12-million-frame source and host-rate budget, short crop fade, explicit notices, and resampling for out-of-range source rates. Accept multichannel WAVs (up to 256 channels), folding odd/even channels to stereo by averaging. Preserve normal mono/stereo imports and existing in-range edit arithmetic.
- Keep native JUCE WAV decoding and add a bounded streaming uncompressed fallback for PCM/IEEE float including 64-bit, extensible WAV, RF64/BW64, RIFX and missing odd metadata padding. Accept WAV/WAVE/RF64/BW64 suffixes. Unsupported compressed codecs and corrupt files may still fail; report a useful error. Allow silent IRs without normalisation. If one slot fails, use the other valid slot instead of rejecting both.
- Apply the same safe edit limit to export, extend the decay axis for long IRs, show import notices/errors in the information strip, retain the original files. No new dependencies or state/parameter IDs. Updated the latest release README without reverting artwork credits or badges.
- Standalone C++17 fallback/import/edit tests: 245 valid WAV fixtures, six truncated fixtures, 904,491 sample comparisons, 300 import-bound checks, 450 edit combinations, ASan/UBSan, and 441,008 identical existing edit samples versus v1.79.10; 45-second and cropped 130-second import/export round trips. Windows JUCE compilation, host IR adoption, CPU/memory measurements and the reported original WAV remain unverified.

## v1.79.10 — Exact original preset browser layout (2026-12-07)

- Restore the original 45 px action-button pitch from Template v0.1.41 and Expanse v0.1.75. Hide Mix Lock while browsing without changing its state; restore it on closing the browser. Retain the original header MIX/THEME swap and all other header controls.
- GUI only; exact shared source geometry and visibility checks passed. Windows build and host visual checks outstanding.

## v1.79.9 — Preset browser MIX position (2026-12-07)

- Restore the temporary MIX knob and heading to exactly the THEME header bounds while browsing presets; hide THEME until the browser closes. Restore Mix Lock to its original panel position. Preserve all other header controls, audio behaviour and parameter bindings.
- GUI only; Windows build and host visual checks outstanding.

## v1.79.8 — Original theme hex preview (2026-12-07)

- Restore the original native full-width colour preview, exact picker geometry and centred contrasting native hex text. Add a subtle one-pixel outline and edit in place on click, retaining validated typing and clipboard paste. Remove the separate swatch. GUI only; Windows build and host visual checks outstanding.

## v1.79.7 — Editable theme hex colour and gradient (2026-12-07)

- Replace the read-only picker preview with an editable RGB hex field and separate swatch. Native clipboard paste, optional #, case-insensitive six-digit validation and immediate palette/picker updates; restore canonical text on Enter, Escape or focus loss. Preserve zoom, palette schema and save/load.
- Set factory Right gradient top / colour bar to #6E3932 and its lower endpoint to the darker shade; preserve the independently editable popup accent and other factory colours. Existing saved palettes are not overwritten.
- GUI only. Windows build and actual host interaction remain unverified.

## v1.79.6 — Freeze and Hybrid LED size (2026-12-07)

- Reduce only the Freeze mode M/T LED and solid HYBRID MODE LED from 10 to 8 design pixels, matching the existing Afterglow-reference small status LED size. Keep label alignment, centres, colours, glow treatment and the Hybrid connector unchanged. Compact hit testing follows the smaller Hybrid circle while retaining the existing text anchor.
- No DSP, parameters, preset schema, layout or other LED size changes. Windows build and host visual checks remain unverified.

## v1.79.5 — Sequencer LED and Gate Mode styling (2026-12-07)

- Keep ON at a 10 px solid LED; use an 8 px solid LED for HOST SYNC, ANIMATE and the bipolar/unipolar switch (size estimated from the supplied Afterglow Freeze mode GIF). Preserve colours, label fonts and LED-to-text hit testing.
- Replace the cycling Gate Mode button with four directly selectable amber ring-and-dot options: INPUT, EFFECT, OUTPUT, OFF. Use the existing compact radio renderer and a headerless 16 px row pitch to fit the original cell. Preserve the single existing parameter and MIDI Learn target, host automation, state, and disabled-state behaviour.
- GUI only. Windows build and host visual checks remain unverified.

## v1.79.4 — Hybrid indicator colour (2026-12-07)

- Match the Hybrid MODE active LED and connecting line to the Freeze active-border blue (#69BFFF), independent of theme sync and MIDI Learn colours. Preserve inactive styling, layout and all DSP/parameters.
- GUI only; static source and ZIP checks passed. Windows build and host visuals remain unverified.

## v1.79.3 — Duck panel alignment (2026-12-07)

- Bring the ducking knob columns closer together (82 px pitch), retaining the existing knob sizes, row positions and panel centre. Align GAIN REDUCTION and the live dB value with opposite edges of the existing meter.
- GUI only; static source and geometry checks passed. Windows build and host visuals remain unverified.

## v1.79.2 — Exact Dusk zoom-menu implementation (2026-12-07)

- Port the supplied Dusk v1.31.1 native popup font, item renderer, section header renderer and sizing, and popup options. Remove guessed 14 px font, fixed width, custom ticks, divider, and layout border overrides. Keep live percentage heading, theme colours and existing zoom/default actions; native content sizing may expand for the longer heading.
- GUI only. Windows compilation and host visual comparison remain unverified.

## v1.79.1 — Dusk zoom-menu visual consistency (2026-12-07)

- Match the supplied Dusk screenshot: 128 px minimum width, 19 px option rows, 18 px header, 1 px divider, 2 px border, 14 px font (estimated from screenshot), aligned tick gutter and text insets. Measure and widen only if the live GUI Zoom percentage heading requires it.
- Keep theme colours, 75–300% options, exact-match tick, Set as Default, current zoom heading and all other popup styles unchanged. No DSP, parameter, theme schema or preset changes. Windows build and actual visual comparison remain unverified.

## v1.79.0 — Shared theme and zoom consistency (2026-12-07)

- Keep `.xml` themes; replace Load chooser with a sorted recursive theme menu, with folder submenus and an associated-file tick. Save confirms and writes the associated file directly; Save As selects a destination. Scale the floating Theme Editor with GUI zoom.
- Show live zoom in the logo menu header, retain documented 12 px text/19 px rows/75 px minimum width, allow extra width for the header, and use the same theme-aware icon colour for MIDI Map and preset browser.
- Match disabled SH REL knob, heading and separate value alpha to SHIFT/SHIM. Switch release version to v1.79.0.
- GUI and theme file workflow only; audio, state schema, parameter IDs and Resources unchanged. Windows compilation and Dusk visual parity remain unverified.

# Expanse Changelog

## v0.1.78 — 2026-12-07

- Remove the Designer-only DESIGN dropdown. Restore visible disabled SHIFT and SHIM in Designer. Add a three-slider icon beside DUCK to replace the response graph with all six Designer controls in three labelled columns; toggle back to the graph or select DUCK for its existing controls. Other SPACE selectors and IR controls are unchanged. No change to dimensions, DSP, parameters, schema 51, presets or sequencer.
- Suspend graph rendering while Designer controls occupy the panel and remeasure on return. Static layout/state and unchanged-source checks passed; Windows build and DAW visuals remain unverified. Resources excluded.

## v0.1.77 — 2026-12-07

- Snapshot enabled sequencer target assignments once per audio block instead of repeatedly scanning 16 slots for each parameter. Retain the first enabled assignment, zero depth, original modulation mapping, and animated parameter display. Cache gate smoothing at prepare and skip the settled unity gate when inactive. No new allocations.
- Cancel both preview and settled decay-graph renders when the graph is hidden; refresh on return and exclude inactive type-specific parameters from graph change detection. Keep the same full-rate measurement, time axis and response integration.
- No reverb engine, convolution, freeze, shape, ducking, parameter ID, schema 51, layout or preset changes. A shared delay-line read experiment had no consistent standalone speed benefit and was discarded.
- Standalone C++17 warning-as-error tests: 216 factory renders with matching audio hashes across four sample rates, 48 matching graph hashes, worker cancellation/restart checks, 480,000 target lookup comparisons and 400,000 gate sample comparisons. Actual Windows build, host automation, CPU and subjective listening remain unverified; no overall CPU percentage claimed. Resources excluded.

## v0.1.76 — 2026-12-07

- Keep the complete contextual top bar visible and interactive while the preset browser is open, including engine radios and Hybrid link, TYPE/SPACE/DESIGN, convolution BLEND and WAV controls, Freeze and THEME. Continue IR filename/export readiness updates while browsing; keep response measurements gated as before.
- Move browser MIX and Mix Lock into the existing right-hand browser action column, compacting the three save/folder buttons without resizing the preset list or window. Normal panel geometry, DSP, presets, parameters, schema 51 and sequencer unchanged. Static visibility and geometry checks passed; Windows build and host visuals remain unverified. Resources excluded.

## v0.1.75 — 2026-12-07

- Fix both C4456 shadowed local declarations in Designer feedback coloration and dispersion by renaming variables only. No DSP, GUI, parameter or schema change.
- Add a separately distributed starter factory bank: 54 complete schema-51 algorithmic presets in 12 type folders (48 SPACE profiles and six Designer configurations). No automatic installation, external IR dependencies or new runtime code.
- Validate 204 parameter entries per preset against current source definitions, ranges and steps. GCC C++17 shadow-warning-as-error build passes; 216 two-second algorithmic renders at four sample rates are finite and non-silent, with identical before/after sample hashes. Windows rebuild, actual host preset loading, listening/level balancing and CPU profiling remain unverified. Resources excluded.

## v0.1.74 — 2026-12-07

- Extend Designer with ER SHP (energy-normalised early-arrival envelope), ER WID (early-only stereo width), COLOUR (complementary notch/bandpass feedback coloration), and DISP (eight short dispersive feedback allpasses). Neutral values 50/50/50/0 preserve the previous algorithm, including GEOM and COUPLE at non-default settings. Smooth changes, preallocate dispersion buffers, bypass neutral optional feedback stages, and compensate nominal travel time for dispersion.
- DESIGN selector occupies the otherwise vacant SPACE position; Geometry, Reflections and Feedback pages share the existing two-knob column. No change to window dimensions, common knobs or other types. Page selection is editor-only. New parameters are saved, host-automatable, MIDI-learnable and sequencer targets 45–48; strict schema 51, no development-state migration.
- Four-rate C++17 warning-as-error tests: 80 control endpoint comparisons, 256 extreme/automation runs, 64 eight-second long-TIME stress runs, ten response worker renders, 36 exact neutral Designer hashes (6,841,800 sample values) plus eight matching default hashes and 80 matching other-engine hashes (7,602,000 values). Windows build, GUI, subjective audibility and CPU unverified. Resources excluded.

## v0.1.73 — 2026-12-07

- Strengthen Designer GEOM: near-coincident tuned feedback delays and tightly grouped early reflections at 0%; more widely separated path ratios (0.12–2.06) and irregular early taps at 100%. Keep the original 50% mapping, existing buffers and independent SIZE control.
- Strengthen COUPLE: more isolated feedback rotation and excitation concentrated into the first stereo pair at low settings; faster approach to full coupling and distributed excitation at high settings. Intermediate output scattering also follows coupling while preserving DIFF endpoints. Long-TIME excitation compensation reduces excessive coherent peaks at the new extremes without shortening decay. Default GEOM 50% / COUPLE 65% unchanged; all other engines, layout, parameter IDs, schema 50 and sequencer unchanged.
- Four-rate standalone C++17 warning-as-error checks: 64 control endpoint comparisons, 256 extreme/automation runs, 32 eight-second long-TIME stress runs, two response-worker renders, 64 before/after default-distance comparisons and eight matching Designer default hashes (3,040,800 sample values), plus 80 matching other-engine hashes (7,602,000 values). No new sanitizer run. Windows build, listening, actual GUI and CPU unverified.

## v0.1.72 — 2026-12-07

- Add Designer as the twelfth algorithmic type, alphabetically between Cloud and Granular. Independent eight-path feedback delay network, eight early taps, six output allpasses, continuously variable relative geometry and contractive interpolation of orthogonal feedback coupling. All fourteen common controls; no fixed SPACE profiles.
- GEOM (default 50%) and COUPLE (default 65%) occupy the contextual SHIFT/SHIM column, without moving other controls. Both saved, automatable, MIDI-learnable and sequencer targets 43–44. Existing 32 steps and 16 slots unchanged. Strict schema 50; no migration.
- Designer processing is limited to the active or outgoing engine. All delay buffers are allocated during prepare. Existing eleven engine DSP files unchanged. Four-rate C++17 warning-as-error tests: 64 endpoint comparisons, 256 extreme/automation runs, switching and sustained-input stress at all four rates, two measured response-worker renders and 80 matching baseline output hashes across 7,602,000 sample values. Windows JUCE build, actual GUI, listening and CPU remain unverified.

## v0.1.71 — 2026-12-07

- Expand Granular G SIZE to 0.15–2.5× and SCAT to 0–3×, with stronger pickup and playback variation and controllable reverse-grain probability. Preallocate longer grain history.
- Slightly widen Spring TENS to ±22% travel. Strengthen DISP through both allpass coefficients and dispersive delay length (0.5–3×), with smoothed movement and feedback recalibration.
- Retain the previous neutral 50% sound, all parameter IDs and schema 49, GUI, sequencer and all other algorithms. Four-rate standalone tests: 80 matching neutral hashes, 64 endpoint comparisons, 1,024 extreme/automation runs, four response-worker measurements and 32 eight-second stress runs. Windows build, listening, GUI and CPU remain unverified.

## v0.1.70 — 2026-12-07

- Add Granular G SIZE and SCAT, Spring TENS and DISP. All four relative to the chosen SPACE with neutral 50% defaults. Smooth grain settings, latch at grain restarts; smooth spring travel and dispersion with feedback decay recalibration. Reuse SHIFT/SHIM column contextually without moving other controls. Preserve other algorithms and Resonator Strings.
- Add saved, automatable, MIDI-learnable parameters and sequencer targets 39–42; retain 32 steps and 16 slots, existing target order, measured response worker and full-name information strip. Strict schema 49.
- C++17 warning-as-error tests at 44.1/48/96/192 kHz: 64 endpoint comparisons, 1,024 extreme/automation runs, 80 matching neutral hashes across 7,602,000 sample values, four 48 kHz response worker renders. No new sanitizer run. Windows build, host listening, GUI and CPU remain unverified.

## v0.1.69 — 2026-12-07

- Strengthen Resonator Strings with a four-line recirculating body tail, reduced upper-band losses and wider pickup. TIME and band time settings control the body decay, including for off-resonance input. Preserve the other profiles and engines.
- Freeze active snowflake uses an approximate icy-blue Afterglow-style palette; retain unlit icon and all gesture/audio behaviour. No state schema change.
- Standalone four-rate tests: 1,024 representative extreme settings and profile switching; 48 Strings note-burst settings (four pitches, three TIME values, four sample rates); matching output hashes for the ten other engines and three other Resonator profiles; four response-worker profiles at 48 kHz. No new sanitizer run. Windows compilation, host listening, GUI and CPU unverified.

## v0.1.68 — 2026-12-07

- Add Resonator with sixteen independent tuned modes, four SPACE profiles, fourteen common controls, smooth space changes and measured decay integration. Strict state schema 48.
- Redraw Freeze as a six-arm branched snowflake vector, retaining its button, theme colours, M/T mode and DSP.
- Four-rate standalone tests: 1,024 representative extreme settings, 160 core endpoint comparisons, 1,520,400 matching baseline sample values by output hashes, four response worker profiles at 48 kHz. Windows compilation, GUI, listening and CPU remain unverified.

## v0.1.67 — 2026-12-07

- Add saved Freeze Momentary/Toggle gesture mode with M/T caption and 10 px green LED. Default Momentary; retain direct host/MIDI control of Freeze. Cancel held mouse gesture on release, hide, disable, mode changes or editor shutdown. Narrow the preset-name field to fit the mode indicator; all other header positions retained. Strict schema 47. Audio capture DSP unchanged.
- Extracted gesture-class tests with mocked JUCE button events passed press/release, toggle, drag, mode changes, hide/disable, lost mouse release and shutdown. Repeated existing Freeze DSP tests at 44.1/48/96/192 kHz (3,040,800 exact disabled sample values). Static layout/source checks passed; Windows JUCE compilation, host interaction and visual appearance unverified.

## v0.1.66 — 2026-12-07

- Add shared Freeze switch with a theme-aware snowflake button on both engine pages, host automation and MIDI Learn. Default off; strict schema 46.
- Capture a one-second stereo wet window with 80 ms loop overlap and 50 ms transition. Hold indefinitely without feedback buildup or kernel rebuild. Existing engines continue live; shared Shape and ducking remain downstream. Captured audio is not stored in presets/sessions; only the switch is saved. Static graphs and export unchanged.
- Standalone C++17 warning-as-error tests at 44.1/48/96/192 kHz: 3,040,800 exact disabled sample comparisons, repeated loop equality, bounded output, silent arming, fast switching, no-allocation guard, Shape/ducking integration. Windows build, host tail reporting, listening, GUI and CPU unverified.

## v0.1.65 — 2026-12-07

- Rearrange the shared ducking panel: AMOUNT | ATTACK above THRESH | RELEASE. Swap visual positions only; parameter IDs, DSP, state schema 45, help, sequencer targets and meter remain unchanged.
- Static layout, exact source-diff and ZIP checks; Windows compilation and actual host appearance remain unverified.

## v0.1.64 — 2026-12-07

- Keep HYBRID visible but dimmed and disabled on both unlinked edit pages. Restore Random in Convolution, with conservative ranges for eighteen IR knobs and preserved WAVs, BLEND, REVERSE, FX MODE and shared settings. Existing background worker coalesces edits.
- Add six LIVE-only Convolution sequencer targets (33–38): Chorus, Rate, Depth, Drive, Bits and Lo-Fi. No modulation of IR kernel parameters; no effect in IR mode. Retain baked-kernel guards, full-name help, existing slot count and state rules. Strict schema 45, no migration.
- Standalone C++17 warning-as-error checks: 10,000 live kernel-invariance comparisons, six baked edit checks, 18 random ranges, 2,000 live modulation blocks at four sample rates, exact neutral live-effect bypass. Exact extracted routing checks for all 16 mode/running/baked-guard combinations; static target metadata and ZIP checks. Windows build, GUI, host sequencing and CPU remain unverified.

## v0.1.63 — 2026-12-07

- Keep SHIFT/SHIM visible but disabled and dimmed on all non-Shimmer Algorithmic types; restore full opacity and interaction on Shimmer. Keep the positions fixed.
- Move the existing duck vector button to the bottom-left of the main knob panel with equal 6 px margins on both edit pages. Shift Convolution REVERSE and IR status right and pack SH TIME/SH REL immediately left of SHAPE with separate heading/value and rotary bounds. No change to audio, state, icon, help, main knob grid or window dimensions.
- Static source, nominal geometry and ZIP checks; Windows compilation and actual host layout/interaction remain unverified.

## v0.1.62 — 2026-12-07

- Reorder Algorithmic controls into a fixed ten-column grid; reserve the Shimmer column and place SH TIME/SH REL in the last column. SHAPE is right-aligned in both pages. Convolution retains compact footer dials; move REVERSE/status left. Abbreviate DENS and ELY/LT with full-name strip help.
- BITS uses a linear 4–24/OFF mapping; equal knob and automation steps. Strict state schema 44, no migration.
- Convolution DECAY estimates shared SHAPE from cached 0.25 ms edited-IR energy; Natural preserves the original measured response. No kernel reload, WAV export or WAVEFORMS changes; live detector, modulation, ducking and other live FX are not simulated.
- Standalone C++17 warning-as-error tests: 576 shaped decay curves compared against full-rate impulse references at 8/44.1/48/96/192/384 kHz, with 0.653 dB maximum error above −30 dB and at most one graph bin difference at the −30 dB crossing on the tested signal. Natural exact, silence finite, source comparisons and nominal geometry passed. Windows build, host layout and listening remain unverified.

## v0.1.61 — 2026-12-07

- Replace the DUCK caption with a vector trace of the supplied duck reference, using transparent body and wing cutouts and the same theme-aware icon colours as THEME. Preserve the existing button bounds, panel state, help and DSP; no resource file required.
- Reference silhouette comparison and static source/ZIP checks; actual Windows build and host icon appearance remain unverified.

## v0.1.60 — 2026-12-07

- Move FX MODE group up exactly one design pixel (140 to 139), preserving its radio dimensions.
- Shared stereo-linked wet ducking for Algorithmic, Convolution and Hybrid. Maximum attenuation 0–24 dB, threshold −60–0 dBFS, attack 1–200 ms and release 10–2000 ms. Zero amount bypasses processing exactly once settled; gain recovers smoothly when turned off. Apply after Shape and Hybrid balance, before MIX/OUT; dry detector and internal feedback untouched. No external sidechain.
- Compact DUCK header view toggle opens four controls and actual applied gain-reduction bar/readout in the left graph panel. Same GUI dimensions, unchanged other knob bounds, full-name strip help, automation, MIDI Learn and sequencer targets 29–32. Static response and IR export exclude live ducking. Strict schema 43.
- GCC C++17 warning-as-error standalone tests at 44.1/48/96/192 kHz: 576 amount/threshold/attack/release combinations, 800 automation segments, linked gain, exact neutral wet comparison across all ten algorithmic types (1,900,500 sample values), off recovery and reset. Windows build, actual GUI/hover, host routing, listening and CPU unverified.

## v0.1.59 — 2026-12-06

- Refine Granular with four distinct profiles (Classic, Fragment, Scatter, Swarm), fixed tank excitation, independent smoothed low/high feedback gains and HI TIME-dependent absorption. All ten types now expose all fourteen shared controls. The Classic profile uses the refined original design; its sound is intentionally not identical to v0.1.58. Larger preallocated delay/history buffers accommodate longer grain travel.
- Add saved, automatable, MIDI-learnable Granular SPACE using the existing stepped dropdown, shared owner-first strip help, smooth SPACE transition and unchanged bounds. Enable existing band knobs and response worker for all Granular profiles. State schema 42, no development migration.
- Standalone GCC C++17 warning-as-error tests at 44.1/48/96/192 kHz: 1,024 representative extreme settings, 160 control endpoint pairs, 96 band/profile/rate combinations, direct/dispatcher equality, switching, response worker, and 3,420,900 matching sample values by hashes for nine other engines. Default impulse energy matched within 1.7 dB across tested rates. Windows build, host GUI/help, subjective sound and CPU unverified; no sanitizer run.

## v0.1.58 — 2026-12-06

- Enable existing LO TIME and HI TIME controls for Cloud (50–200%, neutral 100%) with smoothed low/high feedback losses and HI TIME-dependent absorption bandwidth. Existing Cloud profiles and neutral sound retained. Use existing compact layout, strip help, host automation, MIDI Learn and sequencer metadata. Response worker accounts for extended targets; schema 41 unchanged.
- Standalone C++17 warning-as-error tests at 44.1/48/96/192 kHz: 96 band/profile/rate settings with monotonic late-band energy changes, 1,024 representative extremes, rapid automation and SPACE switching, direct/dispatcher equality, response worker, and 12,923,400 matching neutral sample values by output hashes. Windows build, host GUI, listening and actual CPU remain unverified; no sanitizer run.

## v0.1.57 — 2026-12-06

- Fix SH TIME and SH REL graphical overlap by separating right-aligned headings and editable values from the 30 px rotary controls. Shared full-name information strip, automation, MIDI Learn, sequencer and enable/visibility rules retained.
- Add Cloud Classic, Drift, Mist and Space profiles, with distinct geometry, pickup density, modulation, absorption, stereo spread and reflection balance. Classic retains existing default sound; new profiles use the established SPACE transition. State schema 41.
- Standalone C++17 warning-as-error tests at 44.1/48/96/192 kHz, 1,024 representative extreme settings, rapid profile changes, response worker, exact default output hash comparison across 3,801,000 sample values. Approximate level matching (2.3 dB spread at 192 kHz). Windows build, actual layout, listening and CPU remain unverified; no sanitizer run.

## v0.1.56 — 2026-12-06

- Raise both compact knob rows and FX MODE by two design pixels, align top headings with MIX. Abbreviate SHAPE TIME to SH TIME; right-align both footer headings and their editable values in two stacked lines beside compact rotaries.
- Add SH REL (Shape Release), independent 10 ms–10 s logarithmic fade duration for Gated, Reverse and Swell; default 100 ms. Natural/Bloom unchanged. Shared automation, MIDI Learn, sequencer target 28 and measured algorithmic response. Strict schema 40.
- Reduce SPACE change artifacts by fading the active wet tank down, applying the newest profile and resetting history at silence, then fading up. No duplicate network or live geometry sweep, but the old tail is not retained. Existing core reverb algorithms unchanged.

## v0.1.55 — 2026-12-06
- Match SHAPE dropdown to the sequencer 90 × 20 px compact style, move shared footer controls left with original internal spacing, lower FX MODE group by 2 px. Alphabetise SHAPE help descriptions; preserve shared owner-first strip-only help.
- Add Shimmer Classic, Ethereal, Luminous and Shadow profiles, with different feedback geometry, tonal decay, diffusion, early/late balance, stereo spread and pitched recirculation. Classic default preserves the prior default output. Integrate SPACE with existing host parameter, MIDI Learn and response worker. Strict schema 39; no backward compatibility.
- Four-rate standalone C++17 tests: 1,024 representative extremes, sustained rapid profile changes, 3,801,000 matching default-engine sample values by hashes, response worker for four Shimmer profiles. Default impulse energy matched within 0.92 dB at 44.1 kHz, with approximately 3 dB spread at 192 kHz. Windows compilation, actual GUI fit and help, listening and CPU unverified. No new sanitizer tests. Resources excluded.

## v0.1.54 — 2026-12-06
- Replace SHAPE TIME selector with a logarithmic rotary and editable value, 10 ms–10 s in 1 ms increments, default 1 s. Same footer placement in both edit pages; unchanged IR controls and layout dimensions. Reuse shared dial, drag heading, full strip help and reset handling.
- Store duration directly in seconds; expose host automation, MIDI Learn and sequencer target 27. Apply sequenced duration at block rate to the shared wet envelope; response measures base setting. Natural bypass and existing envelope arithmetic unchanged; strict state schema 38, no legacy handling. Base-time response changes use the existing throttled preview policy; Natural duration changes do not require rendering. Standalone tests at four sample rates: 240 previous cases (63,533,700 exact gain comparisons), 200 new duration cases, 9,991 millisecond round trips, rapid changes and response worker passed. Windows build/host controls, visual fit and CPU unverified; no new sanitizer run.

## v0.1.53 — 2026-12-06

- Redesign Shimmer with an eight-line diffuse reverb tank and four independent pitch-recirculation paths. Separate the pitched loop from the main decay; four overlapping smooth grain windows per voice and bandwidth-limited pitch input. Fixed excitation, improved size/density, wet-output diffusion, band decay and stereo width.
- Add contextual SHIFT and SHIM controls, plus LO TIME and HI TIME for Shimmer. Eight-column compact grid only for Shimmer, full shared strip help, saved/automatable/MIDI-learnable controls and sequencer targets 25–26. No new SPACE profiles yet; verify core sound first. State schema 37, no migrations. Other nine core engines, convolution, wet shape and help resolver unchanged. Resources excluded.
- GCC C++17 strict tests at 44.1/48/96/192 kHz: 1,024 representative extremes, 48 control-change tests, bypass/mono/automation/dispatcher, 16 sustained ASan/UBSan cases, octave-frequency measurements, response worker and 3,420,900 matching other-engine sample values. Windows VST3 compilation, in-host listening/GUI/help and CPU measurements remain unverified.

## v0.1.52 — 2026-12-06

- Replace native tooltip metadata and per-dropdown hover exceptions with shared owner-first strip-only help throughout the main editor and sequencer. Full names and descriptions match headings, body, text and arrows. Preserve dynamic filename/status and target help.
- Render the information strip at its existing 11.5 px font with natural-width word wrapping, no fitted or horizontally compressed text. Widen the strip within the existing footer.
- Alphabetise SHAPE in UI and host parameter choices; Natural remains default. Strict schema 36, no legacy conversion. No DSP arithmetic changes. Resources excluded. Windows compilation, actual hover behaviour and text appearance remain unverified.

## v0.1.51 — 2026-12-06

- Replace Non-Linear type with common live wet SHAPE and SHAPE TIME selectors for all ten remaining algorithmic types, Convolution and Hybrid. Natural default is exact bypass; Gated, Reverse, Bloom and Swell use input-triggered gain envelopes and short gain slew, independent of the underlying reverberation. Twelve durations from 0.10 to 10 seconds. No new audio-thread allocations. Retain true IR reversal and edited IR export. Algorithmic response worker includes shaping.
- Keep both engine layouts and heading typography; add shared selectors in footer and reposition IR-only reversal/status. Saved, host-automatable and MIDI-learnable choices. Remove obsolete NonLinear source/header references; strict schema 35, no legacy code. Resources excluded.
- Standalone C++17 warning-as-error tests at 44.1/48/96/192 kHz: 240 mode/duration combinations, sustained gate, retrigger, rapid changes, Natural bypass and response worker comparison. Hashes matched across 1,920,000 remaining-core sample values. Windows VST3 compile, host interaction/listening and CPU measurements remain unverified.

## v0.1.50 — 2026-12-06

- Refine Spring with Dub, Guitar, Single Spring and Twin Spring (default) profiles, fixed excitation, frequency-dependent feedback decay, density-controlled recurrence, independent output diffusion and width compensation. These are independent designs rather than measured or emulated tanks.
- Add contextual SPACE, LO TIME and HI TIME to Spring; integrate into the existing processor, editor and response worker. Strict state schema 34. Preserve other DSP engines, Convolution and GUI geometry. Resources excluded.
- Standalone C++17 tests at 44.1, 48, 96 and 192 kHz: 1,024 representative extremes, ten Spring control endpoints, mono output, profile switching and response worker. Windows build, in-host GUI, listening and CPU measurements remain unverified.

## v0.1.49 — 2026-12-06

- Vintage SPACE contrast only: stronger bandwidth, recurrence spacing, density, diffusion, early/late weighting and stereo differences. Additional two wet allpasses per channel for 1990s, sleeping outside profile or fade. Fixed level trims, unchanged 1980s reference, no new parameters or schema changes. All other DSP and GUI unchanged. Resources excluded.
- Strict GCC C++17: 1,024 representative extremes at 44.1/48/96/192 kHz, sustained changes, exact dispatcher comparisons, 3,801,000 matching default 1980s sample values, distinct measured response worker profiles. Default impulse-energy spread approximately 0.02 dB at 44.1 kHz, up to 1.18 dB across rates. No new sanitizer or Windows build, listening or CPU measurements.

## v0.1.48 — 2026-12-05

- Refine Vintage: eight classic digital combs with fixed excitation, band-dependent feedback loss, wider SIZE, density-dependent recurrence spacing and output path weighting, separate three-stage wet-output diffusion per channel, compensated WIDTH. Four era-inspired SPACE voicings with distinct input bandwidth, internal modulation and geometry: 1970s, 1980s (default), 1990s, Digital. Fixed approximate level trims; enable LO TIME and HI TIME. SPACE saved and automatable, measured-response integration, strict schema 33. Other ten engines, Convolution and GUI geometry unchanged. Resources excluded.
- Standalone GCC C++17 strict compilation, 1,024 representative extreme parameter cases at 44.1/48/96/192 kHz, rapid profile and parameter changes, impulse energy/spectral comparisons and response worker; other-engine baseline hashes matched. No Windows build, subjective listening, CPU measurement or new sanitizer tests.

## v0.1.47 — 2026-12-04

- Refine Ambience only: four independent short comb paths with fixed excitation, band-dependent losses, density-dependent recurrence spacing and pickups, four wet-output diffusion stages per channel, stronger DAMP and compensated WIDTH. Add Booth, Natural (default), Reflective and Wide SPACE profiles with level trims and existing SPACE UI and LO TIME/HI TIME controls. Response worker follows selected profile; strict state schema 32, no migration. Existing GUI geometry, ten other core engines and Convolution unchanged. Resources excluded.
- Standalone GCC C++17 strict compilation, 1,024 representative extreme parameter cases across 44.1/48/96/192 kHz, rapid parameter/profile switching, response worker and matching baseline hashes for other types. Four-profile impulse energy at TIME 0.4 and 2 seconds within 1.2 dB at tested settings; contrast verified numerically. No sanitizer or Windows build, subjective listening or CPU measurement.

## v0.1.46 — 2026-12-04

- Fix MSVC C4458 in requiredHeadingWidth by renaming the local font variable. No change to header rendering. Increase Hall and Chamber SPACE contrast via stronger geometry, absorption, early/late level, density curves and stereo spread differences, with fixed approximate wet-level trims. Keep Concert Hall and Echo Chamber reference configurations, preserve approved Room and Plate and all other DSP. Extend measured-response render allowance for higher high-band ratios. No parameter/schema changes or compatibility code. Resources excluded.
- GCC C++17 strict standalone compilation; 288 focused extremes and sustained profile switching at 44.1/48/96/192 kHz, additional full 288 cases at 44.1 kHz. Default Hall/Chamber impulse samples match v0.1.45 exactly at 44.1 kHz. Nine profile measurements at identical defaults demonstrate greater spectral and stereo/temporal differences; level calibration within 0.5 dB of default reference at those settings. No sanitizer run or Windows build, host listening or CPU measurements.

## v0.1.45 — 2026-12-04

- Replace the boxed Hybrid chain link with a compact solid green HYBRID MODE LED and label in the same third header row. Match HOST SYNC colour and 10 px radio indicator diameter; preserve compact option font and shared LED-to-text hit testing. Draw a short green connector between the two radio rings only while linked. Keep engine selection, edit layout, automation, state schema, all knobs and DSP unchanged. No compatibility code. Resources excluded.
- Static source, geometry and ZIP checks; Windows build and host visuals/interaction remain unverified.

## v0.1.44 — 2026-12-04

- Replace Hybrid radio and separate page button with a muted-gold chain link in the former radio row. Two radios select active engine when unlinked and edit branch when linked. Linking preserves current branch, unlinking selects viewed branch. Shared compact algorithmic grid with fixed Hybrid slot identical to the existing convolution position; retain convolution controls and overall dimensions, TYPE/SPACE in algorithmic header and WAV/BLEND/export in convolution header. Remove heading shrink-to-fit and draw fixed-size glyphs with measured caption/marker/gap bounds. PRE-DLY, DIFF, DAMP, ERLY/LT, MD RTE, MD DPTH captions; complete names in help, automation and sequencer. All parameter IDs, numerical metadata, state schema, audio DSP and processor unchanged. No compatibility code. Resources excluded. Plate voicing contrast remains a separate next stage.
- Static source, geometry, metadata and archive checks; standalone Plate impulse measurements confirm only moderate differences at identical default controls. Windows JUCE build, host layout and interaction, listening and CPU remain unverified.

## v0.1.43 — 2026-12-04

- Refine Plate only, retaining its coupled two-branch recirculating tank. Fixed excitation independent of TIME, integral settled feedback delays, nominal loop-length frequency-dependent losses, independent LO TIME and HI TIME, density-controlled coupling, recurrence spacing and pickup count, two wet-output allpasses per channel, stronger DAMP and compensated WIDTH. Five saved/automatable SPACE voicings (Bright, Classic default, Dark, Metallic, Smooth) with geometry, scattering, absorption and approximate wet level trims. Same SPACE selector bounds and fourteen-control layout as other refined algorithms, including Hybrid; response worker accounts for selected Plate profile and extended band duration. Strict state schema 31. Other ten core engine headers, Convolution and sequencer unchanged. No compatibility paths. Resources excluded.
- Standalone GCC C++17 -Wall -Wextra -Werror at 44.1/48/96/192 kHz: 640 representative extreme parameter cases, control endpoint and distinct voicing measurements, long/short TIME energy, exact direct/dispatcher comparisons, matching hashes for 1,900,500 other-engine sample values versus v0.1.42. Focused band-limited burst tests and ASan/UBSan rapid profile/parameter tests passed at all four rates. Response worker and ZIP integrity verified. Windows JUCE build, actual GUI, subjective sound and CPU remain unverified.

## v0.1.42 — 2026-12-04

- Expand PRE-DELAY to 500 ms across all eleven algorithmic types, including Hybrid algorithmic branch. Rename DAMPING to DAMP in GUI, automation and sequencer display. Refine Chamber with fixed excitation, six-line Householder scattering, band decay, output diffusion and four acoustic spaces (Cave, Echo Chamber, Small Chamber, Tunnel). Extend LO TIME and HI TIME to Chamber. Strict schema 30, no migration. Convolution and existing panel dimensions unchanged.
- Standalone C++17 GCC -Wall -Wextra -Werror tests at 44.1/48/96/192 kHz: 44 maximum-pre-delay tests, 1,024 representative Chamber extremes, 16 distinct-profile comparisons, ten control endpoint comparisons per rate, direct/dispatcher agreement and response worker passed. Matching output hashes across 7,982,100 sample values for the ten other engines at 0, 20 and 250 ms against v0.1.41. No sanitizer run this version; Windows build, PHI GUI, listening and CPU remain unverified. Resources excluded.

## v0.1.41 — 2026-12-04

- Refine Hall: fixed excitation, sixteen feedback lines with band-calibrated decay, output diffusion, density-dependent spacing and scattering, stronger damping and compensated WIDTH. Five independent SPACE profiles; reuse contextual Room layout, LO TIME and HI TIME, response worker. Strict schema 29, no migration. Room, nine other engines and convolution unchanged. Document planned common ducking controls and gain-reduction gauge in AGENTS.md; ducking not yet implemented.
- Standalone C++17 GCC -Wall -Wextra -Werror at 44.1/48/96/192 kHz: 320 representative extreme cases, five distinct space responses, core-control endpoints, low/high band burst energy, direct/dispatcher equality, switching and response worker passed. Matching output hashes for 2,280,600 sample values across ten other types and six Room spaces against v0.1.40. Windows JUCE build, PHI GUI/listening, host MIDI/automation and actual CPU remain unverified. Resources excluded.

## v0.1.40 — 2026-12-04

- Restore Convolution BITS to 4–24 bits plus distinct OFF at 25 (default); both existing IR and LIVE quantisers use the extended range. Add Room-only LO TIME and HI TIME (50–200%, 100% neutral) scaling the low/high feedback decay targets, capped at 30 seconds per band. HI TIME remains relative to DAMPING and SPACE; existing damping shelf crossover and smoothing retained. No new per-sample DSP, no output EQ substitution. Response worker accommodates extended decay while retaining the 35-second graph. Contextual seventh knob column for Room, narrower Hybrid Room knobs, unchanged editor dimensions and other type layouts. Both new controls saved, automatable, MIDI-learnable and sequencer targets 23/24. Strict schema 28; no migration. Existing ten other reverb engines, common tone/modulation and convolution kernel architecture unchanged.
- GCC C++17 -Wall -Wextra -Werror: matching hashes for 3,370,220 neutral-band sample values against v0.1.39; band-limited burst comparisons, 384 extreme Room cases, parameter automation at 44.1/48/96/192 kHz, response worker and all 4–24 bit settings plus OFF in IR and LIVE at 48 kHz passed. ASan/UBSan passed at 44.1 kHz; 192 kHz sanitizer timed out after band-energy checks. Windows JUCE build, PHI GUI/listening, host automation/MIDI and CPU remain unverified. Resources excluded.

## v0.1.39 — 2026-12-04

- Add common MOD RATE (0.05–5 Hz) and MOD DEPTH (0–100%, zero Off) controls. Stereo wet-only modulated micro-delays after the common tone filters, outside feedback, up to 4 ms excursion and 8 ms total delay; rate-dependent excursion limit, interpolated sine table, cubic interpolation except for sub-sample delay, 100 ms ramps, linked timing at WIDTH zero. Preallocated history; depth zero bypasses exactly and suspends history/LFO. Existing eleven algorithms and convolution unchanged. New parameters saved, host-automatable, MIDI-learnable and sequencer targets 21/22. Six full-size knob columns with rate/depth at right; GUI dimensions, Hybrid/TYPE/SPACE column, 32 steps and 16 slots unchanged. Response worker includes deterministic initial-phase modulation. Randomise still affects eight core controls. Strict state schema 27; no compatibility code.
- Standalone C++17 GCC -Wall -Wextra -Werror: matching output hashes for 3,370,220 sample values against v0.1.38 at depth zero, including all eleven engines, six Room spaces, tone changes and switching. Four sample rates (44.1, 48, 96, 192 kHz), 144 rate/depth/width combinations, rate differentiation, rapid automation, exact bypass after ramp, mono timing, reset/silence, active modulation of all eleven types and six spaces, interrupted switching and response worker passed. ASan/UBSan tests passed at all four rates (192 kHz rerun separately after combined run timed out). Full Windows JUCE build, PHI GUI/listening, host automation/MIDI and actual CPU remain unverified. Resources excluded.

## v0.1.38 — 2026-12-04

- Continue from user-approved v0.1.37 Room. Add common algorithmic wet-only LO CUT and HI CUT, second-order Butterworth TPT filters outside feedback. Neutral Off endpoints, 25 ms ramps, cached coefficients when stationary, reset/sleep, no audio-thread allocation. Apply after algorithmic engine crossfade, including Hybrid algorithmic branch; convolution and all eleven core algorithms unchanged. Five full-size control columns in existing panel, no change to GUI dimensions, separate Hybrid/SPACE column. New parameters saved, automatable, MIDI-learnable and sequencer targets 19/20; 32 steps/16 slots unchanged. Response worker includes filters. Randomise still affects only eight core controls. Strict state schema 26; no migration.
- C++17 standalone tests with -Wall -Wextra -Werror: four sample rates, identical output hashes over 4,391,422 sample values against v0.1.37 with filters off (eleven engines, six Room spaces, control changes and switching), measured -3.01 dB at cutoffs, rejection and passband checks, rapid automation ramps, exact bypass after ramp, reset/silence and all six Room spaces at extreme cutoffs. Filtered response worker at 48 kHz passed. ASan/UBSan same focused tests passed at all four rates. Windows JUCE build, PHI GUI/listening, MIDI/automation and actual CPU remain unverified. Resources excluded.

## v0.1.37 — 2026-12-04

- Room only: improve the audible range of DIFFUSION and DENSITY following listening feedback. Move four allpass stages per channel to the wet output, with direct/scattered blend outside the feedback loop. Density changes early tap weights, injection, scattering and recurrence spacing; recalculate feedback gains using actual loop lengths. Preallocate increased delay storage. Preserve v0.1.36 damping, width and space profiles, GUI, state schema and other engines. No legacy paths. Document that diffusion is best judged on transient sources and can mask density.
- Standalone C++17 tests at 44.1, 48, 96 and 192 kHz: 768 representative extreme-setting cases, four control endpoint measurements, all six space responses, direct/dispatcher equality during settings changes; focused ASan/UBSan 72 cases plus endpoint/dispatcher tests passed at all four rates. Additional impulse tests at four settings of the other control: at 44.1 kHz with density 75%, diffusion 100% reduces the peak by about 14 dB compared with zero, without changing total measured stereo impulse energy materially. Density at zero diffusion shows sparse recurrences versus a continuous response at maximum. Actual Windows build, listening and CPU remain unverified. Resources excluded.

## v0.1.36 — 2026-12-04

- Room quality refinement after user listening feedback. Fix reported MSVC C4244 in ExpanseRoom.h by explicitly converting delay samples to float. Increase diffusion to four stages per channel and blend direct/scattered excitation. Density varies excitation from two longest paths to all eight, with independent feedback scattering and normalized input weights. Strengthen frequency-dependent damping and wet tone shaping. Enhance stereo width above 100% with compensation. Retune all six space profiles for contrasting geometry, absorption, reflection balance and approximate wet level calibration. No additional controls, schema changes, GUI changes or compatibility paths. Other algorithmic engines and convolution unchanged.
- Standalone C++17 build with GCC -Wall -Wextra -Werror; four sample rates (44.1, 48, 96, 192 kHz), 768 representative extreme cases, four control endpoint measurements and six space responses per rate, dispatcher equality during settings and space changes. ASan/UBSan focused sweep passed at 44.1, 48 and 96 kHz; 192 kHz timed out. Full Windows build, warning-free MSVC confirmation, subjective sound and CPU remain unverified. Resources excluded.

## v0.1.35 — 2026-12-04

- Rename algorithmic DECAY to TIME throughout parameter metadata, host ID and sequencer target captions; keep DECAY display name. Add saved/automatable Room SPACE selector and six acoustic profiles with different geometry, absorption, early reflections and diffusion. Standard retains v0.1.34 Room. Smooth profile changes, preallocate sufficient delay capacity, measure selected profile in response worker. Preserve other DSP, IR controls, GUI dimensions and sequencer target count. Strict state schema 25. Update AGENTS.md roadmap. Resources excluded.
- Standalone C++17: four sample rates (44.1, 48, 96, 192 kHz), 380,100 exact Standard baseline sample comparisons, 384 extreme profile/parameter cases, distinct response checks for every profile pair, profile transitions, dispatcher equality and selected-space response worker. Focused 24-case ASan/UBSan passed. Windows JUCE build, GUI, recall, CPU and listening remain unverified.

## v0.1.34 — 2026-12-04

- Pause new types to improve existing sound and control behaviour. Room only: constant excitation independent of DECAY, delay-duration-scaled high-band loss relative to low-band RT60, integral feedback reads at rest and smoothed size movement, SIZE range 0.25–1.75. Original topology, DIFFUSION and DENSITY retained for this iteration. Other engines, convolution, GUI, parameter and state schema unchanged. Expanded AGENTS.md into a maintained product roadmap and handover. No migration code.
- Standalone C++17 tests at 44.1, 48, 96 and 192 kHz: all eight controls, 1,024 extreme combinations (0.5 s each), impulse energy and decay measurements versus v0.1.33, damping spectral comparison, 12-second sustained sine and parameter transitions. At 44.1 kHz, total wet impulse energy (EARLY/LATE 100%, DAMPING 50%) rises about 10.1 dB between DECAY 0.5 and 8 s instead of falling about 6.8 dB. Long settings can now be considerably louder. Subjective sound, Windows build and PHI CPU remain unverified. Resources excluded.

## v0.1.33 — 2026-12-04

- Add independent Granular reverb: a four-line damped scattering tank feeds eight overlapping stereo grains with latched randomised positions, variable playback rates, occasional reverse playback and smooth windows. Granular pickup remains outside the feedback loop. All eight common controls apply; DIFFUSION adjusts grain duration and scatter, DENSITY adds a second grain pair per channel, and SIZE adjusts timing. Preallocated history, conditional coefficient updates and inactive engine suspension. Alphabetical TYPE list, Room default and strict state schema 24; no compatibility code. Existing DSP, GUI and convolution unchanged.
- Standalone C++17 tests at 44.1, 48, 96 and 192 kHz passed: all eight control changes, 1,024 extreme settings (0.25 s each), late-energy decay comparison, mono width, reset/silence, eleven direct/dispatcher comparisons, interrupted type transitions and sleep. Focused ASan/UBSan tests (64 extreme settings plus the other checks) passed. Measured response worker verified at 48 kHz. Source comparison, build requirements and ZIP integrity checked. Windows JUCE build, actual sound quality, GUI and PHI CPU remain unverified. Resources excluded.

## v0.1.32 — 2026-12-04

- Add independent Cloud reverb with two long cross-coupled recirculating diffusion loops, twelve moving stereo pickup taps outside feedback, cascaded allpasses and six early taps. All eight existing controls apply. Preallocated buffers, conditional coefficient updates and inactive-engine suspension retained. Alphabetical TYPE list, Room default and strict state schema 23; no compatibility paths. Existing DSP and GUI unchanged.
- Standalone C++17 tests at 44.1, 48, 96 and 192 kHz passed: all eight controls, 1,024 extreme combinations (0.25 s each), long-versus-short late energy, mono width, reset/silence, ten direct/dispatcher comparisons and interrupted transitions. Focused ASan/UBSan tests (64 extreme combinations plus other checks) passed. Response worker passed at 48 kHz. Source comparison, build requirements and ZIP integrity checked. Windows JUCE build, listening, GUI and PHI CPU measurements remain unverified. Resources excluded.

## v0.1.31 — 2026-12-04

- Add independent Shimmer reverb with a four-line scattering feedback network, dual-head octave-up pitch shifting in each feedback path, two-stage upper-band filtering, three input allpass diffusers per channel and four early taps. The initial octave and shifted-signal blend are fixed; all eight shared controls apply. Preallocate all buffers; no per-sample allocation or transcendental functions. Inactive engines remain suspended except during type transitions. Keep alphabetical TYPE ordering and Room default. Strict state schema 22; no development migrations or compatibility paths.
- Add editor-local mouse-wheel decay graph vertical zoom from a 60 dB range down to 15 dB, including both Hybrid pages where decay is displayed. Preserve the logarithmic time axis, waveform mode, measured response and audio path. Update the dB labels and interpolate the curve crossing at the lower edge. Zoom does not trigger a new worker calculation or change state/presets.
- Standalone C++17 tests at 44.1, 48, 96 and 192 kHz: all eight control changes, 1,024 extreme parameter combinations (one-third second each), mono width, silence/reset, longer-decay energy, 220 Hz tone burst with measurable 440 Hz and 880 Hz components, nine direct/dispatcher comparisons and interrupted transitions. Focused ASan/UBSan tests (64 extreme combinations plus the other checks) passed; response worker verified at 48 kHz. Static source, graph range/geometry and ZIP checks passed. Full Windows build, mouse wheel interaction, visual and listening checks and PHI CPU remain unverified. Resources excluded.

## v0.1.30 — 2026-12-04

- Add independent Non-Linear gated reverb: three stereo input diffusion stages per channel, four damped feedback combs, separate early reflections and a retriggerable hold/release envelope. DECAY sets the gate duration following quiet input; continuous excitation keeps it open. The tank sleeps after the gate shuts, with logical reset and preallocated buffers. All eight common controls, type transitions and the measured response worker are supported. Add Non-Linear alphabetically; Room stays the default. Strict state schema 21, no legacy paths.
- Change IR captions LOW CUT to LO CUT and HIGH EQ to HI EQ. Preserve full parameter names, order, units, font and grid. Compact the Hybrid page switch from 122 × 24 px to measured caption width plus 16 px, height 20 px, centred in its original position. Render its existing 9 px bold caption without fitting or compression.
- Standalone C++17 tests passed at 44.1, 48, 96 and 192 kHz: all eight control differences, 1,024 extreme combinations (0.4 s each), gated tail duration, retriggering, mono width, silence/reset, seven previous direct/dispatcher comparisons and interrupted transitions. Measured response worker passed at 48 kHz. Focused ASan/UBSan runs (64 extreme combinations plus control, gate and switching tests) passed. Full Windows JUCE compilation, GUI, listening and CPU remain unverified. Resources excluded.

## v0.1.29 — 2026-12-04

- Add independent Spring reverb with three dispersive recirculating waveguides, eight cascaded allpass stages per waveguide, damping, stereo pickup mix and four early taps. This approximates spring propagation; it is not a measured physical tank model. All eight shared controls and the existing type crossfade and response worker support Spring. Retain alphabetical TYPE list and Room default; strict state schema 20, no migrations or legacy fallback.
- Reorder the shared Convolution and Hybrid/Convolution IR grid exactly as requested: START, ATTACK, CHORUS, RATE, DRIVE, PITCH, LO-FI, LOW CUT, HIGH EQ; LENGTH, RELEASE, CURVE, DEPTH, WIDTH, STRETCH, BITS, HI CUT, LO EQ. Keep HYBRID and FX MODE in column one. Remove individual heading font reduction; use uniform 10.5 px bold, zero border and no horizontal font compression. Preserve panel dimensions and all other controls.
- Standalone C++17 tests at 44.1, 48, 96 and 192 kHz passed: all eight Spring controls, 1,024 extreme combinations, distinct response from the six existing types, exact direct/dispatcher comparisons, longer-decay late energy, interrupted transitions and sleep. Focused ASan/UBSan sweeps (64 extreme cases) passed. Full Windows build, actual host typography, listening, convolution and CPU measurements remain unverified. Resources excluded.

## v0.1.28 — 2026-12-04

- Use a single ten-column layout for both Convolution and Hybrid Convolution, with identical positions for the 18 IR rotaries, REVERSE, IR status and FX MODE. Reserve the first upper slot for the Hybrid-only balance knob; stack the standard FX MODE heading and radio LEDs underneath. Preserve the Hybrid page switch, overall dimensions, DSP, parameters, state schema and shared controls. No compatibility paths.
- Static source and geometry checks; Windows compilation and actual host layout remain unverified. Resources excluded.

## v0.1.27 — 2026-12-04

- Consolidate all 18 IR editing rotaries into a centred two-row grid using sequencer-sized rotary geometry. Place REVERSE, FX MODE and IR status in the footer; remove the Convolution page switch and obsolete modulation-page state. Hybrid retains a two-page Algorithmic/Convolution switch and an extra compact balance column on its IR page. Preserve header, main panel dimensions, zoom, sequencer, DSP and strict state schema 19. No compatibility paths or new parameters.
- Static source and geometry checks; Windows compilation and actual host legibility/layout remain unverified. Resources excluded.

## v0.1.26 — 2026-12-04

- Add independent Vintage algorithmic reverb with bandwidth-limited excitation, two stereo input diffuser stages, eight modulated damped comb paths, output diffusion and eight early taps. All eight existing controls, response worker and type transitions support Vintage. Unselected engines remain suspended. Sort the shared host and GUI type list alphabetically; Room remains default. Increment strict development state schema to 19; no migration or compatibility paths.
- Move ENGINE radios, BLEND and WAV A/B/export group left; shorten filenames from 151 to 127 px, retaining the original font, 17 px buttons, 112 px TYPE and preset widths. Reserve 43 px between IR export and presets. Move standalone Algorithmic TYPE beside engine radios, retaining Hybrid TYPE in its existing contextual panel. Limit only oversized visible logos to 194 px. Replace the IR display cycling button with two side-by-side shared radio LEDs, centre the waveform legend using measured glyph widths.
- Standalone C++17 tests passed at 44.1, 48, 96 and 192 kHz: 32 control-impact checks, 256 extreme combinations per rate, distinct responses, exact dispatcher comparisons to all six direct engines, interrupted transitions and monotonic decay measurements. Full sanitizer sweep passed at 44.1 and 48 kHz before timing out; focused 16-combination sweeps and other checks passed at 96 and 192 kHz. Windows JUCE compilation, actual host layout, sound and CPU measurements remain unverified. Resources excluded.

## v0.1.25 — 2026-12-04

- Add parallel Hybrid engine, smoothed saved HYBRID balance and endpoint suspension, with algorithmic-only operation when no usable IR exists. Preserve existing DSP engines and IR worker; retain fade-through-dry switching. Cycle contextual algorithmic/IR pages and display the selected branch response. Move BLEND left of WAV A/B, remove ENGINE heading, preserve all filename/button/preset widths. Increment strict development state schema to 18. Extracted audio-routing C++17 test with real algorithmic DSP and mocked convolution passed stereo/mono, all four gate modes (fixed gate value), oversized blocks, parallel blend, endpoint sleep, switching, missing IR, replacement and bypass under ASan/UBSan. Static geometry and unchanged-source checks passed. Full Windows JUCE compilation, actual convolution/hybrid listening, GUI and CPU measurements remain unverified.

## v0.1.24 — 2026-12-04

- Use dark teal (#34534E) and gold (#D2BF70) as the factory original and edited waveform colours, respectively; both remain independently editable. Preserve the strict current theme format and existing user palettes.
- Move ENGINE radios and WAV A/B rows left; retain 151 px filename fields and 17 px square file buttons. Move export to a 26 px square header floppy-disc button using the existing icon renderer, and BLEND to a 30 px header rotary with exact percentage in the information strip. Preserve TYPE and preset widths; constrain only oversized visible artwork to 210 px to avoid overlap. Keep the ENGINE heading until Hybrid is implemented. No DSP or schema changes; Resources excluded.
- Static layout and source-diff checks and ZIP integrity passed. Windows compilation, actual host appearance, theme reset and header controls remain unverified.

## v0.1.23 — 2026-12-04

- Add EXPORT WAV in the Convolution panel. Render the settled edited composite on demand from worker-owned cached sources, at the prepared source rate, before convolution normalisation. Export 32-bit IEEE float mono/stereo WAV; excludes LIVE effects, MIX and OUT. Refuse existing destinations; no extra persistent audio buffer, realtime I/O, parameter or state changes. Resources excluded.
- Standalone C++17 ASan/UBSan: 48 WAV writes and readbacks at six sample rates, 186,102 exact float samples (including values beyond ±1), and three invalid-input/write-failure checks. Static source-scope and build-file checks passed. Full Windows JUCE compilation, worker/file-dialog integration, export/reimport in PHI and CPU remain unverified.

## v0.1.22 — 2026-12-04

- Move IR file selection into two compact header rows with four identical 17 × 17 px A/B/X buttons. Independent slot clearing uses the existing selection path. Single-line fixed-font filename fields show ellipses and full names on hover. Replace ENGINE dropdown with shared radio LEDs, retaining the existing parameter and choices. Align the visible logo left edge to the main panel at x=18, preserving the existing fitted scale and zoom hit area. Preserve TYPE and preset widths, display modes, DSP, state schema and theme format. Resources excluded.
- Static source and layout checks only; Windows JUCE build, actual artwork alignment, host font rendering, file clearing and GUI behaviour remain to be verified.

## v0.1.21 — 2026-12-04

- Add dual WAV slots and BLEND before shared IR editing; one convolution engine processes the composite. Worker-only cached source resampling and blend, single-source endpoints, common original/edited waveform display. Both paths and blend saved; schema 17 with no migration. Existing DSP and theme format unchanged.

- Standalone C++17 ASan/UBSan: 1,920 blend cases, 1,536 existing editing comparisons (851,280 exact samples), 15 cross-rate resampling tests. Windows JUCE compilation, worker integration, playback/recall, GUI and host CPU remain unverified.

## v0.1.20 — 2026-12-04

- Add START and CURVE to IR shape controls. Crop before transforms; apply fade curvature after transforms. Expand shape page to six columns; retain existing FX page. State schema 16 only. No compatibility paths.

## v0.1.19 — 2026-12-04

- Remove the old-theme missing-role fallback; require all 42 current XML colour roles. Clarify the permanent no-backward-compatibility rule in AGENTS.md. No audio, GUI drawing or parameter changes. Correct README waveform instructions and restore the v0.1.17 changelog heading. Restore Windows CRLF in the build script.

## v0.1.18 — 2026-12-04
- Replaced the separate edited/original waveform pages with a single overlaid waveform view.
- Added independent theme colours for the edited and original IR waveforms.
- Made theme loading backward-compatible when new waveform colour roles are absent in older XML themes.

## v0.1.17 — 2026-12-04

- Add a Convolution-only display selector for decay, edited waveform and original waveform. Peak-preserving compact mono/stereo summaries are generated on the existing worker, with original data cached per decoded WAV and no audio-thread work. Use shared linear time and common vertical peak scaling for direct original/edited comparison. The edited view is before convolution normalisation; LIVE effects are not shown. No DSP or parameter changes; retain state schema 15.
- Standalone C++17 ASan/UBSan waveform tests passed 96 mono/stereo cases (six rates, single-sample through long buffers), peak preservation, silence, and invalid/empty inputs. Full Windows JUCE compilation and host GUI/CPU verification remain pending.

## v0.1.16 — 2026-12-03

- Focus BITS on real 4–8 bit settings and an explicit OFF bypass; use consistent GUI/host text, default, IR worker signature and live bypass. LIVE quantisation reserves 6 dB of virtual converter headroom for larger steps relative to the adaptive wet signal; fixed IR quantisation remains unchanged at the retained bit counts. No changes to DRIVE, LO-FI, chorus, partitioning or algorithmic DSP. Increment development schema to 15.
- Standalone C++17 and ASan/UBSan: 210 cases at 8, 44.1, 48, 96, 192 and 384 kHz, including progressively larger live quantisation residuals, exact DRIVE/LO-FI output with BITS off, bypass/sleep, silence, and fixed IR checks. Actual Windows build and host audibility remain unverified.

## v0.1.15 — 2026-12-03

- Extend existing IR/LIVE chorus selector to FX MODE, covering DRIVE, BITS and LO-FI as well as chorus. LIVE remains the default; IR retains the previous baked effects. Apply live character after convolution and live chorus, before MIX/OUT. Use adaptive peak-relative soft saturation and quantisation and sample hold down to 1.5 kHz, with neutral bypass, smoothed engagement and no audio-thread allocation. Exclude live character settings from kernel signatures and prevent double character processing while a baked kernel is replaced. Existing IR editing, partitioning and algorithmic DSP unchanged. Increment schema to 14.
- Standalone C++17 and ASan/UBSan tests passed at 8, 44.1, 48, 96, 192 and 384 kHz: 216 control-impact and combination cases, quiet-signal response, gain-independent residual checks, silence, stereo symmetry, neutral sleep and kernel signature assertions. Windows JUCE build, actual host listening, GUI, recall and CPU remain unverified.

## v0.1.14 — 2026-12-03

- Add offline IR character controls DRIVE (0–100%, peak-relative soft saturation), BITS (4–24 bit-equivalent, 24 bypass) and LO-FI (0–100%, block-average sample-and-hold towards 2 kHz). They occupy the free second-row positions on MOD / FX (formerly MOD / STEREO), retain the existing chorus mode selector, and use the existing saved, automatable and MIDI-learnable parameter path. No rapid sequencer targets or continuous character DSP; render after tone and fixed modulation and before the final envelope. Neutral settings bypass exactly.
- Preserve original WAV, convolution partitioning, live chorus, all algorithmic engines and shared sequencer. Increment schema to 13 and update build/version/README; Resources excluded.
- Standalone C++17 tests at 8, 44.1, 48, 96, 192 and 384 kHz: 1,283,290 exact neutral comparisons against v0.1.13 including prior transforms, 36 waveform-impact checks, 576 extreme/short-response cases, stereo symmetry, silence, isolated impulses, kernel-signature and invalid-value checks. ASan/UBSan passed; static source, geometry, build requirements and ZIP integrity checked. Windows JUCE compilation, convolution listening, GUI, preset recall and actual CPU measurements remain unverified.

## v0.1.13 — 2026-12-03

- Add saved, automatable IR / LIVE chorus mode using the shared compact amber radio renderer. LIVE is default and processes the wet convolution output with two modulated voices per channel; IR mode bakes a stronger two-voice texture into the response. Width remains an IR edit before live processing. Graph remains an edited-IR measurement, not a live chorus analyser.
- Smooth live amount/rate/depth, preallocate delay storage, suspend after zero-amount fade, clear history logically when bypassing or replacing kernels. Exclude live-only adjustments from the worker kernel-change signature; avoid double chorus while a baked kernel is being replaced. Preserve the existing partitioning configuration and all algorithmic DSP.
- Increment schema to 12 and update version/build/documentation. Standalone tests at 8, 44.1, 48, 96, 192 and 384 kHz: 177,583 exact neutral/live kernel comparisons, 54 live parameter combinations, rate/depth differences, stereo and bypass tests; ASan/UBSan passed. Mock worker verifies no rebuild for live changes, baked/clean transitions, cached WAV reads, partition selection and suspension. Windows compilation, actual audibility, GUI, recall and CPU remain unverified. Resources excluded.

## v0.1.12 — 2026-12-03

- Use zero-latency non-uniform JUCE convolution partitioning for long IRs; short IRs retain uniform partitioning. No IR truncation, resampling-quality changes or latency tradeoff for this optimisation. Actual CPU savings require PHI testing.
- Add offline CHORUS, RATE, DEPTH and WIDTH controls on a contextual MOD / STEREO page, retaining the shape/tone controls and REVERSE LED. Mono IRs can become stereo with chorus; neutral controls preserve the prior edited IR. Final envelope applies to both channels.
- Update version, schema, build checks and documentation; Resources excluded. Standalone C++17 and ASan/UBSan tests at 8, 44.1, 48, 96, 192 and 384 kHz: 1,542,808 exact neutral comparisons, 24 control-impact checks, 96 extreme cases plus short IR tests. Mocked worker verifies long/short partition selection, cached reads, replacement and suspension. Full JUCE/Windows build, actual convolution equivalence and CPU, listening, host GUI and recall remain unverified.

## v0.1.11 — 2026-12-03

- Add non-destructive LOW CUT (20–2000 Hz), HIGH CUT (1–20 kHz), LOW EQ and HIGH EQ (±12 dB) to convolution. Second-order cuts and broad 250 Hz / 4 kHz shelves are processed on the worker before the final envelope, with neutral settings bypassed exactly. High-frequency limits respect the source sample rate.
- Replace the REVERSE rotary with a labelled amber on/off LED, using the existing parameter ID, automation, MIDI Learn and preset binding. Nine rotaries plus one toggle in the existing five-column layout. Document binary control styling in AGENTS.md.
- Update version, state schema, build checks and README. Resources excluded. Standalone tests at six WAV rates: 2,059,792 exact neutral sample comparisons, 72 frequency response checks, 96 extreme cases. Actual Windows JUCE/VST3 build, host GUI and convolution audio, preset recall and CPU remain unverified.

## v0.1.10 — 2026-12-03

- Add saved PITCH (−12 to +12 st), STRETCH (50–200%) and REVERSE (Off/On) controls to convolution. PITCH uses band-limited windowed-sinc resampling and changes duration; STRETCH uses stereo-linked waveform-similarity overlap-add with approximate pitch preservation (very short signals fall back to sinc resize). Reverse before envelope; LENGTH crops first. Defaults retain v0.1.9 output exactly. Reject transformed IRs over 30 seconds, retaining the previous valid kernel when possible.
- Use the existing cached-source worker and stable-poll coalescing; no new audio-thread processing, allocation or rapid sequencer targets. Six IR knobs in two rows, file details in the first column; correct units, automation, MIDI Learn and reset behavior through shared helpers. All five algorithmic engines and sequencer unchanged.
- Update state schema to 9, build/version, README and required header check. Resources excluded. Standalone C++17 tests at 8, 44.1, 48, 96, 192 and 384 kHz: 5,147,552 exact neutral envelope comparisons, 1,080 transform cases, stereo coherence, exact reverse, duration, sine frequency and anti-alias attenuation tests; ASan/UBSan and mocked JUCE worker/cache tests passed. Full Windows JUCE/VST3 compilation, real convolution audio, transient quality, host GUI, preset recall and CPU remain unverified.

## v0.1.9 — 2026-12-03

- Add saved LENGTH, ATTACK and RELEASE controls for convolution. Retain an immutable decoded WAV on the worker, apply cropped duration and stereo-linked envelope to a copy, and measure the edited response. Default 100/0/0 leaves source samples unchanged. Shorten with a short end fade. Controls support host automation and MIDI Learn; rapid sequencer modulation intentionally excluded.
- Coalesce edits after stable parameter polling, retain current kernel during preparation, and fade through dry only for replacement. Discard superseded edits, retire kernels off the audio thread, preserve original file, and retain the previous valid IR if a later edit fails. Update display for each published revision.
- Update state schema to 8, version, build requirements and documentation. Resources excluded. Existing algorithmic engines and sequencer unchanged. Standalone envelope tests at 8, 44.1, 48, 96, 192 and 384 kHz (3,089,078 neutral sample comparisons and 1,890 envelope cases), ASan/UBSan, mock-JUCE worker lifecycle/cache tests, static layout and ZIP checks passed. Full JUCE/Windows build, actual convolution audio, preset recall, host GUI and CPU remain unverified.

## v0.1.8 — 2026-12-03

- Change shared theme extension to `.xml` for Load, Save and Save As; existing XML contents, default Settings/Theme.xml and overwrite confirmation unchanged. Rename compatible old `.theme` files manually. Update AGENTS.md.
- Add saved/automatable ENGINE choice and initial JUCE partitioned convolution playback with async WAV chooser, mono/stereo validation, a 30-second initial limit, source decay display, non-destructive loading, relative portable IR paths, and preset/host recall. Invalid/missing IRs pass dry. Prepare and retire convolution kernels off the audio thread; preallocate audio scratch, preserve sample gate and mix smoothing, and fade through dry for engine changes. Algorithmic DSP headers unchanged. IR editing remains future work.
- Update state schema to 7, build/version, README and required header check. Resources excluded. Standalone impulse output comparison of all five unchanged algorithmic engines at 44.1, 48, 96 and 192 kHz and static source/build/theme checks passed. Full JUCE/Windows build, convolution output, preset recall, host GUI and CPU remain unverified in this environment.

## v0.1.7 — 2026-12-03

- Add independent Ambience DSP: four short uncoupled damped combs, two stereo output diffusion stages per channel, ten compact early taps and density-controlled weighting. All eight shared parameters apply. Full DECAY range remains available; short settings suit compact ambience.
- Add Ambience to TYPE, host parameter choices, selected-engine processing and measured response. Preserve the 30 ms type transition and inactive-engine suspension. Preallocate buffers and cache coefficient calculations; Room, Hall, Chamber and Plate DSP unchanged.
- Increment state schema to 6 without legacy migration. Update CMake, build requirements, README and version; Resources excluded.
- Standalone C++17 tests at 44.1, 48, 96 and 192 kHz: all eight controls effective, selected-engine sample-exact comparisons, distinct impulse response, width zero mono, 256 finite extreme combinations per rate (0.5 s), interrupted switches and sleep/wake, measured decay extension at 0.5/2/8 s. Focused ASan/UBSan switching tests passed at all four rates; the longer sanitizer sweep timed out after passing the first three rates. Windows JUCE compilation, host listening/GUI, automation and actual CPU measurements remain unverified.

## v0.1.6 — 2026-12-03

- Add independent Plate DSP: two coupled recirculating tank branches, two in-loop allpasses per branch, two input diffusion stages per channel, distributed stereo output taps and eight short early taps. All eight shared controls apply; plate character is algorithmic, not a measured physical plate model.
- Extend TYPE and the measured response worker to Plate, retaining the 30 ms interrupted-crossfade support and inactive-engine suspension. Preallocate all buffers and cache coefficients. Preserve Room, Hall and Chamber DSP byte-for-byte, shared GUI and sequencer.
- Update state schema to 5 without legacy migration; add Plate header to CMake and build requirements. Resources excluded.
- Standalone C++17 tests at 44.1, 48, 96 and 192 kHz: all eight controls effective, Plate distinct from the existing engines, selected-engine sample-exact comparison, 256 finite extreme combinations per rate (0.5 s), zero-width mono, interrupted type switching and sleep, monotonic decay graph with 0.5/2/8 s settings. ASan/UBSan passed a shorter 0.1 s extreme sweep and switching/control tests. Windows JUCE compilation, host listening, visual and CPU tests remain unverified.

## v0.1.5 — 2026-12-03

- Add independent Chamber DSP: six-line feedback delay network with density-controlled Householder scattering, three input allpass stages per channel and twelve clustered early reflection taps. All eight shared controls and sequencer targets apply. Room and Hall DSP headers unchanged.
- Add Chamber to the saved, host-automatable TYPE selector and measured response worker. Extend the existing 30 ms crossfade to three engines, including interrupted transitions; only selected/outgoing engines process and inactive tails reset. Preallocated buffers, cached coefficients and existing bypass sleep retained.
- Update state schema to 4; no development-state migration. Preserve shared GUI geometry, sequencer, artwork and AGENTS.md. Add Chamber header to CMake and build required-file check.
- Standalone C++17 tests at 44.1, 48, 96 and 192 kHz: selected Room/Hall sample-exact against unchanged engines, Chamber distinct from both, all eight controls effective, width zero mono, 256 extreme combinations finite per rate (0.5 s render), rapid type switches, sleep/wake and measured response decay extension. Focused ASan/UBSan tests passed. Windows JUCE build, host audio/GUI, preset recall, automation and actual CPU use remain unverified.

## v0.1.4 — 2026-12-03

- Add independent stereo Hall DSP: sixteen-line orthogonal feedback network, four allpass diffusion stages per channel, ten longer early reflection taps and independent damping/size calibration. Keep original Room DSP unchanged.
- Enable TYPE with Room and Hall, saved and host-automatable. Both use the eight shared reverb controls and existing sequencer targets. Preallocate both networks; process only selected/outgoing type during a reversible 30 ms wet crossfade, reset inactive tails and sleep on bypass.
- Measure selected type on the existing fixed logarithmic response display; tag responses by type to prevent showing the other engine. State schema 3, no legacy development preset migration. Shared GUI geometry and Resources unchanged.
- Standalone C++17 tests at 44.1, 48, 96 and 192 kHz: Room output exact, Hall distinct, all eight controls effective, all 256 extreme combinations finite per rate, width zero mono, rapid type reversals, sleep/wake and measured graph decay extension; focused ASan/UBSan checks passed. Windows JUCE build, PHI listening, visuals, automation/preset tests and host CPU measurement remain unverified.

## v0.1.3 — 2026-12-03

- Fit complete sequencer-drag label glyphs with visible spacing and widen the eight reverb label bounds; retain knob geometry and parameter wiring. Add permanent heading legibility guidance to AGENTS.md.
- Replace the auto-rescaled RMS graph with a fixed logarithmic time axis and measured reverse-integrated stereo impulse energy, stopping at −60 dB. Coalesce asynchronous updates at up to 10 Hz, use lower-rate measured previews during movement, and render the final response at the actual host rate.
- Raise Room wet output by 6.02 dB outside the feedback network; no decay, feedback or parameter changes. Fix obsolete ExpanseDistortion.cpp build requirement and retain Windows CRLF.
- Windows compilation, PHI visuals, listening and CPU measurement remain to be verified.

## v0.1.2 — 2026-12-03

- Implement initial Algorithmic Room DSP: eight-line stereo feedback delay network with orthogonal density-controlled scattering, input allpass diffusion, separate early reflections, smoothed fractional size/pre-delay, frequency-dependent damping and stereo width. All eight existing reverb controls now affect audio and are sequencer targets 11–18; the existing 32 steps and 16 slots are unchanged.
- Replace placeholder wet path with the Room engine; preserve shared gate routing, MIX, OUT and Power. Mono averages wet stereo. Preallocate delay storage, cache changed coefficients, clear tail logically and sleep after internal bypass fade or native host bypass.
- Render the left-hand wet impulse response using an independent editor-owned worker at the host sample rate, with debounced base-setting updates and cancellation/join on editor shutdown. Plot peak-relative binned RMS, not a fabricated or live-input curve.
- Keep v0.1.1 parameter IDs, existing target indices, UI geometry, presets, MIDI Learn, theme and shared sequencer behaviour. Resources excluded.
- Standalone C++17 impulse, stereo/mono-width, eight-control difference, reset, extreme-combination, rapid modulation and worker lifecycle checks at 44.1, 48, 96 and 192 kHz; focused AddressSanitizer/UndefinedBehaviorSanitizer checks passed. Full Windows JUCE build, PHI listening, sequencer/host integration, display appearance, CPU and shutdown tests remain unverified.

## v0.1.1 — 2026-12-03

- Establish reverb-specific main layout, fixed Algorithmic / Room selectors, eight saved and automatable reverb controls and a left-hand response grid (no fabricated response curve).
- Replace temporary inherited distortion/filter example processing with a unity wet-path placeholder; retain shared gate, MIX, OUT, bypass and sequencer framework. Remove obsolete distortion target and source from the build.
- New controls use shared reset gestures, parameter units, MIDI Learn and conservative randomisation. Reverb sequencer targets and audio processing will be added with the actual DSP.
- State schema 2: no migration from unreleased v0.1.0 presets or DAW states.
- Preserve local Resources; source updates omit artwork.

## v0.1.0 — 2026-12-03

- Initial identity-only fork of Template v0.1.34 (Theme Swatch Alignment).
- Product/target Expanse, manufacturer sl23, VST3 code exp1, bundle ID com.sl23.expanse, category Fx Reverb, independent state schema 1, preset/sequence XML tags, extensions and drag prefix.
- Retained inherited DSP, GUI geometry, sequencer (32 steps/16 targets), MIDI Learn, preset/sequence browser, theme editor, reset behaviours and shared build workflow; no reverb processing added.
- Added initial placeholder PNG logo and JPEG background, because the supplied master archive excludes Resources. Future source updates must exclude Resources.
- Updated build and README; preserved AGENTS.md unchanged. Removed master-only fork checklist from the product package.
- Validation: source identity and reverse-normalised source comparisons, resource dimensions/formats, build-path checks and archive integrity. Windows JUCE compilation and host validation are pending.
