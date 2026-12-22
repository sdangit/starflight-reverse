# Starflight documentation

Start with [From disassembly to two playable Starflight references](fork-history.md).
It traces the fork from upstream's SF1 interpreter through the handler
audit, writable Forth constants, disk and timing discoveries, and both
manual endgame runs. For setup, see the [macOS build guide](../README.md#building-and-running-on-macos).

## SDL builds and playtesting

- [Release setup and controls](sdl/sdl-release.md)
- [Recording, playback and regression routes](sdl/replay.md)
- [DOSBox comparisons, manual playthroughs and display checks](sdl/sdl-field-tests.md)
- [SF1 victory route](sdl/sf1-endgame.md) and [SF2 Gorzek communication](sdl/sf2-gorzek.md)

## Game files and editions

- [SF1 comparisons](media/starflight1-versions.md) and [hashes](media/starflight1.sha256)
- [SF2 comparisons](media/starflight2-versions.md) and [hashes](media/starflight2.sha256)
- [Starting records, initialization and what survives a reload](media/start-and-resume.md)

## Saves and disk writes

- [Versioned slots and recovery](saves/save-state.md) · [Export to DOS](../README.md#export-a-save-to-dos)
- [Byte compatibility and round trips](saves/save-compatibility.md) · [Resume control flow](saves/resume-paths.md)
- [Static analysis approach](saves/disk-write-analysis.md) · [Findings](saves/disk-write-findings.md) · [Write inventory](saves/write-inventory.md)

## Runtime behavior

- [FORTHOUGHT, compiler tests and interpreter corrections](runtime/forthought.md)
- [SF1 dispatch coverage, missing handlers and overlay writes](runtime/sf1-opcodes.md)
- [Timing, input, audio and DOSBox calibration](runtime/timing.md)

## Historical research

- [Recovered developer sources, scans and symbol mapping](research/source-recovery.md)
- [Independent reverse engineering and emulator investigations](research/starflight-external-research.md)
- [Workbook comparisons against the original game files](research/workbook-audit.md)

## Native ports and remaster plans

- [Implementation milestones and acceptance tests](ports/implementation-plan.md)
- [macOS, iPadOS and iOS architecture options](ports/apple-port.md)
- [Original assets, replacement packs and extensions](ports/remaster.md)

CSV tables and SHA-256 manifests live beside their analyses. Tests and the
DOS exporter use these paths. Keep private game files, workbooks, recordings
and save databases outside tracked documentation.
