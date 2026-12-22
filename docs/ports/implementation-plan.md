# Implementation plan for SF1 and SF2

**Both SDL reference builds have reached the endgame in manual play.**
For each game, the player also resumed an exported SDL save in DOS and
triggered the ending there. These checks cover the tested routes and
editions. The [alternate display tests](../sdl/sdl-field-tests.md#alternate-display-modes)
cover shorter routes. Use the
[verified starting images](../media/start-and-resume.md) and preserve every byte
of private working files. This lets us start without proving every
possible write. Keep editable native world saves, general DOS import
and claims of exact timing outside the first milestone.

Use the [recovered SF1 source map](../research/source-recovery.md) for names and intent.
For the first native build, preserve context-dependent writes to constants
such as MAXSPEED and test communication deadlines against the DOS words.

## First portable execution step

[The SF1 scheduler](../../src/emul/sf1_step.h) now accepts a single
guest millisecond per call. It runs up to 384 words, advances the clock
during keyboard and retrace waits and latches exit and error. A host
can pause by withholding steps. `make test-step` runs without SDL or
game inputs. Unknown opcodes return an error after printing the call
stack. Unsupported interrupts and invalid disk transfers also return
errors through the scheduler. SF1 no longer waits for a key on a fault.

The [SF2 scheduler](../../src/emul/sf2_step.h) gives Unicorn 3,090
instructions per millisecond. It retains masked timer ticks and delivers
at most one per completed slice. A stopped guest cannot receive another
interrupt. Guest faults and DOS exits have separate terminal states.
Both schedulers are covered by `make test-step`.

The [shared mixer](../../src/emul/guest_audio.h) owns the speaker state and
a copy of the current SF1 music data. Each guest millisecond produces 48
signed mono samples. Copy them before the next mixer call. SDL handles
queueing and device startup. The mixer and scheduler tests run without
SDL, Unicorn or game files using `make test-step test-guest-audio`.

Both SDL builds now use [GraphicsFrame](../../src/emul/graphics.h). It
borrows 640×200 text, 640×400 graphics or 720×348 Hercules rows from the
emulation thread. The packed 32-bit pixels have an unused high byte.
Use opaque output for Metal and copy the rows before asynchronous use.
Display each mode at 4:3. The replay fingerprint still covers the full
backing buffer, including the hidden rows. Indexed pixels and palette
events are separate future work.

The SDL host still handles real-time pacing, keys and completed audio
buffers. Guest RAM remains global. A native host still needs a session
lifecycle, file selection, frame delivery and an audio queue. SF2
still uses Unicorn and SDL callbacks. Media and video setup now report failure to their
callers, as do SF2 CPU creation and memory mapping. Some later Unicorn
API failures still exit the process. Convert those to host errors before
embedding the backends.

## Proposed architecture

Keep two guest backends. SF1 currently runs through the C Forth
interpreter in [call.c](../../src/emul/call.c). SF2 uses the x86 engine
in [sf2.c](../../src/emul/sf2.c). The generated C is useful for navigation
but can lose distinct callback literals. Use the original binaries and
[checked dispatch table](../saves/task-callbacks.csv) for behavioral decisions.

Expose a small C session interface to SDL, a headless test runner and
Swift. The session owns its guest, disk views, event queue and clocks.
Start with one session per process while SF1 globals remain. The host
supplies user-selected input files, timestamped keys and a work budget.
A step returns a reason for yielding, a borrowed frame with dimensions
and pixel format, palette changes where applicable, ordered speaker
events and disk completion events. A frame expires at the next step.
Keep file selection, input layout, Metal, audio output and app lifecycle
outside guest code. Avoid Swift calls per guest instruction.

Plan for the [Original / Remastered switch](remaster.md) in the first
session interface. Observe resource selections, draw operations and cue
boundaries before they become pixels or speaker output. Keep observation
optional. Ship reference parity first, then pilot external presentation
packs at the starport. Reserve gameplay extensions for a separate phase.

## First changes in dependency order

1. **Scriptable reference.** The [initial SDL replays](../sdl/replay.md) cover
   both starports, SF1 Game Options and docking, and SF2 Save & Quit.
   [Live recordings](../sdl/replay.md#live-session-recordings) can now capture
   longer playtests for both games and verify the starting generation,
   inputs, per-second state and framebuffer, and final disk fingerprints.
   Extend the existing work slices and trace to other contexts.
   Replace remaining blocking waits and process exits incrementally.
   Require two fresh runs to agree on event order and report the first
   divergence.
2. **Time and sound.** The [first calibration](../runtime/timing.md) covers
   guest-writable TIME, BIOS ticks, startup work budgets and queued audio.
   The [walk tests](../sdl/replay.md#walking-cadence) cover isolated strides
   and sustained input. Both launches have countdown and flux timing checks. Synthetic
   presentation tests cover 30, 60 and 120 Hz and SDL audio tests cover
   three callback sizes. [Gorzek tests](../sdl/sf2-gorzek.md) cover reply eligibility
   and the offer deadline. [Field tests](../sdl/sdl-field-tests.md) cover a flux
   jump, weather, surface turns and rotation. Measure more input phases,
   sweeps and encounter
   deadlines against DOSBox before accepting the timing profiles.
3. **SDL save and restart.** Both games now restore a complete private
   pair through the original startup path. `make test-saves` checks the
   restored SI and BP, movement, purchases, both SF2 save choices and
   resaving. Bridge checks compare the visible frame, change officer and
   save again. `make test-dos-saves` exercises a starport save in both
   directions with DOSBox. `make test-dos-bridge` covers the same round trip
   with a change of officer in each game. [Local fixtures](../sdl/sdl-field-tests.md)
   also cover SF1 flight and active combat and SF2 surface controls.
   Manual SDL-to-DOS endgame tests passed for [SF1](../sdl/sdl-field-tests.md#sf1-flight-and-combat)
   and [SF2 slot 1, generation 9](../sdl/sdl-field-tests.md#sf2-manual-playthrough).
   Separate SF2 SDL tests covered combat, death and fuel exhaustion.
   The player also confirmed communication with Gorzek.
   DOS save round trips during a natural Gorzek encounter
   and active SF2 combat remain to be checked.
4. **Durable slots.** [SDL version 1](../saves/save-state.md#sdl-version-1) uses
   SQLite transactions to store full disk pairs, hashes, baseline,
   timing profile, ancestry and the slot pointer. `make test-save-faults`
   exercises process interruption and concurrent saves. Keep snapshot
   versions separate if adding suspension later.
5. **Apple shell.** Build a macOS Swift app around the same session,
   starting with SF1. Present frames through Metal, preserve aspect and
   palette, map keyboard events to the replay input format and feed
   native audio from the shared event stream. Compare frame and audio
   hashes before presentation with SDL. Share the shell with iPad and
   iPhone, adding touch controls, lifecycle and interruption tests.
   Pause guest work during suspension and resume without a wall-time jump.

In parallel with step 1, test SF2 backend feasibility on physical iPhone
and iPad in the intended deployment configuration. Require boot, input,
audio and bounded stepping without relying on runtime code generation.
If necessary evaluate an interpreter backend against the same traces.
Mac Unicorn success alone cannot settle this. Keep SF2 mobile delivery
conditional on that result. See the [architecture proposal](apple-port.md).

## Smallest useful evidence set

Start with `make test-static test-resume test-graphics test-audio test-sf2`.
Run `make test-sources` when local archive sets change. The [resume
analysis](../saves/resume-paths.md) describes additional private fixtures. These
checks exist today. The following are proposed scripted acceptance tests.

| Fixture per game | Reuse and assertions |
| --- | --- |
| Fresh starport | Walk, idle, open menu, vary dwell, save and cold load. Check position, deadline, first SI, subsequent key and clean reset. Branch SF2 into both save options. |
| Equipped ship | Reuse for countdown, launch and landing, sensor scan, rotation, system flight and interstellar flight. Record first and last frame, displacement, elapsed guest time and speaker events. Check six task callback triples per game across this and the other fixtures. |
| Planet surface | Enter TV and TV-MOVE, exercise weather and creature movement or combat. Sample once with BOX creation and once with reuse. Inspect the adjacent record after eviction, flush and reload. |
| Encounter | Fork before hail and during eligible combat. Test timeout and response, ship movement and first post-load simulation. Record Escape eligibility. If blocked, test the nearest supported save point and use a separate diagnostic snapshot for the interior state. |
| Interrupted publication | Automatically fail each stage, including between SF2 copies. Verify prior generation, both hashes and unchanged originals. |

For each timed branch inject threshold minus one, equality and threshold
plus one at the comparison. Include force on and off, paused time,
32-bit wrap and the last iteration before cleanup. Reuse a trace prefix
up to the branch. A DOS capture is needed when original event ordering,
device timing or a reachable save context remains uncertain. A changed
frame alone does not justify another entire playthrough. For a converted
scenario compare only the declared conditions such as cargo and position.
Timeout and combat continuation require the actual pending state.

## Boundaries for further investigation

Continue [static write analysis](../saves/disk-write-findings.md) for indirect
vectors, cache aliasing, overlapping stores and alternate versions when
a feature depends on them. Block compact saves and field edits on that
work. Full private file copies preserve unknown bytes, including code
and stack data. They cannot establish safe execution of an untrusted
import. Keep initial testing to known local builds. Require successful
DOS and SDL reload plus a subsequent action and resave for each context
before advertising compatibility for that context.
