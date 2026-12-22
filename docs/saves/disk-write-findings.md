# Disk writes in the SF1 and SF2 reference binaries

See the [starting image and resume audit](../media/start-and-resume.md) for player
records, startup resets and values restored from the stacks.

First static pass against the loose trios in the [SF1](../media/starflight1.sha256)
and [SF2](../media/starflight2.sha256) manifests. The [SF1 report](starflight1-write-paths.csv)
and [SF2 report](starflight2-write-paths.csv) contain selected edges, field
candidates and worked paths. No region is certified immutable by this pass.
Addresses are hexadecimal guest addresses. File ranges are decimal, zero-based
and end-exclusive.

## A store can cross into the next record

In both games the surface sampling routine finds BOX 46. On the creation
branch it creates BOX 44 as a child. After opening the child, the code
stores a zero word at offset 17 of a **16-byte** BOX record. The descriptor
itself specifies +17 and a two-byte field. The actual store agrees with it.

| Game | Store in VITA-OV | If the active record is BOX 44 | Reference contents |
| --- | --- | --- | --- |
| [SF1](../../starflt1-out/overlays/VITA-OV.c#L2280) | f48a | B [155345,155347) | BOX 45, bytes 1 and 2 |
| [SF2](../../starflt2-out/overlays/VITA-OV.c#L648) | f4b6 | B [180897,180899) | BOX 45, bytes 1 and 2 |

Both destinations contain the letters VA in EVALUATIONS. The calculation
assumes successful creation, insertion, opening and record selection with
the baseline layout. An existing child can select another record. This
does not establish that a changed label reaches disk or appears on screen.
Preserve the actual addressing behavior until the cache and context paths
are resolved. Clamping stores to their declared record would change it.

The [SF1 field loader](../../starflt1-out/starflt.c#L17139) checks the current
file and record against the cache. On a hit it uses the cached pointer
plus the field offset. On a miss it uses the descriptor's stride and start.
[SF2](../../starflt2-out/starflt.c#L17529) additionally checks the descriptor's
file ID against FILE# and has an AFIELD error path. An SF1 descriptor name
alone cannot establish the destination.

## The instruction determines the width

| Direct threaded field uses | SF1 | SF2 |
| --- | ---: | ---: |
| Immediately followed by a recognized store | 111 | 22 |
| Store width differs from descriptor size | 5 | 2 |
| Past end of record, counted separately from width mismatches | 1 | 1 |
| Other uses retained for address analysis | 61 | 52 |

The width mismatches include wider writes in SF1 LP-OV (CREATURE +60,
three bytes for a two-byte field), SF1 VITA-OV (CREATURE +10, two for
one) and SF2 ENDING (VESSEL +16, two for one). The others are narrower
writes in HP-OV and PLSET-OV. A wider store can intentionally update packed
fields. These are call sites, including potentially unreachable words.
The report omits immediate fetches. Stores through aliases, computed
addresses and generic memory operations still need analysis.

## The SF2 weapon change has two persistence boundaries

On the affirmative branch in [GORZEK>UHL](../../starflt2-out/overlays/COMMSPEC-OV.c#L1377),
ebd6 calls [WEA63](../../starflt2-out/overlays/COMMSPEC-OV.c#L1275).
The analyzer verifies the threaded sequence and reads its operands.

1. At ea73, write 6 to BUTTONS record 1 +72, B [196097,196098).
   UPDATE and SAVE-BU request a flush before the next store.
2. The phrase instance at B 154905 has a count byte at +11. It holds 24
   in the reference. WE5E2 copies the counted string into LSCAN and COUNT
   skips the count. At ea8d CMOVE copies 24 bytes into ARTIFACT record 54,
   B [187296,187320). Only 17 bytes differ from the reference. UPDATE
   follows without an immediate SAVE-BU in this word.

The record locator skips incomplete record slots at block ends. The length
depends on the live phrase. The measured baseline count cannot bound all
saves. [DOSBox and SDL probes](../sdl/sf2-gorzek.md) confirmed that an exit
immediately after WEA63 leaves the button updated and the old name on
disk. A subsequent SAVE-BU persists the name too.

## SF2 can remove the previous backup before replacing it

[WF259](../../starflt2-out/overlays/MODGAME.c#L3215) calls WF194 before WF1C5.
WF194 opens LASTSAVE.SVB, keeps the open-success flag, attempts FCB delete
(DOS AH=13h) and drops the delete status. WF1C5 queries free space.
The OR combines the open result and space test. On the copy branch
[WF13C and WF168](../../starflt2-out/overlays/MODGAME.c#L3073) replace A then B.
A successful delete followed by interruption can leave the old A without
its B. The [SDL implementation](../../src/emul/sf2.c#L474) can delete the RAM
file without emitting a disk-write transfer.

[WDE7E](../../starflt2-out/overlays/MODGAME.c#L640) creates the target and
limits copying to 250 and **360** 1 KiB records respectively. A nonzero
read status exits the loop before the corresponding write. The reference B
has only 354 records. The existing SF2 capture matches all 250 and 354
sequential offsets. A completed loop alone does not prove a complete pair.
For native persistence, validate both sizes and keep the previous generation
until the new pair is complete. Include create, truncate and delete events
in future auditing.

## Shared disk dispatch

Both binaries have the same initial deferred R/W target at 078c + 006c.
W3715 passes 1 at 3727 for reads. W3753 checks the dirty byte at cache
offset 2 and passes 0 at 376f for writes. Its five direct callers are
two cache replacement sites (37a9 and 3815) and three flush sites (38d7,
38e1 and 38e7). [W36D7](../../starflt2-out/starflt.c#L10476) selects a file
and executes its R/W'S entry. The initial table at 2d87 and the handlers
installed by MOUNT must be considered separately.

- Slot 0 initially holds 3631, unresolved as a parameter address. Slot 1
  holds [DIRECT]. DR0 and DR1 install [DIRECT]. It selects BIOS INT 13h
  read or write, splitting a block at a track boundary. The decoded SF2
  DR1 calls are in EDIT and USE". No direct SF1 DR0 or DR1 calls were
  found. Ordinary gameplay use of this sector path remains unproven.
- Slots 2 and 3 initially hold [FILE]. DR2 and DR3 install this DOS path.
  Both games have two direct random-write callers, the block path and the
  writability probe. The existing A/B traces contain one byte at A offset
  zero and otherwise 1 KiB transfers. None touched the conditional BOX or
  weapon destinations. Full LASTSAVE copies are separate.
- SYSGEN and 4TH>DOS also create and write sequentially. Keep these
  utility paths separate until their reachability is established.

The native INTERRUPT word patches the vector at 16c9 before using the INT
instruction at 16c8. Its initial 21h operand does not constrain execution.
All four decoded threaded INTERRUPT sites per build have preceding literals,
including 13h and 21h. FCBCALL forwards its argument to DOSCALL. All eight
SF1 and nine SF2 decoded FCBCALL sites have preceding literals. A scan for
CD 13, CD 21 and CD 26 across these units found one additional match in
SF2 BLT-OV at f47f, the operand of a Forth LIT. This check cannot exclude
computed transfers or code in external drivers.

## Reproduction and scope

Run from the repository root with the original inputs present.

```sh
make disasOV1 disasOV2
for game in 1 2; do
  python3 -B tests/write_paths.py "$game" > "build/paths$game.csv"
  diff -u "docs/saves/starflight$game-write-paths.csv" "build/paths$game.csv"
done
```

[write_paths.py](../../tests/write_paths.py) verifies the trio, runs the
[disassembler](../../src/disasOV/disasOV.c) in temporary output directories,
and checks exported references against the original bytes. The pre-C index
covers the base plus 52 or 65 overlays. It contains 55,922 and 66,195
threaded references and 856 and 1,203 table references respectively.
These counts describe parser output. They do not measure code coverage.

CSV kinds are C for selected threaded calls, L for literal handler addresses,
V for initial vectors, I for decoded INT instructions, B for unmatched byte
patterns, F for descriptor uses, S for conditional logical stores, D for
delete and T for successful complete copy ranges. The nearest dictionary
word is a navigation aid. Literal arguments assume fall-through. Only the
worked paths have dedicated sequence or operand checks. Blank bounds are
unknown or inapplicable. Baseline changes compare the modeled store to
pristine bytes without running the game.

Next, propagate FILE#, RECORD#, instance selection and cached record identity
through IOPEN, ICLOSE and field loaders. Resolve BOX on both creation and
reuse paths, and follow the three wider stores through dirty marking and
eviction. Track assignments to the dispatch table and deferred words,
including restores. External modules, undecoded code, indirect execution
and unrestricted memory copies remain open.
