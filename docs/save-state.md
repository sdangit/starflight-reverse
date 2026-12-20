# Save state across SDL and Apple apps

See the [implementation plan](implementation-plan.md) and [original timer and resume checks](resume-paths.md).

**Proposal for review.** Preserve the game's own completed save as the
long-lived record. Add a separate engine snapshot for instant resume.
Aim for direct exchange between SDL, macOS, iOS and iPadOS. A tested
converter is also acceptable. For debugging, allow a separate path that
recreates just the conditions needed to answer a specific question.

**Compatibility is an open engineering risk.** The [DOS byte audit](save-compatibility.md)
found saved execution stacks outside the guest checksum, writes into
overlays and different flag behavior between the two games. The DOS tests
establish a starting point for comparison. One [SF2 starport round trip](save-compatibility.md#sf2-sdl-cross-check) has passed.

## Why a working copy matters

The original media combine code, assets and state. Starflight 1's supplied
`HDNOTESB.TXT` in the GOG PLAY directory explains that the current disk
files alone can be incomplete during play. The game's [save routine](../starflt1-out/overlays/GAME-OV.c#L2541)
sets markers, serializes state, flushes buffers and unmounts volumes.
[Loading](../starflt1-out/overlays/GAME-OV.c#L2516) checks the save flag,
reads data and calls [WED92](../starflt1-out/overlays/GAME-OV.c#L2415),
which clears save markers. **Loading a slot can itself change its bytes.**

The SF1 SDL interpreter [writes into RAM](../src/emul/call.c#L165). It currently
discards those changes at exit. A headless test with disposable reference
files and injected SDL keys reached the starport in EGA mode. Escape
triggered GAMEOPS → PRESERVEDISPLAY → SCR>CG → E>CGA. The [unimplemented
conversion](../src/emul/call.c#L2571) exits before the menu appears.
Selecting EGA does not avoid this conversion. DOS can reload its own saves.
SF1 has no demonstrated completed SDL save or DOS ↔ SDL round trip.

Other work includes checking the [stack save and restore operations](../starflt1-out/overlays/GAME-OV.c#L1999)
PRMSAV, PRMLOD, RETSAV and RETJMP, which lack matching handlers in the
SF1 interpreter. Both SDL paths now check transfer bounds and provide
[write traces](write-inventory.md). Validate host input sizes and error
handling independently before adding persistent storage.

## Four distinct kinds of state

| Object | Contents | When it changes |
| --- | --- | --- |
| Clean installation | Verified executable, pristine A and B, required assets, build identity | Only when importing a new baseline. Never mount writable |
| Live session | Private RAM copies of both disks plus VM memory and device state | Every guest write, including writes during load |
| Completed save | Immutable generation of a slot with the matching disk pair and metadata | Only after a verified in-game save completes |
| Quick resume | Versioned snapshot of a running VM and its live disks | At a safe point, periodically or on explicit request |

**New Game** clones the clean installation into a fresh session. Leave existing
slots intact. **Load Save** clones one completed generation. **Resume** restores
a compatible snapshot. **Quit without saving** discards that session's live
changes and invalidates its automatic resume pointer. **Restore Backup**
creates a new generation from the chosen older one. Never play directly
against the only backup.

Do not manufacture a fresh game by clearing known mutable ranges. INSTANCE
contains a populated universe. SAVE begins as spaces in our references.
Other state includes directory metadata, flags and checksums. Restoring
the complete known-clean pair is simpler and preserves unknown bytes.
A user's already-played installation may be an import candidate without
being a suitable restart template.

## Choosing a format

| Option | Benefit | Tradeoff |
| --- | --- | --- |
| Write through to the user's installation | Existing filenames | Mutates the baseline and can leave an incomplete session after a crash |
| Keep full A/B images in each completed slot | Preserves unknown bytes, easy comparison and potential DOS export | Contains game data and requires matching build and a functioning guest save path |
| Store changed blocks relative to a baseline | Smaller transfers, can reconstruct the exact pair | Requires the exact baseline and a tested reconstruction tool |
| Serialize selected gameplay fields | Convenient for editing or a new engine | Requires understanding hidden state, references, checksums and version differences |
| Serialize the VM | Immediate resume during an encounter or countdown | Tied to engine-state compatibility and cannot generally be converted straight to a DOS save |

**Start with full images.** For both reference builds the pair is 256,000 +
362,496 = 618,496 bytes (604 KiB). Ten slots with three generations each
cost about 17.7 MiB before metadata. Keep the original executable once per
build and record its hash. Both executables stayed unchanged in the tested
DOS sessions. If required, extend the build profile's file set before
claiming compatibility. Avoid storing user-supplied game data in Git.

An archive can preserve every input byte. Generating the next compatible
save requires correct guest stack frames, memory layout, overlay writes
and completion handling. Prove that both readers can load, continue and
save the result before offering interchange.

### Suggested exchange representation

A slot can be a directory locally and a single archive for transfer.
A platform may use a different internal database or container if it can
export and reimport the same validated data.

```text
slot-id/
    current
    generations/
        generation-id/
            manifest.json
            STARA.COM
            STARB.COM
            preview.png    (optional)
```

The manifest records format version, game, baseline fingerprint, slot and
generation IDs, parent generation, save kind, payload names, lengths and
SHA-256 hashes. Display name, date, thumbnail and producer version are
metadata. Record the timing profile for diagnosis. Use the original build's
identity independently of its modified save hashes. Compare the [Starflight 1](starflight1-versions.md)
and [Starflight 2](starflight2-versions.md) inventories before selecting a
profile. Equal sizes alone do not imply a match.

- **Starflight 1** — preserve the completed STARA.COM and STARB.COM together.
  Test with the matching STARFLT.COM in a disposable DOS installation.
- **Starflight 2** — support the game's [LASTSAVE operation](../starflt2-out/overlays/MODGAME.c#L3215).
  The supplied TDC `SF2.BAT` copies LASTSAVE.SVA/SVB to STAR2A.COM and
  STAR2B.COM, and uses GAME.1SV/GAME.B1 through GAME.9SV/GAME.B9 for
  slots. GMODE.BAT captures ORIGINAL.A/B for restart. Preserve LASTSAVE
  after both copies complete. The working files can diverge after resume.
  The SF2 SDL runner keeps both pairs in RAM until exit.

### Conversion and validation

Keep an offline converter optional. Its first operations should be inspect,
verify, import and export. A converter can rename a verified pair, repackage
a container or reconstruct blocks from an identified baseline. It should
report the required source build, refuse ambiguous or incomplete pairs,
and write to a new location. Validate member names, sizes, hashes and
versions before exposing data to the VM. A hash detects corruption and
does not prove the guest finished saving.

Converting a live snapshot to DOS format is a different task. Resume it
in a compatible engine, then let the original game save at an allowed point.
Do not promise arbitrary mid-combat exports or conversion between different
game revisions. Keep incompatible imports intact for future investigation.

### Recreating a test scenario

We can compare a native port with DOS or reference SDL before full save
interchange works. Start with the question and choose the least demanding
form of reproduction that can answer it.

| Goal | What must match | How to check |
| --- | --- | --- |
| Lossless archive transfer | Every byte of both payloads | Compare lengths and hashes after extraction |
| Playable save interchange | The game's saved progress and normal continuation | Load, continue, save again and return to the source engine |
| Exact mid-action resume | Execution point, pending events, timers, RNG and device state | Compare against an uninterrupted replay in a compatible engine |
| Scenario comparison | Preconditions that could affect the behavior under test | Verify them on the target, repeat the action and compare the outcome |

**Proposed developer workflow.** Export a small description from the native
session. Record the question, source and target builds, required values,
known differences, unknowns, timing profile, actions and expected observations.
Keep the original save intact. A scenario may produce a setup script, a
disposable test save or instructions for reaching the starting point.

1. Start from a clean target session or a clone of a known working target
   save near the desired event. Prefer ordinary gameplay inputs. Where a
   tested adapter exists, set related fields together and let the target
   rebuild derived state. Keep the target's own stacks and control flow.
2. Verify the required values **after** loading and immediately before the
   action. Record what was copied, recreated, reset or left unknown. If a
   required condition cannot be established, mark the comparison inconclusive.
3. Replay from a named event and compare the relevant outputs. Keep test
   artifacts separate from player slots. A successful scenario comparison
   establishes only the behavior exercised by that test.

| Question | Required starting conditions | Differences the test can tolerate |
| --- | --- | --- |
| Can the ship accept another unit of cargo? | Item and quantity, existing loads, usable capacity, same pickup action | Prior panel selection if both runs enter the same pickup flow |
| Does a system entry trigger an event? | Approach from outside the boundary, matching destination, date and relevant encounter flags | Prior travel route if it has no effect on those flags |
| Does terrain at a location permit movement? | Same planet, surface coordinates, direction, vehicle and relevant terrain or weather | Creature positions if they cannot affect the attempted move |
| Does an alien end a fresh conversation after silence? | Same race, disposition, dialogue branch, speaker, prompt and prior exchanges that affect the timer | Previous UI state and elapsed time before the new hail |

For the alien test, recreate the encounter **before hailing**. Initiate
contact in each engine and withhold input at the same prompt. Compare
which response or termination occurs and when. Measure from timer arming
where observable and separately from the visible prompt. If only the prompt
is observable, report that interval. The [communication logic](timing.md#communication)
also depends on conversation state and repeat conditions.

This can test a fresh timeout. It cannot establish whether saving with
three seconds remaining and reloading preserves those three seconds.
That requires a mid-conversation checkpoint and an uninterrupted control
run. Similarly, placing a ship inside a system skips the entry event.
Move the starting point earlier whenever setup would skip the suspected bug.

## Commit and recovery

1. Run the game against private copies. Treat every write and flush as a
   session change. A quit, an arbitrary flush, a set flag or a screen
   message alone is insufficient evidence of save completion.
2. Trace the success and failure paths for each build. After the final
   successful guest write, freeze the matching pair at the same VM boundary
   before play resumes. Keep a candidate separate from committed slots.
3. Write a new generation in the destination store, verify lengths and
   hashes, flush it using platform durability primitives, then atomically
   publish the small current-generation pointer. Never replace A and B
   independently. Report host save success only after publication succeeds.
4. On interruption, ignore incomplete candidates and recover the newest
   verified committed generation. Preserve at least one older good copy.
   If storage is full, retain the candidate in memory for retry when possible.
   A failed save must not silently replace the previous one.

## Quick resume and frontend responsibilities

Use one versioned engine snapshot schema if feasible. Encode fixed-width
values, byte order and section lengths explicitly. Include memory, registers,
stacks, overlays, disk transfer state, both live images, device state, RNG,
pending input, virtual clock, scheduler deadlines, music position and display
pages. Capture between VM operations with consistent audio and disk state.
Exclude host pointers, file handles, Metal textures and audio device objects.
See the [timing proposal](timing.md) for clock rebasing.

A snapshot references the originating build and slot generation. Never let
an older snapshot silently overwrite a later save. Offer it as a separate
branch. On incompatibility, retain the snapshot and offer the last completed
save. A snapshot-only milestone is useful while guest saving is incomplete,
but it must be labeled as quick resume.

| Frontend | Role |
| --- | --- |
| SDL | Reference harness with selectable save root, scripted replay, disk traces and export |
| macOS | App-private Application Support storage, slot browser and explicit import/export |
| iOS and iPadOS | Same engine contract, app-private storage and Files import/export. Checkpoint during play so a last-second suspend write is unnecessary |
| Future platforms | Supply storage, lifecycle and sharing adapters. Keep paths and framework objects out of the format |

Start with explicit file transfer. Cross-device synchronization and conflict
resolution are separate work. If two devices continue from a common parent,
keep both histories instead of silently selecting the newest wall-clock date.

## Validation and implementation order

Start disk-write discovery with the [static analysis plan](disk-write-analysis.md).
Reuse the existing DOS and SDL captures to check its predictions. Let the
unresolved paths determine which new scenarios to record. The following
checks address save behavior and recovery across implementations.

1. **Establish the DOS reference.** On a disposable installation, save, load,
   continue and save again. Hash all files at each step, including the
   executable. Record build, game state and every changed range.
2. **Make SDL a reference reader and writer.** Repair the Escape path,
   stack operations and I/O handling. Trace write order and completion.
   Confirm a new process can load the result twice without changing the
   stored generation. Verify DOS → SDL → DOS and SDL → DOS → SDL before
   advertising interoperability.
3. **Use the same fixture across frontends.** Load an SDL save on Mac,
   continue on iPad and iPhone, then return it to SDL. Allow a converter
   at any boundary. With identical builds and scripted input compare crew,
   cargo, position, stardate, flags, RNG-dependent behavior and subsequent
   actions. A pure repackage must preserve payload hashes. A fresh in-game
   save may legitimately change timestamps and checksums. Investigate
   differences before excluding them from tests.
4. **Test failure modes.** Interrupt publication between files and before
   pointer replacement. Test missing or mixed pairs, wrong builds, full
   storage, damaged snapshots, restart after death and quit without saving.
   Recheck reference hashes after every run.
5. **Verify timed resume independently.** Suspend during launch, a speaker
   sweep and an alien response window. Restore on a different frontend.
   Compare the next input decision, remaining virtual time, speaker events
   and state progression against an uninterrupted SDL replay. SDL and the
   Apple apps may share a bug, so keep DOS as an independent comparison.
