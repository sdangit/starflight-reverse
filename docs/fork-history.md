# From disassembly to two playable Starflight references

The first conspicuous failure on the way out of the starport was a grey
screen. The transporter made a sound. A keypress returned the player to
the terminal. The last useful clue was `unknown opcode 0x90ad`.

That number was the address of `V>DISPLAY`, the Forth word that transfers
the cockpit view to the screen. The game knew how to call it. The SDL
interpreter had no implementation. The same distinction between *finding*
a routine and *reproducing what it does* explains much of this fork.

Both games have now been played to completion on Apple Silicon. In each
case a player also exported a late-game SDL save, resumed in a separate
DOS installation and triggered the ending there. These are the strongest
end-to-end checks we have. The [field log](sdl/sdl-field-tests.md) records
the routes, negative outcomes and remaining limits.

### Reading guide

- [Upstream baseline](#where-upstream-ends-and-the-fork-begins) and [game editions](#the-disks-were-our-first-debugging-problem)
- [Interpreter fixes](#repairing-the-sf1-interpreter), [writable data](#what-looked-immutable-but-was-writable) and [divide exceptions](#why-a-divide-by-zero-could-be-normal)
- [Display and audio](#reconstructing-what-the-player-sees-and-hears), [timing](#timing-can-change-a-story-outcome) and [saves](#what-a-successful-save-means)
- [Research sources and repeatable checks](#how-to-evaluate-the-evidence)

## Where upstream ends and the fork begins

Our baseline is [s-macke's revision 07a3392](https://github.com/s-macke/starflight-reverse/tree/07a3392933214419d935961675c65ffa36fe57f4).
Upstream mapped the disks, decoded threaded Forth, recovered names, generated
C listings and built an SF1 interpreter with SDL graphics. Its
[Makefile](https://github.com/s-macke/starflight-reverse/blob/07a3392933214419d935961675c65ffa36fe57f4/Makefile)
builds disassemblers for both games and an SDL executable for SF1. The
generated C remains valuable for following callers and naming data. Neither
playable build compiles those listings into the game.

| Area | What this fork changed | How we checked it |
| --- | --- | --- |
| SF1 | Extended the [interpreter](../src/emul/call.c), corrected word semantics and implemented missing graphics, arithmetic and disk operations | Compared individual words with original x86, then replayed gameplay |
| SF2 | Built a [second runtime](../src/emul/sf2.c) that executes the original 16-bit program and R2 graphics driver in Unicorn | Compared guest memory, interrupts, video planes and saves with DOSBox |
| Both | Added macOS builds, guest clocks, PC speaker output, versioned saves, recording and playback | Ran component tests, scripted routes, failure injection and manual campaigns |

We distinguish defects reproduced in upstream code from problems discovered
while developing the new hosts. For example, a missing SF1 dispatcher entry
is an upstream gap. The SF2 interrupt failure described below happened in
the new Unicorn host.

## The disks were our first debugging problem

A file hash can tell us whether two copies agree. It cannot tell us whether
either contains a clean campaign. A new game clears selected fields and
skips the continuation loader. It still uses player and world records from
the working files. We checked the directory layout, walked linked records,
inspected crew and equipment, and compared reset templates and installer
payloads. Three findings changed how we handle inputs.

- **SF1.** The loose reference trio matches the eXoDOS and GOG templates.
  TDC uses another layout. In its [a1] copy the startup flags were clear,
  yet we found six crew, a named ship and 80,560 credits. The executable
  also contains a demo ending. We excluded that copy from reset templates.
  [Edition comparison](media/starflight1-versions.md) · [Starting records](media/start-and-resume.md)
- **SF2.** Seven pods looked like prior progress. The configuration code
  counted six cargo bays and a jump pod. All eight supplied sets and the
  loose copy agreed on the equipment. The testing credit also appears in
  every examined MODGAME payload. We fixed the text scrolling and kept
  the credit and equipment. [SF2 evidence](media/starflight2-versions.md)
- **Changed bytes need context.** Two TDC differences fall inside STP-OV,
  which prompts for the security code. We have not established their
  effect. A known location alone cannot tell us whether an edit is safe.
  [STP-OV investigation](media/starflight1-versions.md#what-stp-ov-does)

## Repairing the SF1 interpreter

FORTHOUGHT 2.52 left an executable runtime in both games. The original
`NEXT` fetches a threaded cell, follows its code field and transfers control.
Upstream's two-level lookup matched that basic mechanism. The problems
appeared in the details of individual words and in which state the host
consulted when dispatching them.

The original README says the interpreter survived without the compiler.
We tested that claim by running the shipped `LITERAL` and `COMPILE` words
in private memory. They emitted a six-byte definition that returned 42
through four paths, including a rebound vector. That establishes that
working compiler operations survived in both executables. It says nothing
about whether the complete development environment can be reconstructed.
[Experiment and kernel comparison](runtime/forthought.md#what-survives)

### Turning crash reports into an inventory

The numbers printed as unknown opcodes in SF1 are guest code addresses.
The instruction pointer usually points two bytes beyond the calling cell.
Looking up that cell in the active overlay yielded a reproducible chain
from a player's action to an absent implementation.

| Player action | Missing word in upstream | What the game needed |
| --- | --- | --- |
| Enter Ship Configuration | `4af3` · `+BIT` | Count set bits in a 16-bit mask for ship mass |
| Enter the docking bay | `90ad` · `V>DISPLAY` | Transfer the separate cockpit view |
| Finish the launch countdown | `9aba` · `!IB` | Store an icon byte while rebuilding the map |
| Maneuver in the system | `4910` · `2^N` | Construct a bit mask using the original rotate and carry behavior |
| Convert an EGA screen for Game Options | `6cd6` · `E>CGA` | Translate palette entries where upstream stopped at a TODO |

We then scanned 6,256 definitions against the preprocessed SDL dispatcher.
The earlier audit found 65 missing addresses, including 44 used at 153
direct call sites. The current inventory has **274 of 278 addresses**
and covers every resolved direct call. A single implementation can serve
many words. Counting switch cases measures dispatch coverage only.

Four addresses remain outside the switch. Three have no established
executable path in the scan. The fourth is the keyboard interrupt routine,
whose effect SDL models through the installed vector. Eight unresolved
sites and hardware approximations remain documented. Computed calls and
rebinding still need runtime evidence. [Audit and exceptions](runtime/sf1-opcodes.md)
· [Address table](runtime/sf1-opcodes.csv) · [Unresolved sites](runtime/sf1-gaps.csv)

### A handler can exist and still be wrong

We ran small cases against the shipped x86 and compared the results with
the C interpreter. Four examples show why preserving the original
word names and translating their apparent meaning was insufficient.

| Word | What changed |
| --- | --- |
| `(/LOOP)` | Wrap the addition to 16 bits and compare **unsigned**. The old signed comparison could end a loop at index 2 with limit 0x8000. Other loop words retain their signed comparisons. |
| `DIGIT` | Match the original conversion and base check. The old code rejected A in hexadecimal and accepted 2 in binary. |
| Deferred execution | Follow the live user vector even if the generated table has no name for its target. |
| `(FIND)` | Search the supplied vocabulary and respect immediate and hidden flags. A newer definition of DUP must be able to shadow the resident one. |

These differences were reproduced independently of the reported crashes.
The [word comparisons](runtime/forthought.md#where-the-upstream-interpreter-diverged)
and [test harness](../tests/resume_paths.py) preserve those distinctions.

The suite also compares 193 additional primitive cases and 124 threaded
gameplay cases. For example, 40 cases exercise `?INVIS`, which checks
whether a point is in view. The original tests the sign bit after a
wrapped subtraction on one edge and uses a signed comparison on the
other. Ordinary unsigned bounds checks disagreed with the guest.
[Behavioral checks](runtime/sf1-opcodes.md#behavioral-checks)

## What looked immutable but was writable

There are three separate questions here. Can the game change a value in
memory? Can that memory reach disk? Will the next session use the value?
We found different answers even within the same file.

**A Forth constant can have a writable parameter cell.** We found
[47 direct stores to 29 cells](research/sf1-constant-stores.csv), including
flight and rule-system state. In `>EXPERT`, the guest writes limits and
pointers, then uses the new limits immediately to compute two more pointers.
Replacing those reads with the initial numeric values in a native port
would change the program. The [source recovery tests](research/source-recovery.md#runtime-writes-to-constants)
exercise these writes, including MAXSPEED. In HYPER-OV the cell
starts at 12. In context 4 the [tested speed calculation](../tests/resume_paths.py#L278)
writes 6 with one vessel, 3 with two and 2 with seven. A literal 12
would silently change flight behavior.

**An overlay carries variables as well as instructions.** Across six SF1
routes, 96 distinct STARB bytes changed inside indexed overlays. They
included walker state, navigation data and a starfield buffer. All 96
fell in inferred variable bodies. Inverting them in a disposable copy
left the disassembly index unchanged. That supports our classification
for those bytes. It does not establish that all remaining bytes are fixed.
[Overlay experiment](runtime/sf1-opcodes.md#5-gameplay-and-disk-changes)
· [Per-overlay results](runtime/sf1-overlay-writes.csv)

**A saved stack can outlive its expected location.** On a second SF1
save, 222 bytes inside GAME-OV on B matched the previous return-stack
record on A exactly. The overlay had staged the stack there. In both
games we also found a surface routine writing a two-byte value at offset
17 of a 16-byte record. A serializer limited to nominal record widths or
the named SAVE region would miss these writes.
[Stack evidence](saves/save-compatibility.md#a-disk-overlay-can-contain-live-variables)
· [Cross-record store](saves/disk-write-findings.md#a-store-can-cross-into-the-next-record)

The old SF1 transfer code also checked reads and writes against B's
size even when the selected disk was A. A is 106,496 bytes smaller.
We [validate the chosen image and transfer range](../src/emul/call.c#L232)
before copying. A successful transfer still says nothing about whether
the game will read that value on the next launch. The [startup audit](media/start-and-resume.md)
traces which fields are restored, overwritten or skipped.

Those findings explain why the reference programs keep the supplied
originals read-only and preserve **both complete working disks**. They also
explain why the [write inventory](saves/write-inventory.md) separates
observed changes from plausible writes and unknowns.

## Why a divide by zero could be normal

In SF2 the ship could leave the home planet, return to orbit and depart
again, then stop at `0193:11f0` on the next maneuver. The auxiliary
display's coordinate calculation had reached a zero divisor. Treating
every INT 00 as a fatal engine error made the host quit.

The original program deliberately divides by zero during setup. It
examines the saved return address to distinguish CPU behavior. The
8086 path resumes *after* the division. The installed handler clears AX
and DX and returns through the interrupt frame. We reproduced that
behavior in SF2 and checked four faults and four returns on the flight
route. In SF1 upstream had left `SET0/` empty and stopped on zero in
`U/MOD`. We compared the arithmetic against the original instructions,
including overflow and signed cases.

The [independent VM investigations](research/starflight-external-research.md#divide-faults)
gave us leads. Recovered [ATZERO listings](research/source-recovery.md#integer-divide-handler)
explained the historical adjustment. The [flight regression](sdl/replay.md#sf2-return-to-home-orbit)
checked what happened in the selected release.

## Reconstructing what the player sees and hears

| Symptom | Cause and correction | Evidence |
| --- | --- | --- |
| The starport went black while the character kept moving | The background belonged on a hidden page. We separated that page from the visible screen and the cockpit view. | [Screen transfers](sdl/replay.md#sf1-starport-and-personnel) |
| A second walker stayed behind after loading | Restoring a process-local copy could leave a stale pose. The guest's hidden page supplies the background. | [Uninterrupted and cold-load comparison](sdl/replay.md#planet-clipping-and-starport-restoration) |
| A planet became solid bands near the edge | An endpoint of 0xff can mean the span ended left of the viewport. The driver skips that span. Drawing through column 255 filled the row. | [28-position flight and original ARC comparison](sdl/replay.md#planet-clipping-and-starport-restoration) |
| The startup banner split across the top and bottom | The program writes at the bottom of the text page and scrolls twice. We now follow the guest cursor and scroll requests. | [Startup text](sdl/replay.md#sf1-startup-text) |
| Hercules text looked squashed | The 720×348 buffer includes borders. We present the central 640×200 image at 4:3 and test single-dot strokes after scaling. | [Renderer tests](../tests/graphics.c) |

The original programs also explained some apparent bugs. SF1's
[`INTROS`](../starflt1-out/overlays/MUSIC.c#L927) takes an explicit EGA
branch that shows two still images. The other four modes run the galaxy
and planet sequences. We kept that distinction. SF2 uses its original R2
driver for VGA, EGA and CGA. Both alternate drivers load EGA assets.
[Video memory comparisons](sdl/sdl-field-tests.md#alternate-display-modes)
check packed rows and individual bit planes before host scaling.

The [speaker mixer](../src/emul/guest_audio.c) renders guest events at
48 kHz. Pitch, gate duration and the pace of the code producing those
events all matter. The [bridge tests](sdl/sdl-field-tests.md#bridge-controls-and-game-sound)
also explain why turning off sound *inside* the game can make the buttons
feel faster. A muted host still runs the guest's click waits.

## Timing can change a story outcome

We used DOSBox Staging at 3,000 fixed cycles as a repeatable comparison.
SF1 advances Forth words and SF2 advances x86 instructions. Each has a
one-millisecond scheduler. The [startup calibration](runtime/timing.md#first-calibration-results)
matched the DOS speed multipliers of 8 and 9 respectively. Matching that
one benchmark still left large gameplay differences.

**Flight.** In one SF1 system at 132,165, a held arrow took 30,494 ms
between the first and last in-system reads. DOS took 1,698 ms. Fast
redraws let the game poll between key repeats, clearing the previous
direction and repeatedly resetting acceleration. We adjusted repeat
handling and charged estimated guest time for drawing. The same route
then took 1,711 ms. The [measurements](sdl/sdl-field-tests.md#held-arrows-at-3000-cycles)
distinguish estimated costs from delays explicitly requested by the game.

**Gorzek.** A fast SF2 benchmark can make an integer talk threshold fall
to zero. For one branch the calculation is `(20 × 5) / MPS`. Initialization
temporarily restores 20, so watching only startup misses the later
recalculation. We tested eligibility separately from the 15-second check,
the required artifact and the 60-second answer window. The reference
keeps the original rules, including the chance of silence.
[Communication fixtures and DOS results](sdl/sf2-gorzek.md)

## What a successful save means

A saved game includes a continuation. The game pushes clock values on the
parameter stack while entering the menu. The return stack helps decide
where execution continues. The original checksum excludes both stacks
and all of disk B. Even a valid guest checksum cannot establish that two
files belong to the same save. [Clock and checksum map](saves/save-compatibility.md#byte-map-and-independently-computed-checksums)

The [SDL save store](../src/emul/saves.c) waits for each game's completion
point. SF1 reaches it after flushing and unmounting. SF2 must finish both
LASTSAVE copies. A transaction stores both disks, their hashes, the
reference identity and generation ancestry. A player can resume an older
generation without destroying newer ones. The [interruption tests](saves/save-state.md#sdl-version-1)
check that recovery returns a complete old or new pair.

DOS can mark a loaded pair in progress before the next save. Quitting
without saving can make that working pair unusable on the next launch.
An untouched export lets the player recover. We reproduced this with
DOS-created saves too. [Edition tests](media/starflight1-versions.md#unsaved-exits-across-dos-copies)
· [SF2 recovery procedure](saves/save-state.md#sf2-dos-resume-and-unsaved-exit)

## How to evaluate the evidence

The [recovered developer material](research/source-recovery.md) includes
design notes, Forth blocks and scanned listings from different stages of
development. We used it to identify intent and compared it with shipped
callers. One result was a [DPART-OV correction](research/source-recovery.md#correcting-a-disassembly-alias).
A local encounter flag had been labeled like a resident phrase field.
Correcting the generated name fixed the analysis. SDL already used the
right address. The [two workbook audits](research/workbook-audit.md)
similarly distinguish literal byte matches from matches that require
record alignment.

To repeat the checks from the repository root, install the inputs in the
[build guide](../README.md#building-and-running-on-macos). Some comparisons
also need the archived editions, recovered source index or DOSBox Staging.

| Question | Checks |
| --- | --- |
| Has a direct caller lost a handler? | `make test-opcodes` |
| Do the runtime and original words agree on the tested inputs? | `make test-resume test-recovery` |
| Did the disk map or release assumptions change? | `make test-static test-sources` |
| Does the same input produce the same outcome? | `make test-replay test-sessions test-video-modes` |
| Can a save survive interruption and cross into DOS? | `make test-saves test-save-faults test-dos-saves test-dos-bridge` |
| Can timing change the communication result? | `make test-sf2-comm test-dos-comm` |

The [SF1 victory route](sdl/sf1-endgame.md) and [SF2 playthrough](sdl/sdl-field-tests.md#sf2-manual-playthrough)
cover long sequences of interactions that individual tests cannot.
They do not establish identical timing in every encounter, exact recovery
mid-conversation, or compatibility with every edition. The next
[Apple port](ports/apple-port.md) can use these SDL builds to reproduce
a problem and the original DOS games to settle remaining disagreements.
