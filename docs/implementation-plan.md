# Implementation plan for SF1 and SF2

**Ready to begin the shared runtime and SDL reference work.** Use the
[verified starting images](start-and-resume.md) and preserve every byte
of private working files. This lets us start without proving every
possible write. Keep editable native world saves, general DOS import
and claims of exact timing outside the first milestone.

## Proposed architecture

Keep two guest backends. SF1 currently runs through the C Forth
interpreter in [call.c](../src/emul/call.c). SF2 uses the x86 engine
in [sf2.c](../src/emul/sf2.c). The generated C is useful for navigation
but can lose distinct callback literals. Use the original binaries and
[checked dispatch table](task-callbacks.csv) for behavioral decisions.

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

1. **Scriptable reference.** Add an injected clock and recorded input to
   src/emul. Replace blocking waits and process exits incrementally.
   Start with the SF2 smoke sequence and an SF1 boot, walk and Escape
   script. Log guest time, instruction or word, overlay, context, key,
   task handlers, disk operation and audio changes at boundaries. Pin
   hashes, memory profile, video mode, random inputs and clock settings
   in the replay manifest. Require two fresh runs to agree on event
   order and report the first divergence.
2. **Time and sound.** Separate monotonic device time, guest-writable TIME
   and guest work consumed. Model PIT samples and BIOS ticks. Pass the
   [original clock vectors](resume-paths.md#the-clock-has-memory) through
   the SF1 implementation, including a menu restore followed by a read.
   Render sample ranges between speaker gate and divisor changes. Test
   different frame rates and audio buffer sizes against the same script.
   Calibrate against fixed DOSBox 3000 cycles using [the timing protocol](timing.md).
   Reserve 1500 and 6000 for distinguishing work loops from timed waits.
3. **Complete the SDL save path.** Implement SF1 E>CGA and corresponding
   restore behavior, PRMSAV, PRMLOD, RETSAV and RETJMP. Differentially
   compare register and memory results with [the x86 harness](../tests/guest_word.c).
   Verify the first SI, subsequent menu returns and starport control
   after a cold restart. Retain the SF2 smoke path and add restart
   from its RAM archive. Keep these tests independent of user saves.
4. **Durable slots.** Mount pristine trios read-only. Start each session
   from a private clone of a template or committed generation. For SF1
   stage both full working files after successful save, flush and
   unmount. For SF2 stage the completed LASTSAVE.SVA and LASTSAVE.SVB
   pair, even when the live files have moved on. Reject missing, short,
   failed or mixed-generation copies. Store game, original hashes,
   runtime profile, lengths and fresh hashes with the pair. Validate,
   flush, then atomically publish a generation pointer and retain the
   preceding generation. Inject failure before and after each write,
   flush and publish. A restart must select either complete generation.
   New Game reclones the template. A suspend snapshot needs its own
   version and must never replace the last completed in-game save.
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
analysis](resume-paths.md) describes additional private fixtures. These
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

Continue [static write analysis](disk-write-findings.md) for indirect
vectors, cache aliasing, overlapping stores and alternate versions when
a feature depends on them. Block compact saves and field edits on that
work. Full private file copies preserve unknown bytes, including code
and stack data. They cannot establish safe execution of an untrusted
import. Keep initial testing to known local builds. Require successful
DOS and SDL reload plus a subsequent action and resave for each context
before advertising compatibility for that context.
