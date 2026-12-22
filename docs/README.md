# Starflight documentation

Start with the [macOS build and play guide](../README.md#building-and-running-on-macos).
The fork maintains two SDL reference programs. Native Apple development is a separate milestone.

## Playing and testing

| Task | Guide |
| --- | --- |
| Run a staged build | [SDL release guide](sdl-release.md) |
| Identify compatible files | [SF1 editions](starflight1-versions.md) · [SF2 editions](starflight2-versions.md) · [starting images](start-and-resume.md) |
| Keep or recover progress | [Versioned slots](save-state.md#sdl-version-1) · [export to DOS](../README.md#export-a-save-to-dos) · [compatibility evidence](save-compatibility.md) |
| Reproduce a problem | [Recording and replay](replay.md) · [field tests and video checks](sdl-field-tests.md) |
| Check story outcomes | [SF1 endgame](sf1-endgame.md) · [SF2 Gorzek](sf2-gorzek.md) |

## Port development

- [Implementation milestones and test coverage](implementation-plan.md)
- [Native macOS, iPadOS and iOS options](apple-port.md)
- [Original assets and remaster overrides](remaster.md)
- [Timing, input, audio and DOSBox calibration](timing.md)

## Reverse engineering

- [FORTHOUGHT runtime](forthought.md) and [SF1 opcode coverage](sf1-opcodes.md)
- [Disk write strategy](disk-write-analysis.md), [static findings](disk-write-findings.md) and [write inventory](write-inventory.md)
- [Save and resume control flow](resume-paths.md)
- [Recovered source map](source-recovery.md), [external research](starflight-external-research.md) and [workbook audit](workbook-audit.md)

The CSV tables and SHA-256 manifests live beside their analyses. Tests and
the DOS exporter use these paths directly. Keep private media, workbooks,
recordings and save databases outside the tracked documentation.
