# SDL replay baseline

Run from the repository root with the [reference files](../../README.md#building-and-running-on-macos).
The SF1 target needs SDL2. SF2 also needs Unicorn and its VGA resources.

```sh
make test-replay
make test-replay-sf1
make test-replay-sf2
```

The first command runs both games. The [runner](../../tests/replay.py)
checks the source SHA-256 values before and after each process, selects
dummy SDL drivers and runs each script twice. It compares the ordered
traces and reports the first different record. The two traces per game
are overwritten in the ignored build/replay directory. Preserve one
before changing the runtime to detect a repeatable regression.

```sh
cp build/replay/sf1-1.trace build/replay/sf1-before.trace
# After changing the runtime
make emulatesdl1
python3 -B tests/replay.py 1 --compare build/replay/sf1-before.trace
```

Use game 2 and the SF2 paths for the equivalent comparison. The default
test also checks specific observations so that two identical failed runs
cannot pass merely by matching each other.

| Script | Scripted actions | Expected outcome |
| --- | --- | --- |
| [SF1](../../tests/sf1.keys) | EGA, advance intro, right twice, Escape, 9 | Walker moves from (16,99) to (28,99). Confirm the menu image before ending unsaved |
| [SF1 Options](../../tests/sf1-options.keys) | Escape, 2, move right, Escape, 1, acknowledge | Restore the frame, move, write both stack blocks to RAM and exit |
| [SF1 docking](../../tests/sf1-dock.keys) | Enter docking bay, select another officer, resume through Options and move selection back | Verify the dissolve, cockpit frames and menu return |
| [SF1 launch](../../tests/sf1-launch.keys) | Launch, select Navigator, maneuver right six times and return to the bridge | Check starfield, system coordinates and Options |
| SF1 `--orbit` | Reuse the launch prefix, move right, left and down four times | Verify context 5 → 1 → 2 → 1 → 2, seven sampled positions and return to bridge |
| [SF1 Ship Configuration](../../tests/sf1-config.keys) | Walk to (76,46), enter, buy two cargo pods, exit and move up | Pod masks 0, 1, 3 give masses 100, 110, 120 tons. Walker returns to (76,46) and reaches (76,52) before Escape |
| [SF2](../../tests/sf2.keys) | VGA startup, advance intro, right twice, Escape, option 2, acknowledge | Walker moves from (6,82) to (18,82). Both completed LASTSAVE files match the live RAM disks byte for byte at exit |
| [SF2 launch](../../tests/sf2-launch.keys) | Launch, maneuver, return to home orbit, depart again without disembarking and save | Verify the guest divide handler, continued movement and both RAM archives |

Each input line contains decimal milliseconds and a decimal key separated
by a space. Times increase in multiples of 5 below 90000. The default
timeout is 30 seconds. Later scripts have five seconds after the last key. Use ASCII
for normal keys and 256 plus the DOS scan code for extended keys. Right
is 333. The pending key stays available until consumed. A later key can
be delayed, so compare scheduled, delivered and consumed times separately.
The SDL executables accept `--replay tests/sf1.keys` or the corresponding
SF2 file. These are bounded diagnostic runs with game-specific stopping
conditions. The Python wrapper adds source validation and assertions.

## Evidence from the first scripts

Each basic two-step run observes the initial walker and two repetitions of slots
3, 4, 5, 4, 3, 0. The [observer](../../src/emul/replay.c) checks the active
overlay, source segment, dimensions, table bounds and stride. It records
the live mask fingerprint before the SF1 software blit or SF2 driver call.
Both games produced the same relative positions and masks across all
13 draws. Filtering out the added walker events reproduced the previous
traces exactly on this setup. This covers rightward motion. Leftward movement, occlusion and post-load
reconstruction remain open.

## SF1 starport and Personnel

Run `python3 -B tests/replay.py 1 --personnel` to compare the visible EGA
frame at rest, after walking and inside Personnel. The replay checks the
whole image because walker poses and input still work on a blank screen.
[PORT-PIC](../../starflt1-out/overlays/PORTMENU-OV.c#L1674) draws to the
hidden page before `SCR-RES` copies it to the display. Drawing to the
display during preparation lets the subsequent copy erase the scene.
The 72×120 cockpit view has a separate row table.

## Ship Configuration

Run `python3 -B tests/replay.py 1 --config` separately or as part of
`make test-replay-sf1`. The original +BIT at 4af3 counts set bits in a
16-bit cell. [(.MASS)](../../starflt1-out/overlays/SHIPGRPH-OV.c#L219)
adds ten tons per occupied pod bay. The replay samples the SHIP record
at offsets 1f and 27 while CONFIG-OV is active. The purchases stay in RAM.
The test selects Exit in the menu and moves the walker before sending
Escape and selecting 9.

## SF1 Options and docking

Run `python3 -B tests/replay.py 1 --options` or `python3 -B tests/replay.py 1 --dock`.
Both are included in `make test-replay-sf1`. The first checks the original
EGA screen conversion and restore, then the save acknowledgement and
writes at STARA.COM offsets 131072 and 132096. All changes stay in RAM.
The dock test uses temporary copies and sets a short ship name, crew
name and crew status for the already referenced first crew slot. This
exercises preflight and the cockpit without requiring a saved campaign.

The port dissolve uses LPLOT. The cockpit draws into a separate 72 by
120 pixel view before V>DISPLAY copies it into the console at (4,72).
The docking test compares the selected officer before and after Resume.

## SF1 launch and system movement

Run `python3 -B tests/replay.py 1 --launch` or `make test-replay-sf1`.
The [launch script](../../tests/sf1-launch.keys) uses the same disposable
preflight setup, selects Captain and launches. It enters dummy answers at
the security prompts and follows the game's retry path. Discard this state
because those answers may affect later play.

Both games check [countdown cadence](../runtime/timing.md#launch-countdown-measurements)
in their launch replays. After countdown the game populates the icon list. The missing `!IB`
handler stopped execution at this point, before FLUX could draw the
starfield. The test checks 150 view transfers with at least 140 distinct
images and a final clear. This measures guest drawing. Physical display
refresh and DOS timing remain unverified.

The script returns from Captain to the bridge, selects Navigator and
Maneuver, and leaves orbit. The system map previously stopped in
`BIT` when the interpreter encountered `2^N`. During SET-DESTINATION
in context 2, the test samples XABS and YABS at `5dae` and `5db9`.
Six right inputs must produce six unit increases in X with Y unchanged.
The replay then returns to the bridge controls and exits unsaved through
Options. This fixture does not validate cold reload, interstellar travel
or the long-term effects of the security prompts.

## SF2 return to home orbit

Run `python3 -B tests/replay.py 2 --launch` or `make test-replay-sf2`.
The runner stages the verified inputs and VGA resources in a temporary
directory. It names the ship at STAR2B offset `22b7c` and sets the name
and status of the first crew slot at `227ae`, using the same disposable
setup as SF1. The scripted inputs include a dummy navigation calibration
answer. No test state is carried into a normal session.

The flight script enters the docking bay, launches, selects Navigator
and flies right, left and down. The guest reports contexts 5 → 1 → 2 →
1 → 2. It briefly returns to home orbit and flies out again without
disembarking. On this path [WDB7E](../../starflt2-out/overlays/HYPER-OV.c)
scales the ship's coordinates for the auxiliary display using WDA00.
The divisor reaches zero. The Forth chain goes through `*/`, `*/MOD`,
`M/` and `U/MOD` to `DIV BX` at `0193:11f0` with SI `1153`.

At setup the [guest SET0/ routine](../../starflt2-out/starflt.c) deliberately
divides by zero to select its exception handler. The SF2 runtime uses
8086 return addresses. It saves the IP following the division and
dispatches the installed vector through the guest interrupt frame.
The startup probe selects `0193:01c7`, where the original program clears
AX and DX and executes IRET. [The runtime](../../src/emul/sf2.c) checks
14 known DIV and IDIV sites for zero divisors and quotient overflow
before Unicorn executes them. It checks instruction bytes because
overlay addresses are reused. Valid divisions execute normally.
An unexpected vector still fails with diagnostics.

The regression checks four divide exceptions and four returns with
AX and DX zero, including one case with AX initially `0024`. It checks
two subsequent changes in YABS at fixed XABS and a successful RAM-only
Save & Quit. The archive check compares both LASTSAVE files to their
live disk images. The test does not establish DOS timing parity or
exercise every possible arithmetic overflow.

### SF2 diagnostics

Set `SF_COMM_TRACE=1` to trace changes in talk probability, alien posture,
communication deadlines and termination flags. The trace includes the
two separate weapon record changes. See [Gorzek](sf2-gorzek.md).

Normal terminal output includes guest milliseconds, named overlay
loads, context transitions, handled divide exceptions and DOS exits.
[DAMAGE-OV](../../starflt2-out/overlays/DAMAGE-OV.c#L1107) calls the same
GAME OVER routine for hull destruction and crew death. It waits for
input and calls `BYE`. The reference executable terminates via INT 20h.
The emulator identifies the cause at BIOS keyboard polling by checking
the active overlay and the two Forth return addresses. An overlay load
alone cannot identify a death or its cause.

Set
`SF_TRACE=1` for record reads, disk writes, periodic registers and
possible Forth callers on a divide exception. Fatal guest errors include
the same diagnostic context even without verbose tracing. Forth mixes
data and return addresses. Caller names are estimates using the current
dictionary and stop at the MODULE boundary. The replay logs in
`build/replay/sf2-launch-{1,2}.trace` include the guest registers
immediately before and after division faults.

## Live session recordings

Use `--record PATH` with either game to record an interactive session.
A new file is required. Existing files are never overwritten. One file
covers one invocation, including any SF2 Save & Resume operations. Start
a second file after Save & Quit. A window close ends a recording without
making an extra save. Recording is opt-in. Local `.sfr` files are ignored
by Git and can include character names and other text entered in the game.

The SFR1 header identifies the game, slot, initial generation (zero for
a new game) and credit policy. Value 1 preserves the mounted balance,
2 applies `--dev` even on resume and legacy 0 applies the bonus only
on a fresh start. SF2 EGA and CGA recordings use SFR2, which appends
the driver's number (1 for EGA, 2 for CGA). Playback selects it before
loading assets. SF1 records the original menu input. Old SF1 recordings
made before packed video support may diverge in modes 1 through 4.
The next row fingerprints the mounted disk pair. Each translated key event has its original guest
millisecond. Negative arrow codes release a direction, zero cancels
pending keys on focus loss, and −1 closes the window. Equal timestamps
are processed in arrival order. Each second records fingerprints of
the 64 KiB guest data segment and framebuffer. The trailer checks the
final memory, frame and both working disk images. These are diagnostic
fingerprints. The save store verifies the generation separately.

`--playback PATH` needs the matching media and build. When the session
started from a save, it also needs that exact generation in the original
slot. It opens the database read-only, validates the pair and closes the
database before guest execution. It reports the first failed checkpoint
or an incomplete file and returns a failure status. It does not verify
physical output latency or audio. An interrupted recording can provide
a trace prefix but cannot pass the final comparison.

The recorder streams input with one line of lookahead. The 90-second
and 4096-event limits apply only to the older `--replay` test scripts.
`make test-sessions` feeds SDL events into test builds and validates
playback with the ordinary executables. The tests use temporary slots
and check that the databases remain byte-identical across playback.

## SF1 startup text

FORTHOUGHT begins on the last row of an 80 × 25 page. Its first two
TYPE calls form a single copyright line. Two carriage returns each
scroll the screen by one row. The resulting copyright and version lines
occupy rows 22 and 23, counting from zero. Rendering from the guest text
page also preserves the cursor location across successive writes.
`make test-graphics` exercises a short >VMOVE, V! and two scrolls.
`make test-saves` checks the banner and mode menu fingerprints on new
and restored sessions at 250 and 750 ms.

## Planet clipping and starport restoration

Run `python3 -B tests/replay.py 1 --edge` to leave the home planet,
fly until only its rim is visible and steer back toward it. The test
checks all 28 positions and four frame fingerprints from 72 to 76 seconds.
At 74 seconds the planet is centered at (−24, 60) in a 72 × 120 view.
Only five columns at the widest part should be visible.

SF1's EGA driver at STARA.COM offset `0x36560` builds pairs of inclusive
horizontal endpoints. Driver offset `0xb53` stores LEFT−1 when a row ends
before the left boundary. When LEFT is zero this becomes byte `0xff`.
Offset `0x487` skips spans ending beyond RIGHT. Drawing through 255
instead produced full-width bands. `make test-resume` compares scan data
against the original ARC routine in Unicorn at all four edges.
`make test-graphics` checks the resulting pixels on both sides.

For the starport, `make test-saves` compares frames before and after
two horizontal or vertical steps with an uninterrupted run. The SF1
walker restores the background from the game's hidden page. Keeping a
separate process-local copy could leave the old walker behind on reload.

See also the [SF1 victory route and automated award tests](sf1-endgame.md).

## Walking cadence

```sh
python3 -B tests/replay.py 1 --walk
python3 -B tests/replay.py 2 --walk
python3 -B tests/dos_timing.py --walk
```

Each SDL script sends sixteen individual Right presses one second apart.
It checks the masks and positions for every stride, two clicks per stride
and the usual stop condition. A 20 ms tolerance around each [measured
DOS median](../runtime/timing.md#sound-and-walking-cadence) allows for different
starting phases while catching the earlier short gaps. The last command
runs DOSBox Staging on disposable copies and prints audio onset data.
Use gaps below 250 ms to exclude pauses between strides.

## Live input and idle tests

Live arrow input ignores host repeat events. The shared SDL event pump
runs every simulation millisecond, including during guest waits. A press
is queued once. Both games wait 500 ms after the first read, then follows a 33 ms
repeat clock. An overdue read delivers one repeat and skips missed pulses.
See [held-arrow calibration](sdl-field-tests.md#held-arrows-at-3000-cycles).
There is no catch-up loop. Releasing the key or losing focus cancels
repetition. While SF1 installs XKEYINT, a new direction replaces the
last unconsumed direction. Text and action keys stay ordered. SF2
preserves discrete taps, consistent with its DOS cold-load trial.
See [the burst measurements](../runtime/timing.md#rapid-direction-input). Scripted input normally supplies individual guest commands.
The `--hold` scripts use `+333` and `-333` for Right down and up. A 3.5 s
hold produced 13 strides in each game. The final pose finished 209 ms
after release in SF1 and 268 ms in SF2.

`make test-graphics` runs the live input tests against both SDL backends.
It covers bursts of 1,000 host repeats, peeking without consuming,
release after a long animation, rapid taps, direction changes and loss
of focus. The following tests add a minute before Escape, verify groups
of four taps and compare the masks of both animation poses.

```sh
python3 -B tests/replay.py 1 --idle
python3 -B tests/replay.py 2 --idle
python3 -B tests/dos_timing.py --idle
```

The DOS test uses 77 seconds per game. See the [idle comparison](../runtime/timing.md#starport-idle-animation).

The trace includes the input hashes, runtime profile, guest key reads,
disk write payload fingerprints, audio commands and 250 ms checkpoints.
Checkpoints sample the original program segment, seed, guest time, overlay,
context, handlers, execution position and software framebuffer. SF1's pc
field is the next threaded token and SF2's is the linear x86 address.
The offline mixer fingerprints complete 250 ms blocks of 48 kHz mono
samples. These compact fingerprints can detect changes but cannot replace
full snapshots. Standard replays retain only diagnostics.

## Limits

- The [initial calibration](../runtime/timing.md) uses 384 Forth steps per ms in
  SF1 and 3090 Unicorn instructions per ms in SF2. Both use the same
  work budgets for live play and replay. Compare traces within a backend
  and version. The scripts also check elapsed startup time and final MPS.
- The guest thread advances the mixer in both modes. SF1 assigns sample
  offsets by word index and SF2 uses 1 ms batches. The final incomplete
  audio block is omitted. Matching PCM blocks do not establish device
  fidelity or DOS pacing.
- Guest shutdown, unsupported operations outside these paths, suspend
  and restart still need work before embedding either backend in an app.


The SF1 target also compares changed disk ranges from both runs of each
route and checks the [overlay byte inventory](../runtime/sf1-opcodes.md#5-gameplay-and-disk-changes).
The `.writes` files in `build/replay` contain offsets, lengths and half-open
changed ranges. Default replay disk changes remain in RAM. The separate
[save tests](../saves/save-state.md#sdl-version-1) specify a temporary directory
to persist and reload isolated replay generations.
