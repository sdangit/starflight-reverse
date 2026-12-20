# Preserving Starflight timing

See the [implementation plan](implementation-plan.md) and [original timer and resume checks](resume-paths.md).

**Design proposal for review.** Start with the original DOS game running in
DOSBox Staging at **3000 fixed cycles** as the candidate reference. Measure
that experience before choosing engine constants. This is a reproducible
target for comparison, not a claim about a particular 1986 PC. No DOSBox
timing benchmarks of the full suite have been made. The [save audit](save-compatibility.md#the-menu-saves-the-clock-on-the-parameter-stack)
includes a controlled DOSBox menu delay.

## The first problem is already measurable

Starflight benchmarks the computer while displaying the police warning.
[WF069](../starflt1-out/overlays/GAME-OV.c#L2760) times 100 × 1,000
iterations of a Forth NOP loop. It divides 7,150 by the elapsed time,
applies a minimum of one and writes the result to MPS at 0x5245.
[The call site](../starflt1-out/overlays/GAME-OV.c#L2866) and the
[Starflight 2 equivalent](../starflt2-out/overlays/MODGAME.c#L2997)
are useful calibration points. Starflight 2 stores MPS at 0x53a9.

I measured five launches of the Starflight 1 reference set on this Apple
Silicon Mac with an optimized temporary build, dummy SDL audio and video,
software rendering and scripted input. The probe logged the divisor at
the [division operation](../src/emul/call.c#L1178) when the dividend was
0x1bee, then stopped after the store to 0x5245.

| Run | 1 | 2 | 3 | 4 | 5 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Measured loop time in ms | 6 | 5 | 5 | 6 | 6 |
| MPS written by game | 1191 | 1430 | 1430 | 1191 | 1191 |

One millisecond changed the multiplier by about 20%. This does **not**
prove a 20% change in perceived speed. The multiplier compensates for CPU
speed, and subsequent work has a cost too. But [one combat effect](../starflt1-out/overlays/COMBAT-OV.c#L1995)
runs 12 × MPS NOPs per step, so these readings select 14,292 versus 17,160
iterations. The [division handler](../src/emul/call.c#L1178) also exits on a
zero divisor. A faster host or an optimization that skips the benchmark
could expose that failure. Record elapsed time and MPS together. Pinning
MPS alone leaves the cost of every subsequent loop uncontrolled.

## What 3000 cycles means

[DOSBox Staging's CPU documentation](https://www.dosbox-staging.org/preview/dev/0.83/manual/system/cpu/)
describes an approximate emulated instruction budget per millisecond.
The [classic DOSBox configuration](https://www.dosbox.com/wiki/dosbox.conf)
uses different option names. A cycle budget cannot be converted directly
to Forth words per second. One [Step](../src/emul/call.c#L2809) might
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
| Clock reads and waits | [TIME and MS](../starflt1-out/starflt.c#L8892) read the PC timer and poll a two-word millisecond value. | [TIME](../src/emul/call.c#L1711) uses gettimeofday, truncates to 32 bits, and accelerates non-SDL builds 10×. Derive both words from virtual elapsed time. Preserve high word at 0x188, low at 0x18A, wrap and guest comparison semantics. |
| Processor-dependent loops | The startup benchmark, [damage](../starflt1-out/overlays/DAMAGE-OV.c#L1426) and [explosions](../starflt1-out/overlays/DPART-OV.c#L564) use work counts. | Charge deterministic guest time for work. Preserve random draws and loop side effects. A fixed sleep per word distorts long operations. |
| Display synchronization | [DISPLAY-WAIT](../starflt1-out/starflt.c#L20622) polls a video status bit through a transition sequence. EGA and other modes select different bits. | [The emulator](../src/emul/call.c#L2008) presents a frame immediately. Model the measured guest video phase. A call during an active retrace must observe the proper subsequent edges. Host refresh is independent. |
| Simulation and deadlines | [PARALLE](../starflt1-out/starflt.c#L25464) checks TIME-PASSING. [The hour test](../starflt1-out/starflt.c#L25383) compares elapsed time against REAL-MS, initially 10,000 ms. | Preserve gating, update order and the strict comparison. The code records the current update time and advances one hour per eligible call. A generic repeating timer could change stardates, energy and encounters. |
| Input | [KEY and polling](../src/emul/call.c#L708) follow different paths. | [SDL polling](../src/emul/graphics.c#L615) may wait 1 ms per poll. Give the VM a nonblocking timestamped queue. Keep deadlines alive while polling. A blocking read should suspend only the work the guest actually blocks. |
| Speaker and music | [TONE](../starflt1-out/starflt.c#L8253) programs a timer divisor. [SONG](../starflt1-out/starflt.c#L23479) sets phrase and note state. | [The SDL callback](../src/emul/speaker.c#L54) advances its own music clock. Rapid tone updates may collapse into the last value seen by a callback. Preserve each timed change and test against captures. |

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
3. **Changing pitch and timbre.** In [combat](../starflt1-out/overlays/COMBAT-OV.c#L1980)
   one sweep changes divisor, waits for retrace and runs a calibrated loop.
   [Another](../starflt1-out/overlays/COMBAT-OV.c#L2040) uses random tones
   and a shorter loop. Faster updates can sound higher, lower, shorter or
   rougher even when a held tone stays fixed. Compare a spectrogram and
   the time between tone changes at all three speeds. Also measure the
   [zero-delay footstep](../starflt1-out/overlays/PORTMENU-OV.c#L1380).
   The current 10 ms minimum pulse is a workaround, not a measured duration.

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
| [Launch countdown](../starflt1-out/overlays/LAUNCH-OV.c#L200) | From first visible 5 to clearing 1, capture each digit, color change, beep onset and release. The observed target is roughly five seconds. See the calculation below. |
| [Launch and return](../starflt1-out/overlays/LAUNCH-OV.c#L522), [landing](../starflt1-out/overlays/LAND-OV.c#L462) | Separate countdown, airlock, flight transition, descent, surface control and return. Measure input lockout, audio cues, fuel and final context. Test station and planetary departures separately. |
| [Starport walk](../starflt1-out/overlays/PORTMENU-OV.c#L1470) | Compare one tap and a held direction. Measure sprite displacement, frame spacing, footstep alignment and time until the next accepted key. The routine mixes DISPLAY-WAIT with MS. |
| [Planetary rotation](../starflt1-out/overlays/ORBIT-OV.c#L3711) | Track phase increments modulo 48, visible landmarks, pauses and time for one wrap. Count calls to ROTATE separately from host frames. |
| [Surface creatures](../starflt1-out/overlays/BEHAV-OV.c#L2313) | Record position, turn order, pursuit, attack interval, hit and damage events with the terrain vehicle stationary and moving. Repeat with different numbers of creatures. |
| [Weather](../starflt1-out/overlays/BEHAV-OV.c#L2438) and [storms](../starflt1-out/overlays/STORM-OV.c#L611) | The storm counter decrements on eligible calls. Compare onset, duration, flash cadence and injury checks on the same planet. Separate weather simulation from drawing. |
| [In-system and interstellar flight](../starflt1-out/overlays/HYPER-OV.c#L3928) | Use separate fixed routes. Compare coordinate changes, arrival, fuel, star hours, encounters and steering response. Repeat across nebula boundaries and check [navigation skill delays](../starflt1-out/overlays/HYPER-OV.c#L3371). |
| [Sensors](../starflt1-out/overlays/SCIENCE.c#L1304) and [analysis](../starflt1-out/overlays/ANALYZE-OV.c#L1546) | Timestamp sweep colors, tones, reading availability, result display and next allowed action. The paired 5 ms waits are shorter than a 60 Hz display frame. |
| [Alien ship movement and combat](../starflt1-out/overlays/COMBAT-OV.c#L3405) | Compare a single vessel and a group. Record each vessel's turn, range, firing, impact, cooldown and damage. The game cycles a vessel index. Running every vessel on every host frame changes difficulty. |
| [Alien communication](../starflt1-out/overlays/COMM-OV.c#L1410) | Record prompt completion, timer arm, repeat, response acceptance and termination. Test early, just before, at and after expiry, plus no answer. Repeat with short and long messages. |
| [Intro](../starflt1-out/overlays/MUSIC.c#L928) and extended play | Measure unskipped screens, music changes and skip latency. Run a longer route to compare audio drift, star hours, resource use and encounter order. |

### Launch

Each digit calls [two drawing passes](../starflt1-out/overlays/LAUNCH-OV.c#L131)
with five 39 ms waits apiece, then waits 100 and 400 ms. That is
`2 × 5 × 39 + 100 + 400 = 890 ms` per digit. The interpreter's
[negative-step loop](../src/emul/call.c#L2282) includes the lower bound,
so five digits request **4,450 ms** of explicit delays. Drawing, page
transfers, retrace and interpreter work account for additional time to
measure. Do not add an arbitrary 550 ms to force a five-second result.

### Communication

SET-TIRED-TIME adds 20,000 ms. The [expiry predicate](../starflt1-out/overlays/COMM-OV.c#L3404)
uses a strict less-than test, so equality alone does not expire it.
The [response logic](../starflt1-out/overlays/COMM-OV.c#L4140) also checks
conversation state and repeat conditions. OK-TALK depends on message length
and who is speaking. Measure the interval from timer arming and separately
from the visible prompt. A universal 20-second UI countdown would miss these
distinctions. A [recreated pre-hail scenario](save-state.md#recreating-a-test-scenario)
can test a new deadline. Testing preservation of a running deadline requires
a checkpoint after the timer has been armed.

## Proposed scheduler

Honor guest writes that restore TIME on menu exit. Rebase the guest
clock against the scheduler at that point so the next TIME read continues
from the restored value. SDL currently overwrites both words from host
wall time on each read. Keep the underlying scheduler monotonic so a guest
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
clean configuration and disposable copies of [verified reference files](starflight1-versions.md).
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

The [SF2 SDL runner](../src/emul/sf2.c) currently budgets 15,000 emulated
instructions per 5 ms slice and advances the BIOS timer at the nominal
PIT rate. VGA retrace is approximated. These are provisional settings.
Unicorn instruction counts are not equivalent to DOSBox cycles. Repeat
calibration independently for Starflight 2. Its [music overlay](../starflt2-out/overlays/MUSIC.c#L1329)
also contains a speed benchmark. Sharing the clock implementation does not
establish that either game should use the other's profile.
