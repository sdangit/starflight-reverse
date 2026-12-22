# Preserving Starflight timing

See the [implementation plan](../ports/implementation-plan.md) and [original timer and resume checks](../saves/resume-paths.md).

## First calibration results

The first calibration matched startup at 3,000 fixed cycles but left
walking too fast. Later changes addressed movement and input. See the
[walking checks](../sdl/replay.md#walking-cadence) and
[field measurements](../sdl/sdl-field-tests.md) for the subsequent results.

The [DOS probe](../../tests/dos_timing.py) checks source hashes, copies the
game into a temporary directory and runs DOSBox Staging 0.83.1 with its
normal CPU core and dummy SDL drivers. For startup it replaces the last
18 bytes of the benchmark in the disposable overlay, beginning at D-
after both timer samples. It writes the two double cells and the numerator
to redirected stdout then terminates. The original reads, 100 × 1,000
NOP loop and preceding startup code still run. Compute the multiplier
from those samples. Earlier unmodified DOS saves also contain 8 and 9
at the two MPS addresses in the saved DS slices.

| Game | 1500 cycles | 3000 cycles | 6000 cycles | SDL replay |
| --- | --- | --- | --- | --- |
| SF1 | 1679 ms / 4 | 795 ms / 8 | 362 ms / 19 | 799 ms / 8 |
| SF2 | 1616 ms / 4 | 788 ms / 9 | 363 ms / 19 | 790 ms / 9 |

Each DOS result repeated three times with the same scripted inputs.
The SDL results use the [starport scripts](../sdl/replay.md) and the game's
actual division and store. Replay checks a 5 ms startup tolerance and
the exact multiplier. The 794 to 795 ms boundary changes the quotient
of 7150 from 9 to 8. Timing of the preceding keys affects the PIT phase.
Avoid treating a fixed multiplier as a substitute for the original loop.

Run the following from the root. The last three commands require a local
dosbox-staging executable. Audio mode uses unchanged disposable game
copies and stops each process after a bounded capture. The temporary
files are removed on return. Logs stay under build/.

```sh
make test-clock test-step test-resume test-audio test-replay
make test-dos-timing
python3 -B tests/dos_timing.py --cycles 1500 3000 6000 --runs 3
python3 -B tests/dos_timing.py --audio
```

### Guest clock and scheduler

The [clock implementation](../../src/emul/guest_time.h) retains fractional
PIT phase across millisecond slices. Channel 0 uses a square wave
with a 65,536-clock period. Its visible count falls by two per input
clock and reloads halfway through the period. Only the full period
triggers the interrupt. The previous single-rate count let successive
TIME polls consume the tick credit differently during short waits.
In disposable DOSBox copies, probes around the starport pose routines
recorded 600 SF1 and 525 SF2 latched counts, all even. The five MS
requests per stride were 45, 22, 15, 22 and 45 ms in both games.
These waits can cross interrupt boundaries depending on when drawing
and previous waits finished.

SF1 normally interprets 384 top-level Forth
steps per millisecond. It models TIME and the 018e interrupt handler.
The handler adds the remaining credit at 0193, resets it to 55 and
substitutes 54 when the correction counter expires. TIME uses the
latched count to consume part of that credit. Restoring 0188 and 018a
changes subsequent reads without changing device phase. SF2 executes
the original code in Unicorn with 3090 instructions per millisecond,
a latched PIT sample and pending interrupts delivered when enabled.
Both use the measured 70.086 Hz video period at millisecond resolution.
Horizontal status, exact blanking duration and individual operation
costs remain approximate.

The [standalone clock tests](../../tests/guest_time.c) cover a menu-style
write, rollover and one simulated hour of tick generation. The
[guest harness](../../tests/guest_word.c) compares the C calculation with
seven original TIME executions and two interrupt cases per game,
stopping before IRET. This verifies the arithmetic independently of the
cost assigned to a Forth word. SF1 runs the original menu conversion loops.
Their duration still needs a DOSBox comparison.

### Escape and Resume

Both games poll for an option after drawing the menu. The ordinary
selection loops have no fixed delay per key. In [SF1](../../starflt1-out/overlays/GAME-OV.c#L2950)
entry flushes buffers and preserves the EGA display, sometimes including
a second page. Option 2 sets RESUME. [The status message](../../starflt1-out/overlays/GAME-OV.c#L1598)
waits 1000 guest ms before display restoration begins.

[SF2 entry](../../starflt2-out/overlays/MODGAME.c#L3465) plays three tones
with a 50 ms wait each before preserving the screen. Option 3 and successful
Save & Resume share [the 1000 ms message](../../starflt2-out/overlays/MODGAME.c#L1904).
The [SF1](../../starflt1-out/starflt.c#L8936) and [SF2](../../starflt2-out/starflt.c#L9166)
MS routines poll guest TIME. These constants exclude input polling latency,
screen work and disk operations. Replay key spacing is not a measurement
of the minimum time required for the next input.

### Sound and walking cadence

Interactive SF1 batches changes to the display at guest retrace edges
(70.086 Hz). Drawing still updates guest pixels immediately.
`make test-graphics` checks that synthetic presentation schedules of 30,
60 and 120 Hz leave identical final pixels. This checks the framebuffer
independently of monitor refresh and physical display latency.

The [mixer](../../src/emul/guest_audio.c) produces 48 mono samples per simulated
millisecond in both interactive and replay modes. SF1 locates commands
within that interval by word index. SF2 timestamps ports at batch
precision. [Interactive playback](../../src/emul/speaker.c) queues 5 ms blocks, initially buffering
at least 20 ms or two callback periods plus one block, whichever is
longer. The queue is capped at 100 ms. SF_TRACE reports underruns.

`make test-guest-audio` compares a tone sample by sample with elapsed
PIT cycles across a divisor change, including the zero encoding for
65,536. It checks a footstep split across two slices, isolation between
mixer instances and the first music tick after overwriting the source
buffer. `make test-audio` also checks playback through SDL's disk driver
with 256, 512 and 1024 sample frames per callback.
These checks establish internal timing consistency. Hardware latency and
DOSBox pitch comparisons still need separate measurements.
Commands at the same sample can still collapse. The audio test verifies
a synthetic 100 ms divisor-1000 tone, a music phrase and a short pulse.

DOSBox's filtered impulse model produced short starport clicks. The
audio probe measures the left channel at 48 kHz with an absolute threshold
of 0.02 on float samples. It groups peaks within 10 ms and keeps bursts
under 2 ms after the intro. In one run the strong portions measured
0.50–0.69 ms in SF1 and 0.69–0.85 ms in SF2. The former 10 ms minimum
is now 30 samples (0.625 ms). This estimates an audible transient.
It does not measure the actual speaker gate interval or reproduce the
filter tail.

Use the [walk tests](../sdl/replay.md#walking-cadence) for a sixteen-step
comparison at 3000 cycles. Both scripts request one second between
Right presses. DOSBox autotype and the SDL audio disk driver do not
guarantee identical guest input times. Measure the gap between clicks
on poses one and four. DOS uses detected audio onsets under 250 ms
apart. SDL uses speaker commands and checks which pose fired each one.

| Game | DOS pairs | DOS range and median (ms) | SDL pairs | SDL range and median (ms) |
| --- | ---: | --- | ---: | --- |
| SF1 | 15 | 124–170, 153 | 16 | 114–171, 143 |
| SF2 | 16 | 115–164, 137 | 16 | 120–169, 142 |

One SF1 pair was missing from the detected audio. The previous two-step
SDL baseline gave 86 and 114 ms in SF1 and 89 and 79 ms in SF2.
The faster half-second DOS input script gave smaller SF2 gaps of
113–124 ms. Changing input spacing changes which timer phases are sampled.
The median check catches large regressions on this script. It cannot
establish matching behavior for every key phase or sustained movement.

### Starport idle animation

[SF1 WF3A9](../../starflt1-out/overlays/PORTMENU-OV.c#L1623) and
[SF2 WF42A](../../starflt2-out/overlays/PORTMENU-OV.c#L1224) check a
40-second deadline and a random draw. Each successful check triggers
four pairs of mask changes with display synchronization, 50 ms and
150 ms waits, and a click on the return pose. The guest can run many
checks between sequences. Their frequency depends on polling speed.

[Idle tests](../sdl/replay.md#live-input-and-idle-tests) measured the first
15 seconds from the first detected idle tap. The short-gap median
includes successive taps 175–250 ms apart so longer pauses do not
dominate the result. DOSBox Staging used fixed 3000 cycles with the
normal core on this Mac. DOS timestamps are click onsets. SDL timestamps
are the return to the initial mask, just before the click.

| Game | DOS median | SDL median | DOS taps | SDL taps |
| --- | ---: | ---: | ---: | ---: |
| SF1 | 214.0 ms | 214 ms | 45 | 49 |
| SF2 | 217.2 ms | 220 ms | 43 | 40 |

These are single input sequences with different random histories.
The short gaps are close. SF1 produced more taps in this window.
Compare multiple seeds and poll counts before changing the idle trigger.
The walking cadence discrepancy above remains separate.

## Earlier host-clock measurements

Starflight benchmarks the computer while displaying the police warning.
[WF069](../../starflt1-out/overlays/GAME-OV.c#L2760) times 100 × 1,000
iterations of a Forth NOP loop. It divides 7,150 by the elapsed time,
applies a minimum of one and writes the result to MPS at 0x5245.
[The call site](../../starflt1-out/overlays/GAME-OV.c#L2866) and the
[Starflight 2 equivalent](../../starflt2-out/overlays/MODGAME.c#L2997)
are useful calibration points. Starflight 2 stores MPS at 0x53a9.

Before the scheduler change I measured five launches of the Starflight 1 reference set on this Apple
Silicon Mac with an optimized temporary build, dummy SDL audio and video,
software rendering and scripted input. The probe logged the divisor at
the [division operation](../../src/emul/call.c#L1364) when the dividend was
0x1bee, then stopped after the store to 0x5245.

| Run | 1 | 2 | 3 | 4 | 5 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Measured loop time in ms | 6 | 5 | 5 | 6 | 6 |
| MPS written by game | 1191 | 1430 | 1430 | 1191 | 1191 |

One millisecond changed the multiplier by about 20%. This does **not**
prove a 20% change in perceived speed. The multiplier compensates for CPU
speed, and subsequent work has a cost too. But [one combat effect](../../starflt1-out/overlays/COMBAT-OV.c#L1995)
runs 12 × MPS NOPs per step, so these readings select 14,292 versus 17,160
iterations. The earlier handler exited on a zero divisor.
The [current handler](../../src/emul/call.c#L1364) uses the
[guest arithmetic model](../../src/emul/sf1_divide.h). Record elapsed time and MPS together. Pinning
MPS alone leaves the cost of every subsequent loop uncontrolled.

## What 3000 cycles means

[DOSBox Staging's CPU documentation](https://www.dosbox-staging.org/preview/dev/0.83/manual/system/cpu/)
describes an approximate emulated instruction budget per millisecond.
The [classic DOSBox configuration](https://www.dosbox.com/wiki/dosbox.conf)
uses different option names. A cycle budget cannot be converted directly
to Forth words per second. One [Step](../../src/emul/call.c#L2868) might
dispatch an addition, an entire block copy, a drawing routine or another
word. Original x86 work per operation varies widely.

Use three controlled runs to distinguish the mechanisms. Begin with
1500, 3000 and 6000 cycles, holding every other setting constant. An
unchanged deadline suggests a clock-based wait. A changing sound sweep
suggests a loop whose progress depends on CPU work. Partial changes may
combine retrace waits, loop calibration and elapsed time. Check the code
path before drawing a conclusion.

## Timing audit

| Mechanism | Original behavior | Current risk and proposed treatment |
| --- | --- | --- |
| Clock reads and waits | [TIME and MS](../../starflt1-out/starflt.c#L8892) read the PC timer and poll a two-word millisecond value. | SF1 SDL now samples the guest timer. Extraction tools retain their earlier behavior. SF2 runs the original code. |
| Processor-dependent loops | The startup benchmark, [damage](../../starflt1-out/overlays/DAMAGE-OV.c#L1426) and [explosions](../../starflt1-out/overlays/DPART-OV.c#L564) use work counts. | Charge deterministic guest time for work. Preserve random draws and loop side effects. A fixed sleep per word distorts long operations. |
| Display synchronization | [DISPLAY-WAIT](../../starflt1-out/starflt.c#L20622) polls a video status bit through a transition sequence. EGA and other modes select different bits. | SF1 EGA yields until the next modeled retrace. SF2 exposes a coarse vertical pulse. Compare against hardware polling and page changes. |
| Simulation and deadlines | [PARALLE](../../starflt1-out/starflt.c#L25464) checks TIME-PASSING. [The hour test](../../starflt1-out/starflt.c#L25383) compares elapsed time against REAL-MS, initially 10,000 ms. | Preserve gating, update order and the strict comparison. The code records the current update time and advances one hour per eligible call. A generic repeating timer could change stardates, energy and encounters. |
| Input | [KEY and polling](../../src/emul/call.c#L953) follow different paths. | SF1 SDL polls without a timeout and yields on blocking reads. Check deadlines with keys delivered near expiry. |
| Speaker and music | [TONE](../../starflt1-out/starflt.c#L8253) programs a timer divisor. [SONG](../../starflt1-out/starflt.c#L23479) sets phrase and note state. | The guest thread renders timed events. Test rapid divisor changes and same-sample events against DOSBox captures. |

## Sound needs three measurements

1. **Pitch.** For a steady PC speaker setting, the expected fundamental is
   approximately 1,193,182 Hz divided by the programmed divisor. Zero encodes
   65,536. The [PC interval timer](https://wiki.osdev.org/PIT) has separate
   timer and speaker channels. The launch divisor of 10,000 predicts about
   119.3 Hz while the gate is open. Measure both the commanded divisor and
   the recorded fundamental where available.
2. **Tempo and duration.** Measure onset, release, rests, phrase length and
   alignment with the screen. The present renderer models the music tick as
   1,193,182 / 65,536, about 18.2 Hz. Verify the actual sequence and tick
   cadence against the selected build. Preserve fractional ticks.
3. **Changing pitch and timbre.** In [combat](../../starflt1-out/overlays/COMBAT-OV.c#L1980)
   one sweep changes divisor, waits for retrace and runs a calibrated loop.
   [Another](../../starflt1-out/overlays/COMBAT-OV.c#L2040) uses random tones
   and a shorter loop. Faster updates can sound higher, lower, shorter or
   rougher even when a held tone stays fixed. Compare a spectrogram and
   the time between tone changes at all three speeds. Also measure the
   [zero-delay footstep](../../starflt1-out/overlays/PORTMENU-OV.c#L1380).
   See the pulse measurements above.

Record speaker gate and divisor writes with guest timestamps and sequence
numbers. Convert intervals to sample positions using an integer remainder
accumulator. Render transitions inside a buffer, retaining phase across
buffers and modeling timer reloads separately. Keep the event producer
slightly ahead of audio consumption. Record underruns. A device sample-rate
change should only change conversion to output samples. If benchmarking
shows CPU-dependent pitch changes, reproduce the causal event sequence.
Globally resampling the soundtrack would also shift stable tones.

## Behavioral reference suite

Use the same build, initial disk state, display mode, crew, location and
input sequence for each comparison. The links identify investigation
points in Starflight 1. Generated code is evidence to check against the
original execution. The timings below are hypotheses until measured.

| Scenario | What to record and compare |
| --- | --- |
| [Launch countdown](../../starflt1-out/overlays/LAUNCH-OV.c#L200) | From first visible 5 to clearing 1, capture each digit, color change, beep onset and release. The observed target is roughly five seconds. See the calculation below. |
| [Launch and return](../../starflt1-out/overlays/LAUNCH-OV.c#L522), [landing](../../starflt1-out/overlays/LAND-OV.c#L462) | Separate countdown, airlock, flight transition, descent, surface control and return. Measure input lockout, audio cues, fuel and final context. Test station and planetary departures separately. |
| [Starport walk](../../starflt1-out/overlays/PORTMENU-OV.c#L1470) | Compare one tap and a held direction. Measure sprite displacement, frame spacing, footstep alignment and time until the next accepted key. The routine mixes DISPLAY-WAIT with MS. |
| [Planetary rotation](../../starflt1-out/overlays/ORBIT-OV.c#L3711) | Track phase increments modulo 48, visible landmarks, pauses and time for one wrap. Count calls to ROTATE separately from host frames. |
| [Surface creatures](../../starflt1-out/overlays/BEHAV-OV.c#L2313) | Record position, turn order, pursuit, attack interval, hit and damage events with the terrain vehicle stationary and moving. Repeat with different numbers of creatures. |
| [Weather](../../starflt1-out/overlays/BEHAV-OV.c#L2438) and [storms](../../starflt1-out/overlays/STORM-OV.c#L611) | The storm counter decrements on eligible calls. Compare onset, duration, flash cadence and injury checks on the same planet. Separate weather simulation from drawing. |
| [In-system and interstellar flight](../../starflt1-out/overlays/HYPER-OV.c#L3928) | Use separate fixed routes. Compare coordinate changes, arrival, fuel, star hours, encounters and steering response. Repeat across nebula boundaries and check [navigation skill delays](../../starflt1-out/overlays/HYPER-OV.c#L3371). |
| [Sensors](../../starflt1-out/overlays/SCIENCE.c#L1304) and [analysis](../../starflt1-out/overlays/ANALYZE-OV.c#L1546) | Timestamp sweep colors, tones, reading availability, result display and next allowed action. The paired 5 ms waits are shorter than a 60 Hz display frame. |
| [Alien ship movement and combat](../../starflt1-out/overlays/COMBAT-OV.c#L3405) | Compare a single vessel and a group. Record each vessel's turn, range, firing, impact, cooldown and damage. The game cycles a vessel index. Running every vessel on every host frame changes difficulty. |
| [Alien communication](../../starflt1-out/overlays/COMM-OV.c#L1410) | Record prompt completion, timer arm, repeat, response acceptance and termination. Test early, just before, at and after expiry, plus no answer. Repeat with short and long messages. |
| [Intro](../../starflt1-out/overlays/MUSIC.c#L928) and extended play | Measure unskipped screens, music changes and skip latency. Run a longer route to compare audio drift, star hours, resource use and encounter order. |

### Launch

Each digit calls [two drawing passes](../../starflt1-out/overlays/LAUNCH-OV.c#L131)
with five 39 ms waits apiece, then waits 100 and 400 ms. That is
`2 × 5 × 39 + 100 + 400 = 890 ms` per digit. The interpreter's
[negative-step loop](../../src/emul/call.c#L2407) includes the lower bound,
so five digits request **4,450 ms** of explicit delays. Drawing, page
transfers, retrace and interpreter work account for additional time to
measure. Do not add an arbitrary 550 ms to force a five-second result.

### Communication

[Field measurements](../sdl/sdl-field-tests.md) compare the SF1 flux loop and
SF2 orbital rotation, surface turns and weather with DOSBox.

See the [SF2 Gorzek measurements](../sdl/sf2-gorzek.md) for a speed-dependent
zero talk threshold, the 15-second reply timer, the 60-second weapon
prompt and the two record updates. The following timings apply to SF1.

SET-TIRED-TIME adds 20,000 ms. The [expiry predicate](../../starflt1-out/overlays/COMM-OV.c#L3404)
uses a strict less-than test, so equality alone does not expire it.
The [response logic](../../starflt1-out/overlays/COMM-OV.c#L4140) also checks
conversation state and repeat conditions. OK-TALK depends on message length
and who is speaking. Measure the interval from timer arming and separately
from the visible prompt. A universal 20-second UI countdown would miss these
distinctions. A [recreated pre-hail scenario](../saves/save-state.md#recreating-a-test-scenario)
can test a new deadline. Testing preservation of a running deadline requires
a checkpoint after the timer has been armed.

## Proposed scheduler

Honor guest writes that restore TIME on menu exit. Rebase the guest
clock against the scheduler at that point so the next TIME read continues
from the restored value. Keep the underlying scheduler monotonic so a guest
clock restore does not replay device events.

Use a single 64-bit virtual timeline with fractional remainders. Track CPU
work, timer ticks, video phase, input and speaker transitions against it.
Keep game time, including STAR-HR and STARDATE, under the original game's
control. Keep host pacing outside the engine.

1. **Pace from monotonic elapsed time.** Run small bounded batches toward a
   target guest time. At 1×, one second of active host time permits one
   second of virtual time. In a test, advance directly to scripted times.
   Sleep when ahead. Do not read wall time from inside a guest primitive.
2. **Charge for work.** Start with a small table for dispatch, branches,
   arithmetic, memory transfers, drawing and I/O. Scale variable work by
   bytes or pixels. Account for nested calls once. Fit costs to the DOSBox
   benchmark and several independent loops. Keep the original calibration
   routine running on this clock. Model its elapsed time even if optimized.
3. **Service the next event in order.** Stop at an input timestamp, video
   edge, timer event, explicit wait deadline or run limit. Split long
   operations where events are observable. Preserve ordering for coincident
   events and test the tie rule at communication cutoffs. Only fast-forward
   a proven idle loop to the next relevant event. Loops that poll keys,
   update RNG or emit tones must retain those effects.
4. **Avoid counting time twice.** An MS deadline starts when that call starts.
   Work inside a wait consumes that same interval. A retrace wait advances
   to the appropriate guest edge and consumes only the remaining wait.
   Recalculate the guest clock after work even when no frame was drawn.
5. **Publish independently.** SDL or Metal displays the newest completed
   frame. Repeat or drop presentations when necessary while retaining all
   simulation work and audio events. Do not run an extra game turn at each
   120 Hz refresh. Bound catch-up per host turn and report sustained overload.
6. **Pause deliberately.** Freeze virtual time and input on app suspension,
   flush stale output and rebase the monotonic host anchor on resume.
   Preserve pending guest deadlines, fractional phases, RNG state and pending
   events in snapshots. A phone interruption should not consume a response
   window. Test guest clock rollover and save/load across a pending timeout.

Keep CPU throughput and whole-game speed as separate controls. A DOSBox-like
CPU profile changes work completed per virtual millisecond. A deliberate
fast-forward option changes the host-to-guest rate and needs its own audio
policy. Keep fast-forward off during compatibility measurements.

## Capture and acceptance plan

The Mac used for this review has DOSBox Staging 0.83.1 installed. Use a
clean configuration and disposable copies of [verified reference files](../media/starflight1-versions.md).
Do not mount the writable reference directories. Start with this proposed
[Staging CPU configuration](https://www.dosbox-staging.org/preview/dev/0.83/manual/system/cpu/).

```ini
[cpu]
core = normal
cpu_cycles = 3000
cpu_throttle = false
```

Select EGA in Starflight 1. Record the effective DOSBox version, core,
machine and video mode, CPU budget, frameskip, audio rate, speaker model,
file hashes and starting save. Lock the configuration for each run. Use
a common time origin for audio, video and input. Preserve captures locally
under `build/timing/`. Keep originals and save data out of Git.

1. **Measure the reference first.** Run each fixture at least five times at
   3000, then repeat at 1500 and 6000. Record medians and ranges. If guest
   memory inspection is available, record MPS and clock values without
   pausing the timed interval. Otherwise label those fields unavailable.
   Use synchronized video and audio for observable events.
2. **Compare equivalent inputs.** Record key-down and key-up relative to a
   named event, such as the first fully displayed prompt. Log both the
   input arrival and when the VM consumes it. For random encounters, use
   matching saves and seeds where possible. Otherwise compare distributions
   over repeated trials and avoid claiming exact replay.
3. **Instrument the native run.** Record guest time, event sequence,
   dispatched word or overlay, MPS, retrace phase, key state, timer
   deadlines, speaker divisor and gate, and relevant game-state changes.
   Buffer logs so logging does not determine game speed.
4. **Fit, then validate on different scenes.** Start with the startup loop,
   launch digits, walking and steady tones. Reserve combat, storms and
   communications as independent tests. A profile that matches launch
   but changes response outcomes fails. If coarse costs fail, refine the
   offending operations or use a PC emulator for the high-fidelity path.
5. **Check host independence.** Replay one native trace headlessly and
   under 60 and 120 Hz presentation, varied audio buffer sizes, 44.1 and
   48 kHz output, muted audio, load spikes, pause and resume. At equal
   virtual times require identical game state, input decisions and speaker
   event sequence. Compare audible output after allowing for device latency.

For an initial review, flag phase markers outside the reference range by
more than a captured frame, sustained pitches off by more than 1%, and
long sequences drifting by more than 1%. These are proposed tolerances.
Report capture resolution and widen or tighten the criteria based on actual
reference jitter. A missed response, extra attack, missing sound or changed
turn order under deterministic replay is a correctness issue regardless
of average frame rate.

SF2's [music overlay](../../starflt2-out/overlays/MUSIC.c#L1329)
also contains a speed benchmark. It still needs independent validation.

## Launch countdown measurements

Run `python3 -B tests/dos_timing.py --countdown` with DOSBox Staging
at 3000 cycles. Allow about three minutes. For SDL run
`python3 -B tests/replay.py 1 --launch` and repeat with game 2.
Both use the same disposable preflight data. The DOS scripts rely on
autotype timing and can miss menu selections. An incomplete pulse train
fails the probe. The scripts enter dummy answers. Discard any resulting
game state.

| Game | Pulses | DOSBox onset gaps (ms) | SDL onset gaps (ms) | SDL tone to next effect (ms) |
| --- | ---: | --- | --- | ---: |
| SF1 | 5 | 942, 1017, 963, 1018 | 983, 989, 988, 989 | 5126 |
| SF2 | 3 | 946, 974 | 963, 1043 | 3236 |

The table shows the first complete capture per game. A second run gave
936, 1021, 967 and 1021 ms for SF1 and 949 and 986 ms for SF2. The original
[SF1 loop](../../starflt1-out/overlays/LAUNCH-OV.c#L201) starts at five
and the [SF2 loop](../../starflt2-out/overlays/LAUNCH-OV.c) at three.
Both program divisor 10000, about 119 Hz. SDL measures guest speaker
gate commands. DOS measures the left channel of the disk driver's
48 kHz stereo float output using a 0.02 threshold. For a pulse that
overlaps the preceding effect in SF1, the detector finds a sustained
run of rising zero crossings 350–450 samples apart. This estimates the
start of stable pitch. The audible envelope can be shorter than the
gate duration. DOS audio time, guest milliseconds and host wall time
need independent calibration.

The SDL launch replays check the pulse count and alternation, the
interval between starts, gate widths and time until the next effect.
The bounds are regression limits for the current SDL profile. These
measurements do not establish DOS-equivalent animation or justify a
global speed adjustment.

## Rapid direction input

Run `python3 -B tests/replay.py 1 --burst` and substitute 2 for SF2.
The scripts send four 40 ms Right presses 80 ms apart. The analogous
DOSBox Staging 0.83.1 autotype uses -p 0.04 with a key release between
presses. `python3 -B tests/dos_timing.py --burst` captures fresh SF1
footsteps. `python3 -B tests/dos_saves.py --burst` checks displacement
after cold load, four presses, DOS resave and SDL continuation. Use the
visible final position because the disk copy of PORTMENU can lag.

SF1 produced six clicks (three strides) in the fresh DOS capture. The
reloaded DOS run advanced two strides. The SDL scripts gave three fresh
and two restored at the tested input phases. Before the change, fresh
SDL processed all four and finished 789 ms after release. The last pose
now finishes 518 ms after release. The game still completes a stride in
progress and can have one more pending. The step count varies with timing.

SF1 XKEYINT at b40e reads port 60h. On a make code it copies BIOS
0040:001c to 0040:001a before chaining to the BIOS handler. This empties
the keyboard buffer. SDL limits this behavior to adjacent arrows while
IRQ 1 points at 0192:b40e to preserve typed input and actions. SF2 has
similar code at b22a, but the cold-load DOS trial took all four steps
twice. Keep its SDL queue unchanged pending wider measurements.

## SF1 flux timing

The HYPER-OV >FLUX-NODE and HYPERMSG-OV WF001 paths both invoke
OVFLUX-EFFECT. Each of 150 frames draws ten dots and issues ten tone
commands. No explicit delay controls the loop. The normal SDL budget
gave a 357 ms gate. At 176 Forth words per millisecond while FLUX-EFFECT
is loaded, the same speaker gate lasts 779 ms. The scheduler continues
to advance input, audio and guest clocks. Existing saves keep the same
base timing profile.

`python3 -B tests/dos_timing.py --flux direct --cycles 1500 3000 6000`
substitutes the effect for PORTM after EGA setup in a disposable copy.
It brackets the loop with TIME 2@ and outputs both samples to a file.
Two runs per setting gave 1593, 769 and 390 ms respectively.
`python3 -B tests/dos_timing.py --flux launch` reaches the same loop
through the preflight launch path and measured 796 ms at 3000 cycles.
These are guest-clock samples. They exclude node setup, destination
updates and the remaining delay until the navigator accepts input.

## SF2 flux timing

Run `make test-dos-flux` for both games or add `--game 2` to either
Python command above to isolate SF2. The SF2 probe checks the PORTM
call at STAR2A offset 0x3dba3 before redirecting it in direct mode.
Both modes verify the 14 loop bytes at STAR2B offset 0x4a6fb and time
the original 150 HYPER-FRAME calls. The launch path retains PORTM.
The patched copy terminates after writing the timestamps.

| DOSBox Staging normal core | Direct SF2 loop | SF2 launch loop |
| --- | ---: | ---: |
| 1500 cycles | 4678 ms | |
| 3000 cycles | 2323 ms | 2320 ms |
| 6000 cycles | 1152 ms | |

Each SF2 measurement repeated twice with the same result. The SDL VGA
launch replay measured 2233 ms from speaker enable to disable, 87 ms
shorter than the DOS launch loop (3.75%). The two boundaries differ by
the timer reads and speaker calls. The regression allows 5% around
2320 ms and checks for 1500 tone commands inside the gate. This is
a local tolerance for this effect. The global CPU budget is unchanged.
The separate variable-length JUMPFX loop, travel between nodes and
the time until controls respond still need independent measurements.
