# Which state survives startup and resume?

**Keep both loose DOS trios as new-game references.** They match reset
templates and have consistent starting player data. SF2 also matches an
unpacked installer. Evidence is stronger for SF2. Neither conclusion
establishes factory provenance or makes every difference safe to discard.

**New game, disk load and returning from the options menu are different
paths.** Both games replace selected values, preserve others and resume
through saved control flow. A field's importance depends on the entry path.

## Starting images

The [source audit](start-state.csv) verifies the core files against the
local manifests. It includes the two loose trios, nested duplicates and
one additional pairing of TDC A with STARB.CO_. These are 19 comparisons,
not 19 independent releases. The [SF1](starflight1-versions.md) and
[SF2](starflight2-versions.md) inventories explain the relationships.

| Evidence | Loose SF1 | Loose SF2 | SF1 TDC [a1] |
| --- | ---: | ---: | ---: |
| A and B timestamps and flags | All zero | All zero | All zero |
| SAVE bytes other than spaces | 0 | 0 | 95,834 |
| Nonblank crew slots out of 25 | 0 | 0 | 6 |
| Roles pointing to first crew slot out of 6 | 6 | 6 | 1 |
| Ship name length | 0 | 0 | 8 |
| Master and working bank balances | 12,000 | 25,000 | 80,560 |
| Starport X, Y in overlay | 16, 99 | 6, 82 | 16, 102 |
| Unique linked INSTANCE nodes | 3,489 | 3,259 | 3,474 |

SF1 TDC [a1] contains a named ship and populated player records.
Exclude it from reset templates even though its startup flags are clear.
Its exact history is unknown. The other TDC SF1 layout has 3,473 nodes
and agrees with the loose SF1 player indicators despite moving the records.
SF1 eXoDOS state and GOG START match the entire loose trio. All three SF2
installer builds have the same full INSTANCE hash as the loose reference.
The unpacked TDC [a1] SF2 trio matches exactly.

The [reader](../../tests/start_state.py) resolves each directory separately,
starts at INSTANCE +6 and checks reciprocal sibling links. It follows the
player branch by class, skipping unrelated inactive records for the player
tests. A blank crew slot has species zero, 21 spaces and two zero status
bytes. The final slot index varies. [BANK](../../starflt1-out/overlays/BANK-OV.c#L166)
uses two double cells, with the high word first. Reading only the low word
would report 15,024 instead of 80,560 for TDC [a1]. The port position
and stack staging buffer are located by matching instruction patterns
on alternate builds. Only the two loose builds have full parser checks
for the selected paths below.

**SF2 shares a child list.** Two ORIGINATOR instances at B 0x1711c and
0x148a7 reference the same SUBJECT at 0x16d8e. This occurs across the
SF2 builds. A native model should preserve shared identity when reading
or exporting the graph. Counting the list twice or rejecting it as
corruption would misinterpret the reference.

The references contain no linked BOX 44 or 46 outside the inactive branch.
This supports the creation branch on first surface sampling in the
[BOX analysis](../saves/disk-write-findings.md). It does not rule out creation by
an earlier event. EVALUATIONS is intact even in the populated SF1 TDC
copy. This is a weak indicator on its own.

## New game does a partial initialization

[SF1 START.GAME](../../starflt1-out/overlays/GAME-OV.c#L3024) and
[SF2 START](../../starflt2-out/overlays/MODGAME.c#L3524) test a timestamp.
The zero path goes to NEW.GA or NEW.G, writes fresh timestamps, enables
Escape, clears 80 bytes of keyboard input and enters PORTM. It skips the
continuation loader. This path contains no general reconstruction of the
world from a template. The working files still supply the records and
overlays. Clearing the headers or SAVE cannot stand in for reset.

The first starport drawing shows both kinds of behavior. Offsets are
decimal, local to B, with exclusive ends.

| Local state | SF1 | SF2 | What the entry path does |
| --- | --- | --- | --- |
| Deadline | [229898,229902) | [234495,234499) | Writes TIME + 40,000 ms |
| Animation index | [230767,230769) | [235182,235184) | Clears before indexing the animation table |
| Drawing X | [229179,229181) | [234215,234217) | Fetches the overlay value for positioning |
| Drawing Y | [229183,229185) | [234226,234228) | Fetches the overlay value for positioning |
| Door | [229821,229823) | [234432,234434) | Fetches the overlay value for door dispatch |

Follow [SF1 WALKIES](../../starflt1-out/overlays/PORTMENU-OV.c#L1806) to
[WF1E9](../../starflt1-out/overlays/PORTMENU-OV.c#L1341) and
[SF2 WALKIES](../../starflt2-out/overlays/PORTMENU-OV.c#L1373) to
[WF308](../../starflt2-out/overlays/PORTMENU-OV.c#L1029). These conclusions
apply to normal entry. Resuming inside the loop can bypass initialization.
In the existing DOS samples SF1's door changed from 6 to 0 and SF2's X
changed from 6 to 12. Both still had identical reference INSTANCE regions.
A short session can leave evidence elsewhere.

## Disk copy, integrity check and effective value

The [address report](../saves/state-lifetime.csv) maps selected guest words to
file offsets. Empty offsets mean outside the saved DS slice. The
[transfer map](../saves/save-compatibility.md#byte-map-and-independently-computed-checksums)
gives full ranges and the limits of the measured memory configuration.

- The loader and saver use the same DS, outer-space and array transfer
  routines in opposite directions. Only the logical length of a partial
  block enters the sum. A physical block write can include untouched
  neighbors. B, both stacks and padding are outside this sum.
- [SF1 DATALOAD](../../starflt1-out/overlays/GAME-OV.c#L2486) and
  [SF2 WEE82](../../starflt2-out/overlays/MODGAME.c#L2779) first preserve
  11 and 15 HOST words respectively. After DS loads they put the current
  machine's words back. Nine SF1 and thirteen SF2 words fall inside the
  copied DS range. SYSK and #CACHE are below it. Covered disk values
  still contribute to the sum even when replaced. The final display
  setup can change them again.
- The return stack staging area in GAME-OV or MODGAME is overwritten with
  222 bytes from A before RETJMP. Its old contents can appear in an overlay
  write. The ALLOT prefix also survives in SF1 TDC [a1], so that signature
  alone cannot prove freshness.
- Both games preserve 18 words on the parameter stack before opening
  options. Fourteen overlap saved DS. The menu exit restores them in
  reverse order, including index zero. The original [negative +LOOP
  branch](../../starflt1-out/starflt.c#L6144) includes zero. Four words
  outside DS include the two halves of TIME. A field absent from DS can
  therefore survive a save.

In each of the earlier DOS starport fixtures, **seven of the fourteen
overlapping words disagree**. These are ABLT, WBLT, LBLT, XBLT, YBLT,
the mount callback and the version-error callback. For example, the SF1
DS image contains XBLT 114 at A 70182. The stack supplies 106 at A 133072.
SF2 contains 110 at A 84992 and 12 at A 180174. The stack values are
the ones POPVECT or WEAD7 writes on menu exit. These are blitter registers,
distinct from the starport variables above. Subsequent code can change
them. Replacing the original DS values on disk would also change the sum.

## Can a combat save resume outside combat?

The code supports a continuation inside the task. **No forced exit from
combat was found in the checked load and menu paths.** An [SF1 round trip](../sdl/sdl-field-tests.md)
resumed active combat with two vessels and accepted movement. Exact
mid-combat behavior and SF2 combat resumption remain unverified.

1. [SF1 WAR](../../starflt1-out/overlays/COMBAT-OV.c#L4124) and
   [SF2 WAR](../../starflt2-out/overlays/COMBAT-OV.c#L4750) check context 4.
   The original literals select three different callbacks. The generated
   C repeats the initializer three times, which would give a false answer.
2. [SF1 DOTASKS](../../starflt1-out/starflt.c#L25518) and
   [SF2 DOTASKS](../../starflt2-out/starflt.c#L26146) execute initialization,
   install key and cleanup handlers and poll the common keyboard code.
   With Escape enabled, the initial ESC-PFA points through MODULE to the
   game menu. SF2's additional single-drive check is gated on context 5.
   Subroutines can disable Escape. Saving at an arbitrary instruction
   is not established.
3. MODULE pushes the caller overlay onto a separate V stack and saves the
   overlay before dispatch. Its return pops the caller for reloading.
   Both the pointer and the observed top cells are inside DS. In the
   SF1 move capture A 73111 contains 0x7660. In SF2 Save & Quit A 87945
   contains 0x779d. These are precisely the PORTMENU-OV paragraphs.
   A direct combat caller would predict 0x942c or 0x8e29 respectively.
   Nested modules can put a different caller on top.
4. The loader sets the menu resume flag and jumps through the restored
   return stack. Menu exit restores display, cache settings, pre-menu
   vectors and the current instance. The combat flag, context and two
   handler pointers lie in saved DS outside both replacement tables.
   The checked menu overlays have no direct threaded references to the
   combat flag or either handler. The ordinary task cleanup clears the
   flag. Indirect code, later task decisions and timing can still end combat.

| Game | Initialization | Key handler | Cleanup | A offset of ?COMBAT |
| --- | --- | --- | --- | ---: |
| SF1 | f414 | f3bc | f352 | 71678 |
| SF2 | f4a8 | f43a | f3b6 | 86401 |

The [first resumed key and simulation trace](../saves/resume-paths.md) shows
why a forced simulation update can precede cleanup on the same iteration.
A combat fixture should record which operation first ends the encounter.

## Record selection and writeback

[SF1 SET-CURRENT](../../starflt1-out/starflt.c#L17927) and
[SF2 SET-CUR](../../starflt2-out/starflt.c#L18352) update FILE# and RECORD#
from the selected instance's class and species on the non-null path.
IOPEN selects the first child through >C+S. ICLOSE transfers dirty instance
data to cache before changing context and reselecting. The record cache
compares both keys. BLOCK_2 and LBLOCK_2 clear both keys before using the
underlying block operations. The record locator uses BLOCK_1 directly.
A saved cached address alone is insufficient to reconstruct the selection.

Native ?UPDATE checks the **starting address**. The instance windows are
[0x63ef,0x64fd) and [0x65e1,0x66ef), with dirty bytes immediately before
them. Dirty cache eviction copies LENINST minus three bytes from the
cached entry past its private prefix into a block buffer, then clears
the cache flag. This excludes the cache prefix from that transfer.
[SF1 writeback](../../starflt1-out/starflt.c#L17726) and
[SF2 writeback](../../starflt2-out/starflt.c#L18154) still depend on later
block flushing. No blanket exclusion for cross-boundary stores follows.

## Reproduce

Run from the project root. Both reports are read-only with respect to
the original games. The source report expects the local archived sets.
The path checks use the two loose trios and temporary disassembly outputs.

```sh
make disasOV1 disasOV2
python3 -B tests/start_state.py > build/start.csv
python3 -B tests/state_lifetime.py > build/lifetime.csv
diff -u docs/media/start-state.csv build/start.csv
diff -u docs/saves/state-lifetime.csv build/lifetime.csv
```

For the existing local starport frames only, add
`--sf1-frame build/save-audit/move/STARA.COM` and
`--sf2-frame build/save-audit/quit/LASTSAVE.SVA` to the second Python
command. This reports differences on stderr. Stack layout checks are
specific to these fixtures. The [path checker](../../tests/state_lifetime.py)
verifies selected binary operands and calls. It does not prove all indirect
targets, branch reachability, aliasing or absence of other accesses.
