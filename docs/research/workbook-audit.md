# Cross-checking the two Starflight data workbooks

Use the spreadsheets as annotated examples. The [verified starting
images](../media/start-and-resume.md), live instance links and original DOS
instructions determine addresses and behavior. Neither workbook is a
build dependency. The audit reads the stored BIFF values, including
cached results, without running Excel, recalculating or editing the
workbooks. [Hashes](workbooks.sha256) identify the revisions checked.

## What agrees

| Check | SF1 | SF2 |
| --- | ---: | ---: |
| Addressed data byte cells checked | 29,674 | 33,617 |
| Equal at the literal address plus column offset | 29,506 | 33,389 |
| Additional matches after record alignment | 168 | 228 |
| Differences against the aligned record | 0 | 1 |
| Systems / planets | 270 / 811 | 165 / 542 |
| Encounters / fluxes / nebulae | 318 / 64 / 70 | 286 / 65 / 27 |
| Selected decoded values agreeing | 7,064 | 5,432 |
| Decoded cells flagged for review | 662 | 416 |

The byte counts cover explicit address and hex blocks, including short
rows. They count cells, not unique disk offsets. The single SF2 exception
matches a literal padding byte but disagrees with the aligned pointer.
Do not add it to the other two counts. See the [table breakdown](workbook-summary.csv).
An addressed block can be a fragment, an unrelated record or one of
six lines of a trade route. Blank address-only rows have no byte evidence.

The independent [world check](../../tests/world_layout.py) walks the existing
[validated circular lists](../../tests/start_state.py), including planets in
boxes. The five world tables cover every linked instance of their respective
classes. SF1 has four non-star fragments among the 274 addressed star rows.
Counting spreadsheet rows would overstate the number of systems.

* The displayed system, encounter, flux and nebula coordinates agree
  with little-endian words divided by eight. The SF2 trade routes use
  the same scale for all 120 checked segment coordinates.
* All 50 equipment price cells and 39 weapon damage cells agree. In
  CONFIG-OV the class prices run backwards in each ten-byte row and
  scale by 100. The tables start at loaded offsets eb81 and ea76.
  DAMAGE-OV laser/missile tables are ed04/f22a and e9ae/efd5 respectively.
  The [SF1](../../starflt1-out/overlays/DAMAGE-OV.c#L792) and
  [SF2](../../starflt2-out/overlays/DAMAGE-OV.c#L912) routines apply further
  calculations. A table entry alone does not predict the final hit.
* SF2 Encounters AR contains 223 present and 63 past entries. The
  [release code](../../starflt2-out/overlays/HYPER-OV.c#L3363) checks both
  instance bytes 28 and 29 against PAST. Byte 27 is a separate gate.
  All 604 initial encounter records across the games have byte 27 set
  to 1. This supports the [encounter field correction](source-recovery.md#correcting-a-disassembly-alias).
  Preserve separate flags in a native save even though the two era bytes
  are complementary in this starting image.
* Other checks sample race skill bytes, vessel stats, merchandise prices,
  lifeform stats and trade data. Agreement on an integer or scale cannot
  verify a proposed gameplay meaning. Free-form notes, every translated
  name, the behavior of every unknown field and source edition remain open.

## Orbit errors that affect gameplay

SF1 Star Systems AV:BC has 662 incorrect position cells across 171
systems. SF2 AX:BE has 366 across 91. The stored results match reversing
only the significant binary digits and then left-padding to eight.
The game tests the low bit first across all eight positions. SF1 row 18
and SF2 row 19 both have mask 34 hex. The sheet marks 5, 7 and 8. The
game marks **3, 5 and 6**. The planet count still agrees, so a count-only
test misses this problem.

The [SF1](../../starflt1-out/overlays/HYPER-OV.c#L1845) and
[SF2](../../starflt2-out/overlays/HYPER-OV.c#L1780) map loops use I BIT
for I from 1 through 8. The recovered HYPER-OV.CMP lines 438–441 agree.
The [kernel test](../../tests/forth_runtime.py) runs both original BIT words
and compares the SF1 interpreter too. The generated orbit lists pair
occupied slots with planets in sibling order, following
[the extractor](../../src/extract/extractdata.c#L86) and the low-to-high
scan in [PLSET-OV](../../starflt2-out/overlays/PLSET-OV.c#L373).

A planet's ordinal among occupied positions is distinct from the orbit
slot. All 811 SF1 ordinal values match sibling order. SF2 column BG has
50 disagreements, including BG22:BG25. Treat those as review items if
the author used a different numbering convention. Keep the instance
address alongside coordinates and orbital slot when comparing captures.

## Offset and map issues

* [Instance headers](../../src/extract/instance.c#L33) start with three
  24-bit pointers. The sheets often start six bytes into the header and
  append the next physical record's first six bytes. The next physical
  record need not be the next sibling. Block-end padding can intervene.
  SF1 Fluxes A61:A67 is one byte early. Star Systems V371 is three bytes
  early. In SF2 Star Systems AL315 the stored 20 hex matches padding at
  1d7fb. The next actual record begins at 1d800 with 53 hex. Do not
  reconstruct links by copying these rows.
* SF2 Races A3:A4 repeats 2C480. A4:A9 are one 20-byte record early.
  Directory entry 16 and the full row bytes place those records at
  2C494 through 2C4F8. SF2 Vessels AM35 has a cached #VALUE! error
  beside a row with no raw bytes.
* SF1 Star Systems and Weapon Damage refer to STAR2B in headers.
  SF2 Elements refers to STARB. The addressed bytes belong to the
  respective game's B disk. The maps and data sheets describe different
  levels of the disk layout. For example an item table may skip a
  reserved record, and several classes share the INSTANCE allocation.
* SF1 map sizes agree with the 97 inclusive ranges. Of 130 SF2 ranges,
  127 sizes equal end minus start, omitting the final byte under the
  inclusive convention. STAR2B.COM Map rows 105–107 disagree by more.
  SF2 CONFIG-OV starts at 373c0 on disk, versus 36b10 in row 69.
  SF1 STP-OV occupies 58230–587cf, versus 581df–587f1 in row 96.
  Use the binary directory when checking mutable regions or selecting
  an overlay. A byte match here cannot prove a pristine starting state.

## Reproduce

Run `make test-world` with the reference inputs alone. The generated
`build/audit/sf1-orbits.csv` and `sf2-orbits.csv` include empty systems.
Offsets are B-file instance header addresses. `make test-static` includes
this check. Run `make test-resume` for the guest BIT comparisons.

For the optional read-only workbook check, run from the repository root.

```sh
python3 -m pip install --target build/xls-deps xlrd==2.0.2
make test-workbooks WORKBOOK_DIR="$HOME/Downloads/starflight"
```

The [audit](../../tests/workbook_audit.py) writes summary.csv, issues.csv
and maps.csv under ignored build/workbooks. The issue report distinguishes
literal file values from candidate aligned values. The map report gives
signed start and end deltas for matching directory names. A name match
alone does not establish that two ranges should coincide. No workbook
or expanded game table is tracked.
