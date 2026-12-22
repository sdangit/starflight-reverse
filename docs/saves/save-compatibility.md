# What the DOS games actually save

See the [starting image and resume audit](../media/start-and-resume.md) for player
records, startup resets and values restored from the stacks. The
[field tests](../sdl/sdl-field-tests.md) exercise SF1 flight and combat and
SF2 terrain vehicle controls. The [Gorzek transfer](../sdl/sf2-gorzek.md)
checks the two weapon records across DOS and SDL saves.

**General byte compatibility remains unproven.** The [SF2 SDL cross-check](#sf2-sdl-cross-check) covers one starport scenario. We can
preserve the exact files from a completed DOS save today. Producing a new
save that DOS can resume requires the guest memory layout, stacks, overlay
writes and disk protocol to work together. Both games store a continuation
of the running Forth program. A record of crew, cargo and world state alone
would lose the point at which execution resumes.

The [original overlay code and x86 tests](../runtime/forthought.md#dictionary-pointers-in-saves)
also confirm that SF1 saves four live dictionary pointers in each saved
overlay header, even when their values happen to be unchanged.

## What was tested

DOSBox Staging 0.83.1, normal core, 3,000 cycles, dummy SDL video and audio,
fresh processes, isolated writable directories. SF1 used the [loose
reference trio](../media/starflight1.sha256) in EGA mode. SF2 used the [installed
TDC set](../media/starflight2.sha256) with its additional assets and the reference
COM files in VGA mode. All offsets below are decimal, zero-based and local
to one file. Ranges exclude their upper bound. Words are little-endian.

### Starflight 1

Start a new game, move right at the starport, press Escape, select 1 and
dismiss the completion prompt. Archive the files after return to DOS.
Boot a clone, observe the starport, move and save again. Boot another clone
of the second save. Load-only observations stop during play and are never
used as the next save. The executable stayed byte-identical.

| Observation | STARA.COM | STARB.COM |
| --- | --- | --- |
| First save vs pristine | 102,087 changed bytes including 5 in the header | 14 changed, 3 in the header and 11 in PORTMENU-OV |
| Repeat from pristine vs first save, same scripted keys | 4 changed, two in SEED and two in the checksum | Identical |
| First reload vs archived first save at the sampled point | Only byte 4088 changed from 1 to 0 | Same |
| Move and save again vs first save | 583 changed | 257 changed, 2 timestamp, 3 PORTMENU-OV and 252 GAME-OV |
| Reload second save vs archived second save at the sampled point | Only byte 4088 changed from 1 to 0 | Same |

The first two runs had the **same** timestamp word 0x52a4. A[66664,66666)
maps to [SEED](../../starflt1-out/starflt.c#L12984) at guest address 0x4ab0.
Its values were 0x2a99 and 0x7804. The checksum changed from 0xa209 to
0xa1c2. A timing or RNG difference can affect future play. Do not mask it
to make a replay pass or use the timestamp as a unique generation ID.

### The menu saves the clock on the parameter stack

The live [TIME](../../starflt1-out/starflt.c#L8892) words at 0x0188 and
0x018a lie below the saved DS range. They still survive. SF1's
[VECTORERRORS table](../../starflt1-out/overlays/GAME-OV.c#L564) includes
the high and low clock words and both halves of LAST-UPDATE.
[PUSHVECT and POPVECT](../../starflt1-out/overlays/GAME-OV.c#L1875)
save and restore those values around [the options menu](../../starflt1-out/overlays/GAME-OV.c#L2955).
PRMSAV stores that stack on disk. PRMLOD and RETJMP return through the
menu exit code. SF2's [VECTORS](../../starflt2-out/overlays/MODGAME.c#L735)
and [push/pop routines](../../starflt2-out/overlays/MODGAME.c#L2152)
use the same clock addresses.

In the captured starport frames the low word is at saved SP + 6 and
the high word at SP + 8. The 1,000-byte window ends at guest 0xf6f4.
The corresponding clock starts at A offset 133056 for SF1 and 180158
for SF2. These offsets depend on stack depth. The ordinary DS double
cells instead put the high word first, each word little-endian.

| Capture | Menu clock (ms) | LKEYTIM (ms) | KEYTIME (ms) | Header timestamp |
| --- | ---: | ---: | ---: | --- |
| SF1 first save | 79,750 | 79,201 | 86,603 | 0x52a4 |
| SF1 extra wait before selecting Save | 79,750 | 79,201 | 93,267 | 0x6cdb |
| SF1 either save reloaded, moved and saved again | 85,133 | 84,584 | 92,015 | 0x6805 |
| SF2 Save & Quit and Save & Resume | 49,190 | 46,499 | 53,543 | 0xd1a3 |

The longer menu wait advanced KEYTIME by 6,664 ms and left the saved
clock unchanged. After loading each pair in a fresh DOSBox process and
repeating the same movement and save script, all four timing columns
converged. The resulting A checksums still differed (0x52e4 vs 0x5390).
The [header timestamp](../../starflt1-out/overlays/GAME-OV.c#L1379)
samples a later 16-bit value. Using it to resume time would be incorrect.
The [hour calculation](../../starflt1-out/starflt.c#L25383) also has saved
state. SF1 A offsets 71710, 71724 and 71738 hold STAR-HR, STARDATE and
TIME-PASSING. All three were zero at the starport. REAL-MS at 72617
was 10,000 and LAST-UPDATE at 72633 was zero.

An alien timeout needs separate verification. The [SF1 communication
code](../../starflt1-out/overlays/COMM-OV.c#L1410) sets OK-TALK at 0x6240
(A offset 72696) and a 20,000 ms deadline at **COMM-OV local** 0xda4f
(B offset 254207 in its disk image). The resident symbol also named
TIRED-TIME at 0x608b is a different location. The starport captures
contain no demonstrated active dialogue deadline. Check whether saving
is allowed during the relevant exchange, whether the overlay is written,
and whether re-entry resets the deadline before testing remaining time.

### A disk overlay can contain live variables

The first save changed B at 229187–229188, 229580–229581, 229821,
229898–229901 and 230767–230768 inclusive. Subtract the PORTMENU-OV file
start 228864 and add its guest load address 0xe930. These map to five
variables in [PORTMENU-OV](../../starflt1-out/overlays/PORTMENU-OV.c),
WEA73, WEBFC, WECED, WED3A and WF09F. [SAVE-OVERLAY](../../starflt1-out/starflt.c#L19551)
writes overlay memory to disk. No INSTANCE bytes changed in this short test.

The second save contains an especially useful check. **B[331606,331828)
in GAME-OV equals the entire previous A[131072,131294) return-stack
record**, byte for byte. [WED22](../../starflt1-out/overlays/GAME-OV.c#L2324)
stages it at 0xde86. With GAME-OV starting at 331536 and loaded at 0xde40,
this predicts exactly 331606. The previous stack can survive outside SAVE.

Consequently a changed overlay does not by itself identify a new release.
Nor can we assume every overlay difference is gameplay. Compare against a
known pristine baseline and trace each changed field. The populated TDC
[a1] pair is a different layout. Its corresponding words at 3060, 3062
and 3064 on A are 0, 0xde76 and 0. B also has a zero timestamp and flag.
Treat it as residual data of uncertain origin, not a verified save fixture.

### A flag can precede the entire payload

In the reference headers [SIGFLD](../../starflt1-out/starflt.c#L16386)
locates signature bytes at 4080–4083, timestamp at 4084, checksum at 4086,
save flag at 4088 and version at 4090. [START.GAME](../../starflt1-out/overlays/GAME-OV.c#L3012)
uses the timestamp to choose the load path. A nonzero timestamp can also
mean a game is in progress. [WE7B6](../../starflt1-out/overlays/GAME-OV.c#L1520)
checks the flag. [SETSAVE](../../starflt1-out/overlays/GAME-OV.c#L2396)
runs before the payload writer.

A separate repeat sampled the host files approximately every 10 ms.
These times measure visibility to the host, not guaranteed write ordering
within DOS or crash durability.

| Seconds since launch | First observation |
| --- | --- |
| 15.19 | Both timestamps 0x1531, both flags zero |
| 22.18 | Both flags 1, both timestamps 0x52a4, all five payload regions still spaces |
| 22.80 | First region contains data |
| 23.96 | Outer space contains data |
| 24.42 | Arrays contain data, both stack records still spaces |
| 25.56 | Both stack records populated, A checksum 0xa2da, B checksum still 0x2020 |

On a reused pair the old payload might already look valid. A matching
checksum and two set flags cannot establish that the latest save finished.
On load [WED92](../../starflt1-out/overlays/GAME-OV.c#L2415) clears the flags
while leaving the payload and its matching checksum in place.

## Byte map and independently computed checksums

The [SF1 transfer loop](../../starflt1-out/overlays/GAME-OV.c#L2098) adds
unsigned bytes modulo 65536, including only the used length of a final
partial block. [SF2 MODGAME](../../starflt2-out/overlays/MODGAME.c#L2370)
uses a related layout. For these captures the sum of the three indicated
A slices exactly reproduces the stored word at 4086 in all six SF1
completed saves (including the two menu delay tests) and both
SF2 LASTSAVE pairs.

| Guest data | SF1 A range | SF2 A range | In sum |
| --- | --- | --- | --- |
| DS from 0x3a48 up to OVA | [62464,104440) | [76800,118440) | Yes |
| Outer space | [114688,131072) | [129024,161892) | Yes |
| BP and 220 bytes | [131072,131294) | [178176,178398) | No |
| SP and 1,000 bytes | [132096,133098) | [179200,180202) | No |
| Arrays | [133120,176784) | [180224,244256) | Yes |

**The guest sum excludes both stacks, all of B, other overlays, headers
and padding.** It is a diagnostic for the covered bytes. Preserve and hash
both entire images independently and bind them to the same generation.

The measured OVA values were 0xde40 and 0xdcf0. The array length depends on
guest memory configuration. The expression is
`((SYSK * 64 - 1 - base) * 16) & 0xffff`, using LFSEG + 0x32 for SF1
and SSYSEG for SF2. The captured bases 0x76d6 and 0x71dd are consistent
with SYSK 518 and lengths 43,664 and 64,032. The generated C for
[ARRAYSPACE](../../starflt1-out/overlays/GAME-OV.c#L2195) shows a right shift.
The [actual 16* instruction](../../starflt1-out/starflt.c#L12766) shifts left,
as does [SDL](../../src/emul/call.c#L2573). Do not hard-code these measured
ends into a general importer or clear the gaps.

### The saved stacks control execution

[PRMSAV and RETSAV](../../starflt1-out/overlays/GAME-OV.c#L1999) copy fixed
windows below the guest stack bases at [0x078c] and [0x078e], including
bytes outside the active frames. PRMLOD restores SP. RETJMP restores BP,
adds four, takes the next instruction pointer from that frame and resumes
Forth dispatch. In the first capture BP was 0xf7ae and SP was 0xf6c4.
The debugger's [0xf7ce](../../src/emul/callstack.c#L16) is two bytes
below the actual R0 at 0xf7d0. [Executing RETJMP](resume-paths.md)
gives SI = 0x4a56 from A[131264,131266), the EXIT in CASE. The next
return at A[131266,131268) is 0xf4f6 inside GAMEOPTIONS.

[SF1 DATALOAD](../../starflt1-out/overlays/GAME-OV.c#L2430) also preserves
11 HOST entries around restoring DS, including memory, cache and graphics
settings, then rebuilds runtime structures. SF2 has 15 entries. A direct
memory copy into a new process would skip this work. Validate guest bounds
and stack pointers before using imported data. A native rewrite without
the guest execution model needs a way to reconstruct these continuations
or a narrower set of supported conversion points.

## Starflight 2 has a different completion protocol

Launch STARFLT2 VGA, reach the starport and use Escape option 1 (Save &
Resume) or 2 (Save & Quit) in separate fresh runs. [The copy routine](../../starflt2-out/overlays/MODGAME.c#L3073)
creates LASTSAVE.SVA and LASTSAVE.SVB sequentially. Test each by copying
it onto STAR2A.COM and STAR2B.COM in a fresh installed directory.

- Both archived pairs had **A timestamp 0xd1a3 and flag 1, B timestamp
  0x4dff and flag 0**. The quit pair visibly returned to the starport.
  Both reloads cleared A's flag and copied the exact 222-byte return
  record into A[247426,247648) in MODGAME. B remained unchanged on reload.
  A rule requiring both flags or equal timestamps would reject these saves.
- The quit copy matched both working files at exit. After resume the live
  A already differed from its LASTSAVE by 37 bytes in MODGAME. Archive
  the completed LASTSAVE pair before treating live files as equivalent.
- The two archived B files were identical. Against pristine B, 7 bytes in
  PORTMENU-OV and 6 in OP-OV changed in addition to the timestamp. The
  archived A files differed at 38 bytes. Within the summed regions only
  A[85980] changed, the low byte of LKEY (ASCII 1 vs 2). The checksums
  were 0x28c6 and 0x28c7. The remaining differences include stack data.
  No other installed source files changed in these runs.

## Versioned SDL saves

`make test-dos-saves` runs [both starport tests](../../tests/dos_saves.py)
in temporary directories, using DOSBox Staging with the normal core at
3000 cycles. Each starts with a versioned SDL save and the playtest
balance. The harness puts its pair in a private DOS installation, moves
right once, saves and verifies the DOS result. SF2 waits for both
LASTSAVE files to match both complete live disks before ending the
disposable DOS session. A fresh SDL process loads the DOS pair, moves
again and resaves to RAM. The final walker coordinates are (58,99) in
SF1 and (36,82) in SF2. The originals stay unchanged. This covers these
specific continuations.

The SF1 purchase case (`python3 -B tests/dos_saves.py --purchase`)
uses `--dev` and buys two cargo pods before saving in SDL. After DOS moves the walker
and saves, the ship has three pods and both BANK balances are 8,999,000.
SDL continues from the DOS position and ends at (100,52). For all
round trips the final RAM-only save must write the SF1 block containing
the checksum and resume flag or every block of both SF2 LASTSAVE files.

### Bridge round trips

`make test-dos-bridge` launches from a disposable preflight fixture,
saves the bridge in SDL slot 4, then boots DOSBox with that pair.
DOS selects the next officer with Down and saves. The test checks the
save flag, checksum and unchanged eight bank bytes. SF2 also requires
both LASTSAVE copies to match their working disks. A fresh RAM-only
SDL replay loads the DOS result, verifies the changed screen, presses
Up and checks that the original frame returns before saving.

| Game | Restored SI / BP | Before DOS | After DOS Down | After SDL Up |
| --- | --- | --- | --- | --- |
| SF1 | 4a56 / f79a | 5c9e3465 | 9609b1e5 | 5c9e3465 |
| SF2 | f360 / f792 | 4568fdfd | 17b290fd | 4568fdfd |

The hashes are SDL framebuffer checks at the active ship controls.
They establish a visible selection change across the handoff. DOS
pixels, elapsed timers and every byte on disk can still differ.

## SF2 SDL cross-check

The [SF2 SDL runner](../../src/emul/sf2.c) executed the original SF2
program and VGA driver with Unicorn on Apple Silicon. A diagnostic build
copied its RAM-only LASTSAVE pair to ignored test files after completion.
The normal executable does not export these files.

- A new SDL game reached the docking bay and saved. A's checksum was
  0xf09b. DOSBox loaded the pair at the starport.
- An isolated copy of the original DOSBox Save & Quit pair (0x28c7)
  loaded in SDL, cleared the flag, accepted movement and saved again.
  The new checksum was 0x7da7. DOSBox loaded the new pair and accepted
  movement. The independent byte audit matched both SDL sums.

The regular `make test-sf2` checks that PORT.RAW was loaded, the program
exited after the scripted Save & Quit sequence, A's flag is set and both
LASTSAVE files exactly match the working images. The cross-engine checks
above were separate experiments. They establish one continuation path,
with no claim of identical game behavior or timing across sessions.
See the [write inventory](write-inventory.md) for measured transfer ranges.

## Repeating the comparison

Run [the read-only audit](../../tests/save_audit.py) from the repository
with the original references available. It checks baseline hashes and
directory identity, reports changed directory entries and recomputes the
observed sum. It does not execute game code or certify a pair as safe or
complete. A mismatch can also indicate a different memory profile.

```sh
python3 tests/save_audit.py 1 /path/to/STARA.COM /path/to/STARB.COM
python3 tests/save_audit.py 2 /path/to/LASTSAVE.SVA /path/to/LASTSAVE.SVB
shasum -a 256 -c docs/media/starflight1.sha256 docs/media/starflight2.sha256
```

For a lossless archive or repackaging round trip, require exact equality of
both payloads. For a new in-game save require successful fresh-process
reload and continuation in each direction, plus a byte-level explanation
of differences. Test SDL against DOS before using SDL as a reference for
Apple. Include crew creation, cargo, planetary changes, flight, encounters,
death, interrupted writes, alternate memory and display configurations,
and repeated saves. The tests above cover only specific paths. A [scenario conversion](save-state.md#recreating-a-test-scenario)
can still support a narrower comparison when exact continuation is unavailable.
