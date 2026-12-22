# Finding missing SF1 SDL handlers

Run `make audit-opcodes` with the reference inputs installed. The audit
compares the code addresses used by 6,256 Forth definitions against the
active cases in the preprocessed SDL interpreter. SF2 executes guest
instructions through Unicorn and needs separate host service coverage.

* [Address inventory](sf1-opcodes.csv) groups definitions by code address.
  Many words share a handler. Of 278 addresses, 274 have cases. All
  resolved direct calls now have a dispatcher entry. The previous audit
  found 65 missing addresses, including 44 used at 153 direct call sites.
* [Gap list](sf1-gaps.csv) identifies callers, overlays and missing targets.
  Eight unresolved sites remain visible after manual review.
* `build/audit/sf1-sites.csv` contains all inspected sites, including
  supported calls. A direct site is the address of the threaded call cell.
  The interpreter normally advances SI by two before dispatch. For example,
  the launch failure at SI `9b8a` maps to `!IH` at site `9b88`, which
  calls `!IB` with code address `9aba`. The Maneuver crash at SI `492b`
  maps to site `4929` in `BIT`, which calls `2^N` at `4910`.

[The scanner](../../tests/opcodes.py) checks dictionary code fields against
the input bytes, resolves calls in overlay context and uses a unique
preceding loader to infer cross-overlay targets in base wrappers.
It also records references, initial vector values and adjacent literal
targets for MODULE, EXECUTE and CFAEXEC. Runtime rebinding, computed calls,
unrecognized code and corrupted stacks can escape this analysis.
A static reference does not establish that gameplay reaches a site.

A `present` case establishes dispatch only. A `guard` case contains an
error path. A `review` case is empty or has a known limitation.

## Upstream review

The SDL program executes threaded cells from the supplied binaries through
[Step and Call](../../src/emul/call.c). The generated C listings help locate
the original instructions. They do not supply SDL dispatch cases.

In upstream `07a3392`, the switch lacks `4af3`, `90ad`, `9aba` and `4910`.
At `6cd6` it prints TODO and exits. The audit checks all five original
call cells on the verified input set. This explains the observed failures
without requiring a damaged disk image. Another example is the generated
listing marking `farb` as an orphan even though startup reaches it.

### 1. The 22 original guard flags

The scanner reports eight cases with error paths. Seven retain guest
state checks. The eighth, `224c`, lets the SDL host stop before the guest
announces a completed save when publication fails. This check applies
only to the call to WEB21 from SAVEGAME in GAME-OV.

| Original group | Result of checking the guest |
| --- | --- |
| `/`, `/MOD`, `U/MOD`, `RECADD`, `C*/` | Model the 8086 divide result, including zero divisor and overflow. RECADD uses a signed branch and can perform a second division. |
| `EEXTENT`, `ARC`, `WLD>SCR`, `e16b/e1b6/e228` | Use guest-width math on the division paths. Shared switch code had flagged multiple transforms. |
| `21c9`, `36bb`, `7227`, `73ea` | Dispatch the guest stack error word on overflow or invalid bounds. Remove the hardcoded drive ceiling and allow the guest file and field bodies to run when a diagnostic name is unavailable. |
| `C>`, `dd2c`, `.RUNBIT` | Retain checks for context stack underflow, an invalid interpolation index and invalid run width. |
| `PRMSAV`, `PRMLOD`, `RETSAV`, `RETJMP` | Retain the active GAME-OV check before interpreting overlay-local addresses. |

Upstream left SET0/ empty and terminated on a zero U/MOD divisor. SF1
probes the saved return IP at `01ce`. On the 8086 path the handler at
`01c7` clears AX and DX and returns. The tests inject the 8086 return IP
on actual Unicorn divide faults and run the original handler. This also
covers arithmetic outside the guard count, including CDEPTH and NEWSTD.

### 2. Eight unresolved sites

* Resident `MSET-CO` contains seven sites. Upstream
  [graph.c](../../src/disasOV/graph.c) explicitly skips the word. Targets
  `d5fa` and `d603` are between the end of the executable and the first
  overlay. Address `e9da` collides across overlays. No one overlay
  resolves the set. Neither `84f8` nor `84fa` occurs as a little-endian
  cell anywhere in the 53 code images.
* LP-OV `iaddr-array` contains the call at `e110` to `d875`, also outside
  every image. Its four products enter at `e114` via CALL 1649 and skip
  that cell. Neither `e10a` nor `e10c` occurs in LP-OV or the resident
  image. Neither enclosing word has a resolved incoming call.

Computed targets and runtime patches remain possible. The audit keeps all
eight sites and checks the raw address evidence on each run.

### 3. Nine hardware approximations

| Cases | What SDL models and what remains |
| --- | --- |
| `01fa` SET0/ | Sets the 8086 vector and implements the fault results in arithmetic helpers. Arbitrary replacement fault handlers are unsupported. |
| `16d9` INTERRUPT | Selected DOS and BIOS services. INT 11 now reads the equipment word changed by the guest. Video queries and disk operations still model a limited environment. |
| `0d56`, `0d65`, `92ef`, `937b` | P!, P@, S/RON and SETCOLO model selected register values. EGA setup enables the planes and PLOT updates the bit mask and color latches. These checks establish register readback only. |
| `8e4f`, `ec0c`, `f050` | Page and packed region transfers use logical palette indices. Pixel tests cover known regions. Physical video memory layout and timing remain unverified. |

### 4. Four missing dispatch cases

The raw scan looks for the code-field address and entry address at any
byte boundary. Data, literals and bytes spanning cells can match by chance.

| Entry | Word | Reachability evidence |
| --- | --- | --- |
| 1536 | (>CODE) | Two `1534` matches in SITE and COMM data. No known path into inline machine code through this word. |
| 1772 | SYSCALL | Two `1770` matches in YTABLE and a DPART 6000 literal. No known CALL 5 path. |
| 4a0c | PRTSCR | No `4a0a` match. Other entry matches are data or split cells. |
| b40e | XKEYINT | Installed as IRQ 1 on vector 9. SDL handles keyboard events directly. |

The initial `'SETUP+` cell at `0a29` holds `b46f` (farb), which calls
INSTALLXKEY from `b471`. The literal at `b455` supplies `b40e`. Replays
verify installation of `0192:b40e` and restoration of `f000:e987`,
including a second pair on resume. The interpreter now reads the live
vector table. The SDL input layer [models pending arrows](timing.md#rapid-direction-input)
while this vector is active. It does not execute the ISR.

### 5. Gameplay and disk changes

[The write comparison](sf1-overlay-writes.csv) covers six SDL routes.
Each row counts distinct bytes within an overlay that were transferred
or actually changed at least once, even if later restored. Addresses are
inclusive guest offsets, scoped to the overlay. Across routes, 96 distinct
STARB bytes changed inside the 52 indexed overlays.

| Overlay | Unique bytes | Examples |
| --- | ---: | --- |
| GAME-OV | 34 | RESUME, $LEN |
| PORTMENU-OV | 13 | Walker state and saved region coordinates |
| CONFIG-OV | 2 | WF148 |
| SHIPBUTTONS | 2 | WEDB6 |
| HYPER-OV | 39 | Radius, context, navigation skill and the 24-byte SDUST buffer |
| STP-OV | 6 | WF032, WF036, WF03A |

All 96 are in inferred variable bodies (code `1d29`, length estimated
from the next dictionary entry). None intersect an overlay header,
indexed code field, reference cell or decoded x86 instruction. The
[test](../../tests/overlay_writes.py) inverts all 96 bytes together in a
temporary copy. Redisassembly yields the same index, including instruction
locations and lengths. This tests scanner sensitivity. It cannot show
that variable values are safe to discard, that generated initializers
are identical or that unvisited paths never modify code.

The [source comparison](../media/starflight1-versions.md) identifies five matching
copies including reset templates. TDC has a different layout. Upstream
fixed-length reads could silently truncate a larger executable or leave
a short read partially initialized. The disassembler and SF1 emulator
now require exact file lengths. Extraction checks disk ranges, record
sizes and overlay headers and load bounds. Same-size variants still
require the hash and layout checks. These tools assume trusted inputs.

## Behavioral checks

The [source audit](../research/source-recovery.md#discrepancy-triage) added tests for
mutable constants, all 16 palette lookups, field access, encounter cleanup,
and 15 double-cell square roots. Of 193 additional primitive comparisons,
40 cover ?INVIS at 992d. The previous unsigned lower-bound tests disagreed
with DOS. The original uses the sign bit of a wrapped subtraction on the
lower edge and a signed comparison on the upper edge. Combat, map and
seed code call this word. Twelve ?UPDATE cases also check the bytes at
and immediately outside both disk buffers and the instance buffer.


* `make test-resume` compares SF1 primitives with their original x86 code
  in Unicorn. It checks parameter dispatch through CALL 1649, including
  combat and communication words, the terrain stack, signed byte math,
  all 25 quarter-step interpolation pairs, transforms, clipping, memory
  moves and bit operations. A successful parameter dispatch verifies the
  return stack and entry into the body. It does not exercise every branch
  of that body. A further 124 comparisons execute threaded sequences on
  both engines. They cover landing gravity and fuel expressions between
  database reads, surface hour changes, creature hit points, combat
  equipment flags and the COMM deadline. With TIME fixed to the guest
  clock cell, SET-TIRED-TIME adds 20,000 ms across a low-word carry.
  ?TIRED-OF-WAITING is false at equality and true one millisecond later.
* `make test-graphics` checks palette-index XOR, vertical pairs, terrain
  tiles, filled and outlined ellipses, triangle spans, run-length graphics,
  site crosshair storage and page transfers. The EGA backend works with
  logical pixels. [Alternate display tests](../sdl/sdl-field-tests.md#alternate-display-modes)
  cover selected frames. Hardware register timing and complete image
  equivalence to DOS remain unverified.
* `make test-replay-sf1` includes [launch and system movement](../sdl/replay.md).
  It checks actual movement, reentry into orbit and another departure.
  See the [field tests](../sdl/sdl-field-tests.md) and
  [victory route](../sdl/sf1-endgame.md) for playthrough evidence beyond
  the earlier scripted routes.

## Updating the baseline

Run `make test-opcodes` (also in `make test-static`) to compare both
reports with the checked-in baseline. Review changes to callers and
handler status. For an intended change, verify behavior with guest
comparisons and replays, then refresh the two reports and rerun the test.

```sh
cp build/audit/sf1-opcodes.csv build/audit/sf1-gaps.csv docs/runtime/
make test-opcodes
```
