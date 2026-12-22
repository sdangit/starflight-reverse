# Starflight 2 source comparison

See the [starting image and resume audit](start-and-resume.md) for player
records, startup resets and values restored from the stacks.

Six supplied distributions contain eight sets of the three core files.
There are **three distinct builds**. The working copy in `starflt2-in/`
comes from GOG. Its three files also match all three eXoDOS copies, the
installed TDC set and TDC installer [a1] byte for byte.

## Local inventory

Paths are relative to `starflt2-in/`. Original folders retain their
contents and nested copies. The working trio and decoded files are separate
copies. Git ignores everything under this directory except the placeholder.

| Supplied distribution | Local folder | Files | Core sets | Comparison with GOG |
| --- | --- | ---: | ---: | --- |
| eXoDOS, `exo_starfly2` | `exodos/` | 25 | 3 | Identical in the root, `state/` and `backup/` |
| GOG, `C Starflight 2.harddisk` | `gog/` | 20 | 1 | Reference |
| TDC installed, Electronic Arts | `tdc/` | 24 | 1 | Identical |
| TDC installer, Electronic Arts | `tdc-installer/` | 10 | 1 | Distinct PEA build |
| TDC installer [a1], Electronic Arts | `tdc-installer-a1/` | 8 | 1 | Identical after unpacking |
| TDC installer [a2], Binary Systems | `tdc-installer-a2/` | 8 | 1 | Distinct PAK build |

The eXoDOS launcher uses `state/` to start a new game and `backup/` to
restore progress. The installed sets share 17 identical top-level game
files. TDC includes seven additional EGA files. GOG includes its launcher,
manual and map. The local working trio is excluded from the eight-set count.

## Installer contents

The decoded files are in `unpacked/<installer-folder>/`. All three
installers yielded 24 files each without executing DOS programs. All 21
support files match the installed TDC copies, including R2.OVL. Installer
[a1] matches the installed TDC set across all 24 files.

The untagged installer stores named records in eight PEA archives. Each
48-byte header includes the filename at offset 3 and little-endian unpacked
and packed lengths at offsets 21 and 25. The LZW streams decoded to the
declared lengths and ended with code 257. The [a1] and [a2] installers use
seven PAK archives each. Each record starts with two little-endian 32-bit
lengths followed by an LZSS stream. The first length includes the second
length field. STARFLT2.COM is the first record of R2.PAK. We matched [a1]
records by content to identify filenames, then used the same record order
and verified output lengths for [a2].

## Differences from the working copy

The first three numeric columns count differing bytes at equal file offsets.
The last column compares payloads after locating them in each build's own
directory. Large raw differences can result from moving an entry.

| Build | STARFLT2.COM | STAR2A.COM | STAR2B.COM | Identical payloads |
| --- | ---: | ---: | ---: | ---: |
| GOG and matches | 0 | 0 | 0 | 109 of 109 |
| TDC installer | 514 | 9,799 | 117,925 | 51 of 109 |
| TDC installer [a2] | 494 | 4,821 | 163,788 | 33 of 109 |

All sets have the same file sizes of 54,512, 256,000 and 362,496 bytes,
respectively. We used the [directory reader's format](../../src/disasOV/extract.c#L111)
to compare the 109 entries with allocated payloads by directory index.
The names agree at each index. The untagged installer changes 53 entry
ranges and [a2] changes 74. Both builds differ in code and assets even
after accounting for relocation.

The following regions match byte for byte across all sets. Offsets are
zero-based and inclusive, relative to the individual file.

| File | Entry | Byte range | Contents |
| --- | --- | --- | --- |
| STAR2A.COM | SAVE | 76,800–244,799 | 168,000 spaces |
| STAR2B.COM | INSTANCE | 4,096–178,895 | Identical world data |

## Starting equipment and startup credit

All eight supplied sets and the loose copy agree on the ship at
STAR2B.COM offset 0x22b7c. The [starting-state audit](start-state.csv)
follows the player links to find it. [CONFIG-OV](../../starflt2-out/overlays/CONFIG-OV.c#L457)
counts six cargo bays (mask 0x003f at SHIP +0x1f), one jump pod (+0x56)
and zero blasto pods (+0x57). This explains the displayed total of seven.
The [class display](../../starflt2-out/overlays/CONFIG-OV.c#L771) reads the
low three bits at +0x14, +0x1a, +0x12, +0x1c and +0x1e. In screen order
the engines, shields, armor, missiles and lasers are 1/1/1/0/1.
Preserve this equipment when starting a fresh campaign.

The testing credit is present in every MODGAME payload at STAR2A.COM
offset 0x3dd55, except that the untagged installer places it at 0x3dd49.
In the reference, [START](../../starflt2-out/overlays/MODGAME.c#L3524)
calls [WF402](../../starflt2-out/overlays/MODGAME.c#L3407) before checking
the timestamp. It prints the credit and requests a 3000 ms wait.
The SDL replay checks that the two BIOS scroll requests leave each
startup line on its own row.

## Verification

Run `shasum -a 256 -c docs/media/starflight2.sha256` from the repository root.
The [manifest](starflight2.sha256) covers 95 source files, 72 unpacked
files and three working copies. These hashes describe the supplied copies
before play. The collection labels do not establish release chronology.

On Apple Silicon, a temporary build of `disasOV2` using the GOG files
found 7,600 words. The generated output differed in 12 DOTASKS or DOTASKS2
lines. The [parser](../../src/disasOV/parser.c#L524) formats multiple names
using a [shared buffer](../../src/disasOV/utils.c#L42). Forcing right-to-left
formatting order in the temporary build reproduced the checked-in
`starflt2-out/` tree exactly. This verifies the reference inputs for
disassembly. It does not validate the generated calls or establish gameplay
compatibility for the other builds.
