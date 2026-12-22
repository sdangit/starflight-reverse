# Starflight 1 source comparison

See the [starting image and resume audit](start-and-resume.md) for player
records, startup resets and values restored from the stacks.

Keep the working set directly in `starflt1-in/`. The subdirectories
preserve the supplied distributions, including nested game sets and support
files. Finder metadata (`.DS_Store`) was excluded. Collection names identify
the supplied sources. They do not establish release dates.
Git ignores everything under `starflt1-in/` except the tracked placeholder.

| Source | Path under `starflt1-in/` | Files copied | STARFLT.COM bytes | Disk layout |
| --- | --- | ---: | ---: | --- |
| Working set (unknown provenance) | `.` | Already present | 54,183 | Repository |
| TDC untagged | `tdc/` | 17 | 54,198 | TDC |
| TDC [a1] | `tdc-a1/` | 3 | 54,332 | TDC |
| TDC [a2] | `tdc-a2/` | 12 | 54,198 | TDC |
| eXoDOS | `exodos/` | 29 | 54,183 | Repository |
| GOG | `gog/` | 17 | 54,183 | Repository |

Six sources contain nine complete sets and four distinct combinations of
the three game files. All executables contain the FORTHOUGHT 2.52 banner. All sets
have a 256,000-byte STARA.COM and a 362,496-byte STARB.COM. Neither the
banner nor the disk sizes uniquely identify a build.

Run `shasum -a 256 -c docs/media/starflight1.sha256` from the repository root to
verify the [original fingerprints](starflight1.sha256) of the 27 game
files and the extra STARB.CO_. These hashes identify the copies examined
here. They do not establish an official or unmodified release.

## Embedded copies in eXoDOS and GOG

All five sets below match the working set byte for byte across STARFLT.COM,
STARA.COM and STARB.COM, including SAVE and INSTANCE. The matching hashes
cannot establish where the original working set came from.

| Directory under `starflt1-in/` | Role indicated by the supplied launch scripts |
| --- | --- |
| `exodos/` | Active game in `exo_starfly` |
| `exodos/state/` | New game template copied into the active directory by `run.bat` |
| `exodos/BACKUP/` | Backup and restore slot used by `run.bat` |
| `gog/STARFLT/PLAY/` | Active game launched by `bxlaunch.bat` from `C Starflight 1.harddisk` |
| `gog/STARFLT/START/` | Reset template copied into PLAY by `RESET.BAT` |

The eXoDOS launcher warns that playing changes the game files. Its bundled
`sfwheel.zip` contains only `SF.COM` and `SF.DOC`. Keep each directory intact
when comparing future downloads, since the active and backup copies can diverge.

## Disk regions

Offsets are zero-based decimal bytes within each file, inclusive at both ends.

| File | Entry | Working set (unknown provenance) | All three TDC sets |
| --- | --- | ---: | ---: |
| STARA.COM | SAVE | 62,464–186,463 | 58,368–182,271 |
| STARB.COM | INSTANCE | 4,096–154,623 | 3,072–153,599 |
| STARB.COM | STP-OV | 361,008–362,447 | 360,160–361,599 |

The [directory description](../../README.md#directory-in-staracom-and-starbcom)
covers the working set. The [extractor](../../src/disasOV/extract.c#L111)
reads 48 records per 1,024-byte block in STARA.COM. Each 21-byte record
has a 12-byte name and little-endian start and end paragraph numbers at
offsets 13 and 15. Multiply the start by 16 and use `(end + 1) * 16` as the
exclusive upper bound. Subtract 256,000 for STARB.COM offsets. Scan four
directory blocks for the working set and three for TDC. A fourth TDC block
would interpret payload bytes as directory records.

Compare named payloads after resolving each set's layout. Of 105 shared
entries, 39 match exactly between the working set and untagged TDC and 66
differ. Only the working set has separate CGA, EGA and FONTS entries.
The working set reproduces the repository's disassembly when the generator
uses the same formatting order. The TDC sets have not been validated for
use with the emulator.

## TDC comparisons

The three TDC sets share the same entry positions and lengths. Counts below
are differing byte positions relative to untagged TDC.

| File and region | [a1] | [a2] |
| --- | ---: | ---: |
| STARA.COM directory area | 3 | 0 |
| STARA.COM SAVE | 95,834 | 0 |
| STARB.COM directory area | 1 | 0 |
| STARB.COM INSTANCE | 795 | 0 |
| STARB.COM GAME-OV | 5,055 | 0 |
| STARB.COM COMM-OV | 68 | 0 |
| STARB.COM HYPER-OV | 37 | 0 |
| STARB.COM PORTMENU-OV | 9 | 0 |
| STARB.COM LSYSICON | 9 | 0 |
| STARB.COM STP-OV | 8 | 2 |
| STARB.COM TDEPOT-OV | 6 | 0 |
| STARB.COM PERSONNEL-OV | 4 | 0 |
| STARB.COM CONFIG-OV | 4 | 0 |
| STARB.COM SHIPBUTTONS | 2 | 0 |
| **Both data files combined** | **101,835** | **2** |

**[a1]** has a populated SAVE region. In the other eight sets every SAVE
byte is a space. SAVE and INSTANCE account for 96,629 differences (94.9%).
A staged demo scenario could account for the populated records. INSTANCE
also contains initial world data, so differences alone cannot prove prior play.
The remaining 5,206 bytes include changes to code overlays. The
[DOS save audit](../saves/save-compatibility.md) confirmed writes to overlay variables
and stack buffers during play. The populated [a1] pair has zero timestamps
and save flags. Its loadability remains unverified. See the
[save routine](../../starflt1-out/overlays/GAME-OV.c#L2541) and the
[emulator's in-memory writes](../../src/emul/call.c#L232).

**[a2]** matches untagged TDC's STARA.COM exactly. Its STARB.COM matches
the extra `tdc/STARB.CO_` byte for byte. The two STARB.COM files differ
only at offsets 361,445 and 361,446 inside STP-OV. The two STARFLT.COM
executables differ at 14 byte positions, excluded from the table above.

## What the TDC alternates appear to be

The [Total DOS Collection naming convention](https://github.com/MobyGamer/total-dos-launcher/blob/master/tdc%20naming%20conventions.txt)
uses [a1] and [a2] to distinguish alternate copies. The numbers establish
neither release order nor a publisher version.

- **[a1] looks like a demo build.** Only this executable contains
  `STARFLIGHT DEMO OVER` (file offset 54,233). The populated STARA.COM
  SAVE image also contains the Forth name `END.DEMO` (final letter has
  its high bit set) and the same message. The ship at STARB.COM 0x96f0
  is COOL DOG, with six named crew and 80,560 credits. A prepared scenario
  is plausible. The original distributor and intended limits are unknown.
- **[a2] has different display initialization.** All 14 executable changes
  are contiguous at 0x8ccc–0x8cd9. After the Hercules branch, [a2] calls
  BIOS INT 10h with mode 5 for menu choice 1 and mode 4 otherwise, skipping
  the direct video controller setup in untagged TDC. The installer and
  backup instructions also differ. Who changed the display code is unknown.

## Unsaved exits across DOS copies

No supplied build showed a fix for losing the working save on resume.
Run `python3 -B tests/sf1_save_editions.py` with the archived media present.
It follows the load and save calls in all nine sets and the alternate B file.
These are Forth code field addresses in GAME-OV, two bytes before each body.

| Media | LOAD.GAME | Warning check | CLRSAVE | SETSAVE |
| --- | --- | --- | --- | --- |
| Working, GOG, eXoDOS | 0xee13 | 0xe7b4 | 0xed90 | 0xed70 |
| TDC, alternate B, [a2] | 0xedc4 | 0xe822 | 0xed45 | 0xed25 |
| TDC [a1] | 0xed55 | 0xe824 | 0xecc8 | 0xeca8 |

The [reference test](../saves/save-state.md#why-a-working-copy-matters) reproduces
the warning with both DOS and exported saves. Its menu labels option 9
`END GAME UNSAVED`. All three TDC sets say only `END GAME`.

In DOSBox Staging at 3,000 cycles, disposable TDC, [a2] and untagged TDC
with STARB.CO_ substituted for STARB.COM all behaved alike. Using display
choice 1, saving with Esc then 1 set both 16-bit markers at 0x0bf8 to one.
Resuming and choosing Esc then 9 left both zero with the original nonzero
timestamps at 0x0bf4. Relaunching and acknowledging the prompts exited
without changing either file. The warning text in TDC was identified
statically. In [a1] the same initial save sequence left both files unchanged,
so its full save and resume cycle remains unverified.

The GOG launcher runs PLAY directly. RESET copies START over PLAY and
starts over. GOG and untagged TDC include REMEMBER and GOBACK for manual
snapshots. TDC [a2] documents copying the COM files by hand. eXoDOS offers
manual backup (3) and restore (4). Check the actual destination before
relying on it, since REMEMBER writes to a drive-root folder and restore
reads a relative BACKUP folder. None of these normal launches automatically
preserves the last good pair. Back up immediately after saving, before
starting the next session.

## What STP-OV does

The [SECURE entry point](../../starflt1-out/starflt.c#L29387) loads this
1,440-byte overlay and calls STP. The overlay [prompts for a security
code](../../starflt1-out/overlays/STP-OV.c#L669), requests confirmation,
[checks the response and handles a retry](../../starflt1-out/overlays/STP-OV.c#L847).
The repository does not spell out the initials. The two TDC bytes are in
this overlay, outside the saved game regions. Their precise effect and
which copy came first remain unverified. The checked-in disassembly is
for the working set, so its absolute offsets cannot be applied to TDC.

For each additional source, keep a separate ignored folder, record the
original hashes before running the game, then compare the directory layout
and named entries. Report SAVE and INSTANCE separately so that potential
state changes remain distinguishable from code and asset differences.
