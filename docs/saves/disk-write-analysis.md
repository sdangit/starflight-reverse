# Static analysis plan for disk writes

**Decision for SF1 and SF2.** Start with the original binaries. Follow
every operation that can change a file back to its callers, and determine
which bytes each caller can affect. Spend the first engineering effort on
the shared routines that resolve the most callers. Use runtime tests to
answer specific remaining questions and check the analysis independently.

The [current inventory](write-inventory.md) accounts for every physical
byte. Its generated C scans identify leads. The [first static pass](disk-write-findings.md) implements part of
this plan. We do not yet have an exhaustive list of mutable fields.

## First deliverable

Produce a per-build list of file write operations and unresolved paths.
Start with the SF1 reference trio and repeat the same analysis against SF2
before expanding to other revisions. Use the existing DOS and SDL captures
as checks. Defer new gameplay automation and collecting historical saves
until the report identifies a question they can answer.

Write one machine-readable record per path with the build hashes, overlay,
original instruction or Forth word address, caller chain, triggering
condition, destination file, affected byte range and evidence for the
range. Generate the inventory and targeted test list from these records.
Compare successive reports to retire redundant discovery tests and flag
widened bounds for review.

Record three separate facts for each path.

- **Logical store.** Which values can change in memory, including temporary
  changes that might be reversed before a flush?
- **Disk transfer.** Which bytes can the game write, including unchanged
  neighbors in a 1 KiB block?
- **Persistent difference.** Which changes can survive at a specific
  boundary such as successful save, load, quit, or interrupted play?

For example, [SF2 COMMSPEC-OV](../../starflt2-out/overlays/COMMSPEC-OV.c#L1275)
sets byte 196097 of B to 6. The corresponding block spans
`[195584,196608)`. A trace of that block alone cannot tell us which
field the game intended to update. The analyzer should recover the
record, field offset, value and flush, then follow the variable-length
ARTIFACT copy in the same routine. Any unknown copy length must remain
visible in the report.

## Analysis order

1. **Fix the scope.** Identify the exact executable, A/B images and
   external modules by hash. Distinguish ordinary play, save/load, error
   recovery and restart from editor, development and installer paths.
   Include startup, callbacks and interrupt handlers. Track external
   batch-file copies and SF2 LASTSAVE destinations separately. Document
   any excluded entry points and why they cannot run in the chosen scope.
2. **Recover the program before C generation.** Extend the existing
   [disassembler](../../src/disasOV/disasOV.c) to export the dictionary,
   decoded Forth and x86 instructions, control flow and stack effects
   before each overlay is replaced. Use build, overlay ID and guest
   address together. Reuse the [parser](../../src/disasOV/parser.h) and
   [stack analysis](../../src/disasOV/stack.c), retaining unresolved regions.
   Verify critical operations against the bytes. The [reversed shift in
   ARRAYSPACE](save-compatibility.md#byte-map-and-independently-computed-checksums)
   illustrates why generated C alone is insufficient.
3. **Find all routes to disk.** Enumerate DOS and BIOS services, including
   computed interrupt numbers, FCB and handle writes, file creation,
   truncation, deletion, renaming and direct disk access. Include native
   routines in loaded modules. Work backward from each service to identify
   the selected file, transfer address, length, record number and callers.
   Compare with forward reachability from the entry points. Keep unexplained
   calls and undecoded executable ranges in the results.
4. **Model common operations once.** Summarize block selection, dirty
   flags, eviction, flushing, INSTANCE caching, overlay switching, record
   indexing and stack serialization. Work forward from stores into these
   paths. Track which disk and block a buffer represents when modified and
   when flushed. Resolve MODULE, EXECUTE, deferred words, tables and rules
   across overlays. Reuse a routine's summary only when the calling
   context satisfies its assumptions.
5. **Narrow destinations.** Propagate constants, sets of possible values
   and ranges through both Forth stacks, registers and memory. Preserve
   16-bit wrap, segment arithmetic, aliases, variable record lengths and
   block padding. Follow loops and recursive calls until the bounds
   stabilize. If a target remains unknown, include every destination it
   can still reach, up to the whole file set if necessary. Prioritize the
   unresolved cases that widen the most ranges or affect save completion.
6. **Check the predictions.** Compare against the existing
   [region maps and write traces](write-inventory.md#measured-writes)
   and [DOS save observations](save-compatibility.md). Investigate every
   observed transfer outside the predicted transfer set and every changed
   byte outside the predicted store set. Correct the model and rerun it
   across both builds. Keep a regression case for each discrepancy.

## Evidence and stopping criteria

Keep static bounds and runtime observations in separate columns. A field
can have a bounded static destination and still lack a runtime example.
An observed identical rewrite provides transfer evidence only.

| Static result | Required evidence |
| --- | --- |
| Exact destination | File and byte interval derived for a stated path and condition |
| Bounded candidate | All possible targets fit within a documented set or interval |
| Unresolved | A missing target, unknown length or other gap prevents a useful bound |
| Immutable within scope | All reachable mutation paths exclude the range, including aliases and native code, with no unresolved path that could affect it |

Report the number of unresolved calls and write sites, the union of bytes
they could affect, and uncovered executable regions by build. Count alias
ranges once. Keep the assumptions and evidence behind every exclusion.
A reduction in unresolved byte coverage is more useful than a count of
functions visited. Never infer immutability from lack of observations.

The first pass is ready for targeted testing when every identified write
service has a caller analysis or an explicit unresolved entry, every known
observation is explained or flagged, and each proposed test names its
remaining uncertainty. Continue static work wherever one shared fix could
eliminate multiple tests.

## When to use other methods

| Remaining question | Smallest useful follow-up |
| --- | --- |
| Which of several targets does an indirect call select? | Trace that call and its arguments at the relevant event |
| Does a transient store reach disk before reversal? | Trace the store, dirty flag, eviction and flush for one scenario |
| Does a port reproduce an original behavior? | Replay a [matched scenario](save-state.md#recreating-a-test-scenario) in DOS and SDL and compare the relevant outputs |
| Is a rare late-game branch reachable? | Seek a matching historical save or use a checkpoint immediately before the branch |
| Do many unresolved paths share a complicated trigger? | Automate only those branches and measure new targets or bounds discovered |

Use existing traces first. Add DOS-side instrumentation when the SDL model
itself is in doubt. A historical save can falsify a proposed exclusion
after build and provenance checks. It cannot prove which routine wrote
a byte. A single observed target cannot exclude other static candidates.

## Persistence remains independent

Keep immutable originals and private, full working images throughout.
Capture all guest writes, including writes outside predicted regions.
Flag unexpected writes for analysis and surface unsupported operations.
Never suppress a write because the map did not predict it. Preserve the
complete successful generation as described in the [save design](save-state.md).
If storage later warrants deltas, derive them from the complete images and
verify byte-identical reconstruction against the exact baseline.

Static analysis can reduce discovery work. Independent save/reload,
interruption, timing and interoperability checks still test the behavior
of the implementation.
