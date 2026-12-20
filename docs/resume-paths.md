# What happens on the first step after a load?

Both reference builds save an execution continuation. A menu load can
return inside a key poll. Starting a new encounter or repeating task setup
would change the result. The [implementation plan](implementation-plan.md)
uses this distinction to choose tests.

## Evidence and reproduction

Run from the repository root with both loose trios. The static target
rebuilds the two region reports, two write path reports, state lifetime
table and [task map](task-callbacks.csv) and compares them with this tree.
The source target also needs the local archives. The other tests require
Unicorn and the last command needs the five local DOS captures.

```sh
make test-static
make test-sources
make test-resume
python3 -B tests/resume_paths.py --captures build/save-audit
```

The [checker](../tests/resume_paths.py) uses the pre-C index and verifies
operands in the hashed binaries. The [guest harness](../tests/guest_word.c)
executes the original x86 words in isolation, stopping at LODSW before
the next threaded instruction. Synthetic patterned stacks test all 1,000
parameter bytes and 220 return bytes, including inactive storage, plus
the two pointer words. The optional fixtures supply only the 222-byte
return record to RETJMP. We check the resulting SI and BP and compare
the subsequent saved return addresses through WALKIES. These checks
do not execute the intervening Forth code or the complete loader.

## The first instruction and the later returns

In both programs OPERATOR at 0x078c gives SP0 = f6f4 and R0 = f7d0.
Given record start A[r] and saved BP = b, the first SI is a little-endian
word at `r + 2 + (b + 4) - (R0 - 220)`. RETJMP leaves BP at b + 6.
All file offsets below are decimal. Guest values are hexadecimal.

| DOS capture | r | First SI source | SI | New BP | Next saved address |
| --- | ---: | ---: | --- | --- | --- |
| SF1 move, again, next | 131072 | 131264 | 4a56 | f7b4 | f4f6 |
| SF2 Save & Quit | 178176 | 178364 | f360 | f7b0 | f378 |
| SF2 Save & Resume | 178176 | 178366 | f360 | f7b2 | 4b42 |

SF1 resumes at CASE's EXIT, then GAMEOPTIONS checks RESUME. SF2 resumes
in WF358 where WDD2E guards the save call. Quit has an extra WF370
return before CASE's EXIT. The load flag lets the guest skip the save
and quit actions on the way out. Both stacks lead through MODULE's
overlay restoration to 'KEY, XYSCAN and the middle of PORTMENU-OV
WALKIES (f4ea or f522). The normal entry that initializes the starport
deadline is earlier. See [which fields survive](start-and-resume.md).

## First key and simulation

The [22 direct DOTASKS sites](task-callbacks.csv) fall into five caller
groups per game. Each has six distinct triples of init, key and cleanup
callbacks. SHIPBUTTONS selectors 1, 2, 3, 4, 6 and 7 share a triple.
Selector 0 changes cleanup. Test shared dispatch once plus the alternate
cleanup, retaining a separate action check for every selector. The other
four are flight maneuvering, TV, TV-MOVE and WAR. Starport WALKIES has
its own loop. Dynamic calls and nested menus can add paths.

1. With Escape permitted, 'KEY drops Escape and places zero on the
   parameter stack before dispatching ESC-PFA. Returning to a951 or
   a423 continues the key checks. LKEY is separate and can contain
   the menu selection. 'KEY saves the prior KEYTIME to LKEYTIM and
   samples TIME into KEYTIME.
2. In [SF1 DOTASKS](../starflt1-out/starflt.c#L25518) and
   [SF2 DOTASKS](../starflt2-out/starflt.c#L26146), the key path calls
   the installed handler and samples KEYTIME again. The idle path
   clears SKEY and LKEY without refreshing KEYTIME. WAR's handlers
   test LKEY against Return (13). Zero on the stack alone cannot
   establish the exit decision.
3. The loop calls PARALLE if TIME minus KEYTIME is **strictly greater**
   than 1,000 ms in SF1 or 500 ms in SF2, or if the force flag is set.
   This precedes the loop continuation check and cleanup. WAR setup
   enables forced work and time passage. If those values survive, a
   simulation step can run immediately, even on the last iteration.
4. PARALLE first checks TIME-PASSING. When enabled it calls the hour,
   crew, vehicle and external event routines in order. The strict
   absolute elapsed time test against REAL-MS gates the hour update.
   A missed hour threshold does not suppress all the later callbacks.
   WAR installs an external handler that calls 'CEX and then COMBAT.
5. SF2 HYPERMSG-OV eb8e sets KEYTIME and ATIME to a sampled time
   plus 1,000 and 4,000 ms respectively. COMBAT-OV f006 tests TIME
   strictly greater than ATIME. Some work precedes that test. Treat
   this as a specific path, not a universal four-second grace period.

No checked path forces every saved encounter to end. A live combat
fixture still needs to distinguish restoration, input, simulation and
cleanup. Record the first change to the combat flag and its writer at
each stage before drawing conclusions from the displayed screen.

## The clock has memory

Both original TIME routines at 2a9a latch PIT channel 0 and add a
bounded increment to the existing high and low words at 0188 and 018a.
They update the remaining amount at 0193. With an initial ffff:fff0,
the following cases passed in each build. Inputs are synthetic and
exercise the arithmetic independently of BIOS interrupt delivery.

| PIT hex | Initial 0193 decimal | Result high and low | Remaining decimal |
| --- | ---: | --- | ---: |
| 8000 | 0 | ffff:fff0 | 0 |
| 8000 | 7 | ffff:fff7 | 0 |
| 8000 | 55 | 0000:0010 | 23 |
| fc00 | 55 | ffff:fff1 | 54 |

[SF1 SDL TIME](../src/emul/call.c#L1705) replaces both words with host
milliseconds and clears 0193. The next read therefore loses a guest
clock restoration. Use these cases as reference vectors for the future
clock adapter. Full calibration still requires interrupt cadence, CPU
work between samples and [audio timing measurements](timing.md).
