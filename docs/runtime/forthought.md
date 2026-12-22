# FORTHOUGHT in the two DOS games

Both reference executables identify themselves as FORTHOUGHT 2.52 for
Binary Systems on IBM PC, by Fantasia Systems. The banner is evidence of
a shared runtime family. Addresses below are hexadecimal offsets in the
loaded COM segment. Subtract 0100 for file offsets.

## What survives

Both games contain executable compiler routines. In `make test-resume`,
[the runtime test](../../tests/forth_runtime.py) sets STATE and DP in private
memory and supplies a colon code field above the resident image. It runs
the original LITERAL and COMPILE through NEXT. They emit the three cells
`175d 002a 1690` (LIT, decimal 42, EXIT) and advance DP by six. The test
then runs that code through a direct call, EXECUTE, CFAEXEC and a rebound
CR vector. All four return 42. Both games run under Unicorn, with SF1
also executing through the C interpreter. No input file is patched.

This demonstrates code generation and execution. The test supplies the
code field and invokes compiler words directly. Parsing a complete text
definition, rebuilding the kernel and reproducing the original development
environment are separate questions.

[pmig96's kernel investigation](https://pmig96.wordpress.com/starflight_kernel/)
reports an interactive prompt after changing BOOT-HOOK and QUIT. We
confirmed both shipped QUIT definitions start with BYE followed by BLK
and !. The archived GAME-OV source even has a commented final-build
instruction to replace zero with BYE. The upstream
[developer prompt](../../src/patch/patch.c) substitutes three no-ops,
decodes names and uses extra aliases. It therefore also skips clearing
BLK on that path. The normal SDL startup leaves these cells intact.

## Compare the kernels

`make test-static` compares the verified resident images up to the start
of SF1's 'SVBUF variable. This is a bounded comparison, not a claim that
the vendor kernel ends there. The 83 differences in 0100–2b82 include
67 before 0a78. The entry sequence and dispatch at 0100–012c match.
The following table explains all 16 differing bytes in 0a78–2b82.

| Location | SF1 | SF2 | Differing bytes |
| --- | --- | --- | ---: |
| REGISTERS at 16b4 | Interrupt scratch area | Different initial contents | 11 |
| First call in QUIT at 2420 | BYE at 8fd9 | BYE at 9041 | 2 |
| BEEPMS at 25fe | 150 | 250 | 1 |
| BEEPTONE at 260d | 1331 | 500 | 2 |

Earlier differences include 'SETUP+ (b46f vs b28b), BOOT-HOOK (d489 vs
d5cc) and the initial dictionary pointer (d4a7 vs d5f0). The sample
includes identical loop, stack, search, compiler and dispatch routines.
Use per-game bindings for entry points, data and overlays. These results
do not establish common calling conventions everywhere else.

## Where the upstream interpreter diverged

The basic two-level lookup in Step matches the shipped NEXT. The
following discrepancies reproduced against SF1 x86 before the fixes
and are covered by [regression tests](../../tests/resume_paths.py).

| Word | Failure | Guest behavior now used |
| --- | --- | --- |
| (/LOOP) at 1593 | Signed comparison ended a loop at index 2 with limit 8000 | JAE compares unsigned 16-bit cells after wrapping the addition. (LOOP) and (+LOOP) use signed comparisons. |
| DIGIT at 14bd | Rejected A in base 16 and accepted 2 in base 2 | Apply the original character conversion, compare against DL and preserve AH on success. |
| Deferred execution at 17b7 | Looking up an unnamed target in the generated name table terminated execution | Follow the live user vector. The console still mirrors selected resident targets. |
| (FIND) at 1818 | A new immediate DUP returned the old address 0e43 and flags 83 | Walk the supplied vocabulary. Return the new address d802 and flags c3, and skip the entry when its hidden bit is set. |

The patched extraction prompt explicitly enables the static aliases that
its scripts use. Keep the resulting behavior separate from DOS fidelity
tests. The test cases exercise specific inputs and do not establish that
any of these mismatches was responsible for a particular gameplay crash.

## What the original source explains

[Tim Lee's archived correspondence](https://www.oocities.org/timessquare/maze/4979/lee.html)
describes the design files and DISYS source. His 1987
[Forth Dimensions interview](https://www.forth.org/fd/FD-V09N2.pdf#page=29)
also discusses how the team divided development and used overlays.
See the [source recovery audit](../research/source-recovery.md) for searchable scans,
checked aliases, the AT handler and differences between releases and listings.

The repo contains two useful archives.

* [SFFiles.zip](../../webarchive/SFFiles.zip) contains `disys.txt`, design
  notes, record layouts and game flow. The kernel load block assumes an
  existing THOUGHTT.COM. Lines 67–70 describe 2^N and BIT, 1165–1167
  describe +BIT, 1731–1734 describe CDEPTH, and 3622 onward describe
  WLD>SCR. They agree with the operations at 4910, 4927, 4af3, 75d7 and
  9970. CDEPTH divides by a byte and pushes all of AX, so a nonzero
  remainder survives in AH even though the comment describes a count.
* [www.sonic.net.zip](../../webarchive/www.sonic.net.zip) contains
  `www.sonic.net/~sage/sf/src/`. Read `readme.txt` first. Lee warns that
  recovered development disks can differ from the release. Under
  `Disk-DEHEAD.BLK/`, BLDT.BAT names BLD0 and SMALL4TH. BLDBLD.BAT
  uses THOUGHTT to load DISYS.SCR and generate KERNEL.COM. The source
  also references THOUGHTT.BLK. The archive includes a description of
  debug build 186 in SF1DEBUG.TXT, which is distinct from the shipped
  EGA build. A reference to a tool or disk is not a copy of it.

In the latter directory, read the CMP files as 64-byte lines, 16 per
block. GAME-OV.CMP lines 1185–1196 install the game boot hook and show
the timestamp sequence, including a note on QUIT. SBOOT.CMP lines
129–142 show a different initialization route that checks the timestamp
and chooses LOADGAME or FIGET. The shipped SF1 routine at d489 follows
the GAME-OV sequence with an additional LDFONTS call. The earlier
DISYS kernel assigns STARTER to the hook. These are different build
stages and revisions. Use the actual shipped code for resume decisions.

## Dictionary pointers in saves

The overlay system in `disys.txt` lines 2413–2469 and 2496–2497 explains
why a disk overlay can carry mutable dictionary state. For overlay base
O and V = word at O+8, load copies eight bytes from O+10 to V+4 and
sets CONTEXT and CURRENT to V−2. SAVE-OVERLAY copies the four live link
heads back to O+10 before MEM>DSK. These offsets are decimal.

The PORTMENU test runs SF1 at 8374–839b and 83aa–83cb between the disk
operations. It clears the live heads, verifies load, swaps two heads in
RAM and verifies the exact header bytes produced by save. Both engines
agree. This proves the copy mechanism, not that ordinary play reordered
the heads. None of the 96 changed bytes in the
[replay inventory](sf1-overlay-writes.csv) were header bytes. An
unchanged write can still preserve state needed by a different session.

## Remaining provenance gaps

I could not verify a standalone FORTHOUGHT 2.52 distribution, vendor
manual, complete compiler source, or an unrelated product shipping this
specific runtime. Searches included Forth publications, software archive
catalogs, public code repositories and the local development files.
THOUGHTT.COM, THOUGHTT.BLK, SMALL4TH and build 186 are specific leads.
The archived code establishes that Binary Systems extended a Forth base.
It does not establish which individual primitives originated at Fantasia.

See also the [independent VM and disk research](../research/starflight-external-research.md)
for the divide exception, double-cell order and references outside IROOT.
