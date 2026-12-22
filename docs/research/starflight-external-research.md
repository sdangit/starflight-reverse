# Independent Starflight research checked against the DOS reference

## SpindleyQ's VM

[The Mastodon thread](https://gamemaking.social/@SpindleyQ/115058149348319018)
links to [starflightvm](https://git.information-superhighway.net/SpindleyQ/starflightvm)
and [JP LeBreton's proposal](https://mastodon.social/@jplebreton/115039937564048561)
for an [xu4](https://xu4.sourceforge.net/)-style portable game with more
flexible saves. SpindleyQ's earlier [Neut Tower](https://git.information-superhighway.net/SpindleyQ/neuttower)
and [Dialer](https://git.information-superhighway.net/SpindleyQ/dialer)
use custom Forth environments. Neither establishes another FORTHOUGHT
2.52 release.

I reviewed the Lua/LÖVE source at
[82df0b9](https://git.information-superhighway.net/SpindleyQ/starflightvm/src/commit/82df0b9cd19a7b18434dc0e95983be200acf25d6).
Its README reports a crash after the title screens. I did not run it.
The most useful design for our project is the combination of VM snapshots
in [vm/init.lua](https://git.information-superhighway.net/SpindleyQ/starflightvm/src/commit/82df0b9cd19a7b18434dc0e95983be200acf25d6/vm/init.lua)
and replay with optional memory tracing in
[vm/vtm.lua](https://git.information-superhighway.net/SpindleyQ/starflightvm/src/commit/82df0b9cd19a7b18434dc0e95983be200acf25d6/vm/vtm.lua).
For a divergence, replay from before the first differing word, then trace
writes over that short interval. A debugging snapshot can include machine
and host state even when a portable game save cannot.

### Divide faults

[SpindleyQ's observation](https://gamemaking.social/@SpindleyQ/115058222402287801)
agrees with our [SF1 tests](../runtime/sf1-opcodes.md) and [SF2 regression](../sdl/replay.md).
SET0/ deliberately provokes a fault at 01ce. The handler at 01d1 inspects
the saved IP. With an 8086 next-IP frame it chooses 01c7, where the game
clears AX and DX and returns. With a faulting-IP frame the alternate path
starts at 01c4 and increments the saved IP by one byte before clearing
the registers. The probe itself also increments CX once on that path.
Neither increment alone skips an arbitrary DIV instruction. Our reference
models the first convention. Repeated faults during SF2
maneuvering are a separate observation from this intentional startup probe.

The [suggested late addition](https://gamemaking.social/@SpindleyQ/115058244139738187)
needs qualification. The [recovered ATZERO listing](source-recovery.md#integer-divide-handler)
already describes the AT workaround on July 15, 1985. Its eight instruction
bytes survive in both releases. The date of the final startup probe remains
unknown. [Lee's released material](https://www.oocities.org/timessquare/maze/4979/lee.html)
starts with an existing THOUGHTT kernel. In the repository's
[sonic archive](../../webarchive/www.sonic.net.zip), SRC4.BLK block 277
contains a DIV-0 word called by the floating-point F/ routine. That
software check prints a message and invokes QUIT. It is a different path
from the CPU's integer divide exception. Absence from DISYS cannot date
the exception handler.

The [Lua primitives](https://git.information-superhighway.net/SpindleyQ/starflightvm/src/commit/82df0b9cd19a7b18434dc0e95983be200acf25d6/shims/core.lua)
explicitly check zero for /MOD and U/MOD. The ordinary signed division
function has no equivalent local check. Those functions also lack explicit
guest quotient-overflow handling. Use original x86 results as the oracle.

### Other interpreter checks

* [Dictionary gaps](https://gamemaking.social/@SpindleyQ/115080122892443294)
  and [unnamed routines](https://gamemaking.social/@SpindleyQ/115112382673451479)
  corroborate the risk of using extracted names as dispatch requirements.
  See our [live lookup tests](../runtime/forthought.md). A word count depends on
  whether unnamed entries, overlay words and aliases are included.
* [Double-cell ordering](https://gamemaking.social/@SpindleyQ/115114703024755337)
  needs precise terminology. Each 16-bit cell is little-endian. In SF1,
  2@ at 0c3a pushes the cell at address+2 first, leaving the cell at the
  address on top. 2! at 0c24 reverses that operation. D+ at 1067 treats
  the top cell of each pair as high. Thus a Forth double holding 12345678
  hex is stored as bytes 34 12 78 56. Avoid assuming one 32-bit layout
  for guest doubles, x86 fields and three-byte instance pointers.

## pmig96's DOS EGA analysis

The [original post](https://pmig96.wordpress.com/2019/11/21/starflight/)
leads to the [technical index](https://pmig96.wordpress.com/starflight_home/).
The [kernel article](https://pmig96.wordpress.com/starflight_kernel/)
is checked separately in [our runtime investigation](../runtime/forthought.md).

* [Filesystem](https://pmig96.wordpress.com/starflight_filesystem/) and
  [directory](https://pmig96.wordpress.com/starflight_directory/).
  All 146 published rows, indices 0–145, match the loose SF1 STARA file
  by name, file selector, start, end, count and both lengths. Its directory
  count is 163, including unused slots. The TDC sets declare 140.
  The article's data starts are correct in bytes, but 4096 is zero-based
  block 4 on each disk, not block 3. Matching directory fields identify
  the layout. They cannot establish pristine gameplay state.
* [Images](https://pmig96.wordpress.com/starflight_images/).
  The gallery distinguishes packed four-color screens, single-frame
  masks, multiframe artwork and the Earth elevation grid. Treat the
  extracted images as visual references with possible palette differences.
  Keep the elevation values available for world rendering even if the
  remaster supplies different artwork.
* [Object instances](https://pmig96.wordpress.com/starflight_instances/),
  [tree](https://pmig96.wordpress.com/starflight_instance/) and
  [string list](https://pmig96.wordpress.com/starflight_strings/).
  The reported root at INSTANCE+6 is STARB offset 1006 hex on this layout.
  [The tree walker](../../tests/start_state.py) reaches 3,489 records including
  862 STRING records. An independent circular list has **969 more STRING
  records**, with no overlap. All 969 types and texts agree with the
  published list after rotating the starting point by one record.

### Reproducing the string comparison

Use SF1 STARB and [the generated string table](../../starflt1-out/data/strings.h).
Start at 01c29b, follow the little-endian three-byte next pointer and check
that each successor's previous pointer at +3 points back. Stop on returning
to the start. All entries have class 0x30 at +9. Compare the type at +10
(decimal offset) and extracted text. The published list starts at 00d42a
and puts 01c29b last. Compare addresses against the tree separately.

In the [code index](../../tests/write_paths.py), select direct calls to 2LIT
(1618). Combine cells at site+2 and site+4 as low and high. **136 sites**
produce a value equal to one of **105 distinct** list addresses. For
example, HP-OV at e754 loads 01dd55, the SURFACE record. Matches are
candidates, not proof of every consumer. Equal strings also occur at
different addresses, including 00d42a and 01e60d.

For conversion, preserve the separate list and its identities. For asset
overrides, key by edition and record identity. A tree-only export would
omit these records, and deduplicating by displayed text would merge
distinct targets.
