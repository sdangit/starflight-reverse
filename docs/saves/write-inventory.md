# Disk write inventory

**Every byte has a place in the map. Which bytes can change during all
possible games remains open.** Keep the entire pair, including gaps, in
a private session. Never limit persistence to SAVE and INSTANCE or reject
a save solely because an overlay or table differs from pristine media.

The [SF1 map](starflight1-regions.csv) and [SF2 map](starflight2-regions.csv)
cover the reference builds in the loose input directories. Each partitions
256,000 bytes of A and 362,496 bytes of B without gaps in coverage or double
counting. Offsets are decimal, local to the indicated file, with exclusive
ends. Directory IDs are hexadecimal. The maps do not apply to older
[SF1 releases](../media/starflight1-versions.md) or alternate [SF2 builds](../media/starflight2-versions.md).

Follow the [static analysis plan](disk-write-analysis.md) before expanding
runtime coverage. The [first static pass](disk-write-findings.md) reports shared disk
dispatch, record boundary crossings and SF2 backup deletion.

## Evidence by region

| Region | SF1 bytes | SF2 bytes | Evidence |
| --- | ---: | ---: | --- |
| Two headers | 8,192 | 8,192 | Timestamp, flag and checksum changes observed. Most header bytes stayed identical |
| SAVE | 124,000 | 168,000 | Partial ranges used for memory images and both Forth stacks |
| INSTANCE | 150,528 | 174,800 | Instance cache and writeback code. Short starport runs did not exercise world changes |
| Overlay allocations | 164,432 | 178,368 | 52 and 65 matching overlay headers. The current overlay can be written back |
| Record tables with field store candidates | 23,648 | 7,312 | Generated field address followed by a store |
| Additional tables with explicit record updates | 0 | 2,768 | SF2 BUTTONS and ARTIFACT |
| Other named allocations | 115,872 | 78,256 | No classification by this scan |
| Outside named allocations | 31,824 | 800 | Padding and gaps. Preserve unchanged |
| **Total** | **618,496** | **618,496** | Per game |

A region's size is an upper bound on its own footprint, not a count of
mutable bytes. The CSV retains aliases. SF1 SPECIMEN and BIO-DATA refer
to the same range. SF2 HUM-PIC includes six other picture ranges.
SF2's two ECOSYSTEM entries have different IDs. Logical records with no
allocation and zero-length entries do not occupy a row.

## Paths to disk

1. The [SF1 block writer](../../starflt1-out/starflt.c#L12118) and
   [SF2 equivalent](../../starflt2-out/starflt.c#L12305) issue DOS random
   transfers. Both games also test writability by reading and rewriting
   one byte. The block cache can flush data on eviction or a later flush.
   A write can include unchanged portions of adjacent allocations.
2. The [save audit](save-compatibility.md) maps both stack windows,
   the summed ranges and the status fields. Loading is a write operation.
   SF2 additionally copies complete images sequentially to LASTSAVE.
   The external batch file can copy them to slots or working files.
3. [SF1 MODULE](../../starflt1-out/starflt.c#L19696) and
   [SF2 MODULE](../../starflt2-out/starflt.c#L20100) save the active overlay
   before dispatch. [SAVE-OVERLAY](../../starflt1-out/starflt.c#L19551) and
   [SAVE-OV](../../starflt2-out/starflt.c#L19944) use the overlay header's
   start and length. All overlay rows are candidates, including those
   without a local save call. Identical block rewrites prove neither a
   logical change nor invocation of code in an adjacent overlay.
4. [SF1 ?UPDATE](../../starflt1-out/starflt.c#L16116) and
   [SF2 ?UPDATE](../../starflt2-out/starflt.c#L16508) can mark a block or
   instance dirty through ordinary stores. Inspect [instance cache
   writeback](../../starflt1-out/starflt.c#L17706) and [SF2 cache traversal](../../starflt2-out/starflt.c#L18626).
   A search for explicit UPDATE calls misses these paths.
5. [AFIELD](../../starflt1-out/starflt.c#L17119) returns an address within
   a file record. IFIELD addresses instance memory. The distinction matters
   when a field name resembles a world record. Indexing also accounts for
   [records that cannot straddle 1 KiB blocks](../../starflt2-out/starflt.c#L17204).
   The dictionary also contains generic copying, editing and export words.
   Their existence alone does not establish gameplay reachability.

## Specific leads for scenario tests

These are code-derived targets. The starport captures have not demonstrated
these particular mutations. Offsets below are on B.

| Game | Target | Evidence to check at runtime |
| --- | --- | --- |
| SF1 | ELEMENT [158010,158012) | [Return from flight](../../starflt1-out/overlays/PORTMENU-OV.c#L629) selects record 6 and stores a stardate-dependent value at +16 |
| SF1 | ARTIFACT [159979,159981) | [Surface artifact creation](../../starflt1-out/overlays/MOVE-OV.c#L1567) selects species 51 and stores 3000 at +25, as well as updating instance quantity |
| SF1 | VESSEL record +14 | [Combat](../../starflt1-out/overlays/COMBAT-OV.c#L3373) conditionally adds five |
| SF2 | BUTTONS [196097,196098) | [COMMSPEC-OV](../../starflt2-out/overlays/COMMSPEC-OV.c#L1275) sets record 1 byte +72 to 6 and explicitly flushes |
| SF2 | ARTIFACT record 54 [187296,187320) with the reference phrase | The same routine copies a variable-length weapon description and marks the block dirty |

The seven field store candidates are BOX, VESSEL, ELEMENT, ARTIFACT,
PLANET, REGIONS and CREATURE for SF1. For SF2 they are STIS, BOX,
TRADERS, VESSEL, ELEMENT, PLANET and REGIONS. A store can be temporary.
For example, [TDEPOT-OV](../../starflt1-out/overlays/TDEPOT-OV.c#L1537)
scales a value and divides it back down. Trace both the store and the
eventual transfer to determine whether the change reaches disk.

## Measured writes

The [SDL trace](../../src/emul/disk_trace.h) records successful RAM disk
transfers and every contiguous range whose bytes changed at that moment.
Counts below are unique file positions across a run. A position changed
and later restored still counts. DOSBox snapshots show only net differences.

| Run | Image | Transfers | Unique bytes written | Unique bytes changed |
| --- | --- | ---: | ---: | ---: |
| SF1 EGA startup through Escape, stopping at E>CGA | A | 2 | 1,025 | 2 |
| Same | B | 12 | 12,288 | 10 |
| SF2 VGA startup, walk right, Save & Quit | A | 152 | 152,577 | 139,156 |
| Same | B | 5 | 5,120 | 10 |

SF1 changed both timestamps and eight PORTMENU-OV bytes. The writes also
covered all of GAME-OV and parts of TDEPOT-OV, VITA-OV, REPAIR-OV and
PLSET-OV without changing those bytes. SF2 changed the headers, SAVE and
eight PORTMENU-OV bytes. The SF2 trace includes another 250 and 354
one-KiB transfers to LASTSAVE.SVA and LASTSAVE.SVB, excluded above.
The [DOS tests](save-compatibility.md) additionally observed changes in
SF1 GAME-OV and SF2 MODGAME and OP-OV.

## Reproduce and extend

Run from the project root. The map generator checks pristine hashes and
matches each overlay's starting paragraph and length against the original
image. The static source sites use file stems and line numbers under the
game's generated output tree. Overlay sites use the enclosing overlay or
the preceding overlay call in a wrapper. Field sites use adjacent operations
in generated C. Both are search aids. Indirect calls, computed pointers,
assembly, aliases and errors in generated C require further investigation.

```sh
python3 tests/write_inventory.py 1 > build/sf1-map.csv
python3 tests/write_inventory.py 2 > build/sf2-map.csv
SF_TRACE=1 make test-sf2 2> build/sf2-writes.log
python3 tests/write_inventory.py 2 --trace build/sf2-writes.log > build/sf2-observed.csv
SF_TRACE=1 ./dist/sdl/sf1/emulatesdl 2> build/sf1-writes.log
python3 tests/write_inventory.py 1 --trace build/sf1-writes.log > build/sf1-observed.csv
```

Repeat `--trace` to combine runs or add `--pair path/to/A path/to/B` for
same-build snapshots. The last column counts offsets different from the
baseline in any supplied pair. The caller must establish snapshot provenance.
The trace covers the implemented guest write services, not host filesystem
calls, rejected requests or dirty buffers still waiting to flush.

Use the static report to select follow-up scenarios. Prioritize unresolved
destinations and surprising transfers. Check the same action in DOS and
SDL when the interpreter or device model could explain a difference.
