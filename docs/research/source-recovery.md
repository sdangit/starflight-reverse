# Starflight 1 recovered source audit

[Tim Lee's archive](../../webarchive/www.sonic.net.zip) contains development
disks and printed listings. His November 2, 2002 `src/readme.txt` warns
that recovery was incomplete and disk contents can predate release.
[SFFiles](../../webarchive/SFFiles.zip) complements it with kernel text,
design notes and record layouts. Use the sources to interpret names,
stack effects and intent. Use the hash-checked DOS image to decide
what a specific release actually executes.

## Search and reproduce

With the local reference inputs installed, run from the repository root on
macOS with Xcode Command Line Tools and Python 3.

```sh
make recover-sources
open build/recovery/index.html
make test-recovery
```

Search for `DATASAVE`, `ed48`, `WED48`, `ATZERO` or `SET-TIRED-TIME`.
Clear the search to browse files or select **Reviewed SF1 mappings**.
The viewer runs offline. It links to the text or original PDF page.
Keep the local directory together. All extracts, OCR, and the viewer
are ignored under `build/recovery/`.

The [extractor](../../tools/recovery/extract.py) preserves original bytes
under `raw/` and writes UTF-8 under `text/`. Text paths append `.txt`.
Forth blocks have 16 rows of 64 bytes decoded as CP437. Line numbers
start at 1, blocks and rows at 0. For line n, divide n−1 by 16 to get
the block and use the remainder for the row. PDF page numbers start
at 1. The [scanner](../../tools/recovery/scan.swift) uses PDFKit and
Vision locally, caching positions and confidence by PDF and scanner
hash. Recognition can vary across macOS versions. For a visual check,
open the linked PDF. OCR can lose comment markers, confuse zeros with
letters and misread punctuation, line numbers or entire words.

The run covered all 204 non-directory members, 15 from SFFiles and
189 from Sage. It found 26 block files, two kernel texts, 23 other
texts, 93 HTML files and 60 PDFs. All 360 pages yielded text, including
330 pages of source listings and 30 development pages. Some HTML is
only navigation. Twenty-five development HTML files have image links.
Missing external scans cannot be reconstructed from those links.
Two apparent HTML files actually contain blocks, including
`Disk-DEHEAD.BLK/KILLIT/index.html`, byte-identical to `ATZEROA.CMP`.
The inventory preserves duplicates and their provenance.

| Local output | Interpretation |
| --- | --- |
| inventory.csv | Member path, type, byte length and SHA-256 |
| pages.csv | PDF page coverage and recognized line counts |
| definitions.csv | Declaration text, source location, apparent stack effect, scope, header, index label and address when available |
| candidates.csv | Subset whose reverse-engineered labels look like Wxxxx, including reviewed rows |
| differences.csv | Potential kind, field layout or value discrepancies for manual review |

The [indexer](../../tools/recovery/index.py) reads 2,227 linked dictionary
headers directly from the reference images. It also uses the pre-C
disassembly index, which includes assigned names. This run identified
6,712 possible declarations, including duplicates and OCR noise. Of
these, 3,381 were unresolved and 108 ambiguous. The remaining rows
point to 1,691 distinct unit/address pairs. Of those, 129 have Wxxxx
labels. The first pass flagged 178 rows. After correcting the DPART alias and
field comparison scope, 177 remain in the current run.

* **reviewed** means a manually identified correspondence covered by
  [repeatable checks](../../tools/recovery/verify.py). The
  [checked map](sf1-source-map.csv) records the evidence per word.
* **header** matches a surviving name. **index-name** can match a
  reverse-engineered label or a label with a numeric suffix removed.
  **global-** means the source unit was uncertain. A unique spelling
  across units is weaker evidence. Even a correct name can hide changed
  behavior.
* **field-layout** uses an unambiguous class/offset/size triple.
  **order-candidate** uses equal-length runs of compatible word types
  between two anchors. Both require review. Automated suggestions
  never rename a word or modify generated C.

## Discrepancy triage

The local `triage.csv` adds the historical and release values to
`differences.csv`. These categories describe the evidence behind each
match. A category alone cannot establish equivalence.

| Rows | Category | Interpretation |
| ---: | --- | --- |
| 66 | scope-review | The source unit is unknown. Check the original listing and overlay before adopting a name. |
| 36 | palette-lookup | Historical constant declarations cover 16 release words. All 16 return values from a substituted palette in both engines. |
| 33 | machine-code | A declaration corresponds to a self-pointing x86 word. D2* and EASY-BITS are exercised by the arithmetic comparisons. Terrain routines still need independent coverage. |
| 13 | value-review | Four names recur, ENCRADIUS, INITIAL-DPB, SIGBLK and MUSSEG. The 23040 versus 1797 INITIAL-DPB comparison spans uncertain source scopes. |
| 12 | kind-review | Other scoped differences in definition type. Check callers before assigning behavior. |
| 9 | direct-store | Release code writes the cell. Initial values alone cannot establish runtime behavior. |
| 4 | placeholder | Two versions of DISYS explicitly identify END-CX and END-V as later patches. |
| 3 | field-metadata | ITEMS-OV offsets and widths agree. Only the class byte differs. |
| 1 | field-offset | The OCR text repeats NAV. HYPER-OV.CMP line 170 distinguishes NAV from ^NAV and both descriptors match the release. |

### Correcting a disassembly alias

The original mapping named DPART-OV ef6e PHRASE$. The generated C thus
used one identifier for two different descriptors. In the shipped
thread, f026 calls resident bc82 (class 48, offset 11) and advances by
one before reading the string. The other caller checks class 61 and
species 9, then f3c5–f3c9 clears a single byte at offset 27. This matches
`Disk-HYPER-OV.CMP/HYPER-OV.CMP` line 76, ?ENCOUNTER-ON. The old
DPART source line 16 still describes a local phrase field. It has no
direct local equivalent under that name in this release.

The [corrected listing](../../starflt1-out/overlays/DPART-OV.c) separates
the symbols. The regression executes the clear through both engines,
checks the adjacent byte, instance dirty flag and untouched phrase data,
and scans for conflicting resident/overlay field names. SDL already
uses the original addresses, so the label correction affects analysis.

### Runtime writes to constants

[47 direct stores to 29 cells](sf1-constant-stores.csv) follow a LIT of
a parameter address with opcode 2214. The [scanner](../../tools/recovery/triage.py)
covers adjacent direct store words. Computed addresses, helper calls,
machine code and bulk copies can add other writers. Static sites do
not establish reachability. The inventory includes shield, weapon and
communication flags as well as flight speed and rule pointers.
`make test-recovery` checks this baseline without OCR.

In the original >EXPERT at b73c the first four writes install RULELIM,
CONDLIM, RULECNT and RULEARR. The next two compute CONDARR and CFLGARR
using the freshly rebound limits. Three tests cover zero, ordinary and
large unsigned byte counts. Preserve writable parameter cells and
overlay identity in the native runtime. Folding constants to host
literals requires proof for each cell.

## Integer divide handler

`SFFiles/dir.txt` line 9 identifies ATZERO as the IBM AT divide
modification. The first page of `sage/src/SOURCE-11-05-85/ATZERO_CMP.pdf`
is dated July 15, 1985. In `sage/src/Disk-DEHEAD.BLK/`, both
`ATZERO.CMP` and `ATZEROA.CMP` preserve the commented fragment in
block 1. The April 24, 1986 date is on the loader block. BLDCOMP.BAT
and ACOMP.BAT reference the respective files.

The three register operations and five explicit bytes yield
`58 40 50 29 c0 29 d2 cf` at loaded offsets 01c4–01cb in **both**
reference executables. The first three bytes increment the stacked IP
by one. Entering at 01c7 skips that correction, clears AX and DX and
returns from the interrupt. The [startup probe](starflight-external-research.md#divide-faults)
selects the entry point. The archive establishes an early AT workaround.
It does not date the full probe, prove that the commented code was
compiled on those disks or explain every later SF2 maneuvering fault.
Keep the tested 8086 behavior separate from the floating-point DIV-0
word in SRC4.BLK.

## Save and resume

The 31 reviewed GAME-OV entries include **27 previously anonymous
labels** and four named primitives. Addresses are hexadecimal Forth
parameter addresses within the loaded overlay. Counts below are decimal.
See `sage/src/Disk-DEHEAD.BLK/GAME-OV.CMP`.

* Lines 19–36 match the constant run at de56–de7e and the return
  buffer at de86. Directory record 136 starts at block 61. Kernel,
  display, return stack, parameter stack and arrays begin at blocks
  61, 112, 128, 129 and 130. The kernel memory range begins at 3a48.
* Lines 738–767 emit PRMSAV, PRMLOD, RETSAV and RETJMP. After resolving
  SP0, R0, SDROP and RDROP, all 143 bytes match the release. The images
  include a two-byte pointer plus 1,000 parameter or 220 return bytes.
  RDROP is four **bytes**, SDROP zero. This supports the
  [interpreter's stack handling](../../src/emul/sf1_stack.h).
* Lines 829–914 identify the disk helpers and DATASAVE at ed48. The
  release adds LOAD-CO after DISK>ARR and (SETUP) before SAVE-BUFFERS
  in DATASAVE. The check pins the release call sequences. It does not
  assert that the entire historical Forth bodies are identical.
* Lines 914–926 explain why @HOST (eda2) precedes the kernel read
  and !HOST (edb8) follows it. The running host's environment survives
  the load. The release changes the setup calls inside !HOST. The
  saved kernel alone therefore cannot describe the resumed machine.
  Preserve the private image and test what the loader actually uses
  before omitting bytes from a portable save. See [resume paths](../saves/resume-paths.md).

## Timing and movement

The following PDF values were checked visually against the scans.
The addresses in the last column identify release cells, including
literals inside compiled definitions.

| SF1 parameter | SOURCE-11-05-85 listing | Disk-HYPER-OV.CMP/HYPER-OV.CMP | Reference |
| --- | --- | --- | --- |
| SET-TIRED-TIME wait | COMM-OV_CMP p. 4, 12,000 ms | — | COMM-OV dd6f, 20,000 ms |
| SET-OK-TIME reading term | COMM-OV_CMP p. 4, 45 ms/character | — | COMM-OV dd51, 55 |
| ENCRADIUS | HYPER-OV_CMP p. 2, 75 | line 39, 22 | HYPER-OV d9c0, 22 |
| MAXSPEED initial cell | HYPER-OV_CMP p. 2, 6 | line 45, 3 | HYPER-OV d9d8, 12 |

The communication formula also changes. Keep the [release timing
tests](../runtime/timing.md) for deadline boundaries and clock carry. A global CPU
speed adjustment cannot reconcile two different programmed delays.

The disk source at lines 823–837 and the [release !MAXSPEED](../../starflt1-out/overlays/HYPER-OV.c#L3101)
both assign to MAXSPEED. In the release, CSPEED selects 1 for context
3, a vessel-dependent result for 4 and TWELVE otherwise. The word has
constant opcode 2214. A native port that folds it to 12 would lose the
context change. An initial value difference alone cannot establish prior
play or even a difference in speed after setup.

`make test-recovery` checks the source map, AT fragments, release
literals and MAXSPEED write without OCR or a JIT. It requires both
games' verified inputs. `make test-resume` separately exercises the
original machine code and interpreter paths. Neither check establishes
complete save compatibility or a fully reconstructible development build.
