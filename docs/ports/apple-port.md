# Native Apple port proposal

See the [implementation plan](implementation-plan.md) and [original timer and resume checks](../saves/resume-paths.md).

**Status — under review.** The current deliverable is two SDL executables on macOS.
This document proposes a direction for macOS, iPadOS and iOS. No architecture
or release schedule has been approved.

## Recommendation

Keep the C Forth interpreter, give it a platform-independent interface, and
build an Apple frontend in Swift. Keep SDL available for comparisons. First
establish [timing and behavior references](../runtime/timing.md) against DOSBox. A Metal
window can display a frame accurately while the game inside it runs too fast.

The first deliverable should be a repeatable comparison of startup calibration,
launch, motion, audio and a communication deadline. Use the results to decide
how much of the original execution timing the interpreter needs to model.

## What works today

- The [Makefile](../../Makefile) groups SDL builds and tools by game under `dist/`. The two
  disassemblers produce C-style analysis files. The SF1 path uses
  [Step and Call](../../src/emul/call.c#L2868) to interpret the supplied game
  data. It does not link the generated game C.
- Both reference builds reached their endgames on Apple Silicon. Players
  resumed exported saves in DOS and triggered both endings there. The
  [field tests](../sdl/sdl-field-tests.md) distinguish manual coverage from
  automated checks and document timing and display limitations.
- [Disk writes](../../src/emul/call.c#L232) update private RAM.
  [Completed saves](../saves/save-state.md#sdl-version-1) persist in versioned slots.
  [Global CPU state](../../src/cpu/cpu.h), hardcoded paths and
  startup error paths that terminate the process prevent clean embedding in an app.
- Both games have [one-millisecond schedulers](implementation-plan.md#first-portable-execution-step)
  and share a [48 kHz mixer](../../src/emul/guest_audio.h). Native hosts
  still need to supply input, pacing and audio buffering.
- Starflight 2 now has an [SDL runner](../../src/emul/sf2.c). It executes
  the original Forth program and R2.OVL with Unicorn, using a small DOS
  file layer and guest timer interrupts. This validates a second reference
  approach on macOS. A shared Apple core remains a separate decision.
  Its addresses, native operations, overlays, display modes and external
  assets require separate validation. See the [first](../media/starflight1-versions.md)
  and [second](../media/starflight2-versions.md) game inventories.

## Options

| Approach | What it buys | Principal cost or risk |
| --- | --- | --- |
| Bundle SDL in a Mac .app | Fastest route to a launchable test build | Packaging leaves timing, saves and mobile lifecycle unresolved |
| Keep SDL as the shipping frontend | Shared desktop and mobile implementation | Native menus, touch interaction and app lifecycle still need work |
| C core plus Apple frontend | One game implementation and platform-native UI, graphics and audio | Requires a clean interface and tests for two frontends |
| Rewrite the interpreter in Swift | Single implementation language for Apple platforms | Revalidating every primitive, memory operation and timing assumption |
| Reconstruct or rewrite game systems | Most freedom to change gameplay and visuals | Largest fidelity and verification burden. Generated C has known translation defects |
| Use a DOS emulator as the runtime | Retains x86 execution and PC peripheral timing | Adds a full PC runtime, packaging and platform constraints. Keep this option open if interpreter timing cannot meet the reference |

## Proposed boundaries

| Component | Responsibility |
| --- | --- |
| C engine instance | Registers, 1 MiB memory, overlays, virtual disks, random state, game clock, pending events and error state |
| Shared video and audio | Original drawing operations, palette, framebuffer, timestamped speaker changes and synthesis |
| Engine interface | Create, load validated resources, run until a virtual deadline, enqueue input, publish frame and audio data, pause, serialize, restore and destroy |
| SDL frontend | Development, diagnostics, scripted input, headless capture and comparison with Apple builds |
| Apple frontend | Application lifecycle, game selection, input adapters, Metal presentation, audio device management, files and settings |

Move reusable code once. Keep upstream analysis tools usable and avoid
maintaining separate copies of the VM. An initial layout could use `engine/`,
`platform/sdl/`, `platform/apple/` and `tests/`. Keep intermediate artifacts
in `build/` and distributable apps in `dist/`. Leave upstream tracking on
`main` and work on `macos`.

### Execution and presentation

Run the VM on one worker that owns mutable game state. Return explicit
statuses for input, waiting, errors and shutdown. No core operation should
exit the application, wait on a window event or perform UI work. Publish
completed frames through a bounded buffer. Let the UI pull the newest ready
frame without advancing the simulation.

Use SwiftUI for the shell with AppKit and UIKit adapters where needed.
[MetalKit's MTKView](https://developer.apple.com/documentation/metalkit/mtkview)
can present a texture using the original palette and intended aspect ratio.
Keep the existing software renderer for the first comparison. Validate
logical coordinates, pixel aspect, hidden pages, XOR and text mode before
adding optional integer scaling, scanlines, CRT effects or enhanced palettes.
Metal cannot supply missing game drawing operations.

Use one shared audio renderer with SDL and
[AVAudioSourceNode](https://developer.apple.com/documentation/avfaudio/avaudiosourcenode).
Feed it timestamped events without allocating, blocking or reading live VM
memory on the audio thread. Reconfigure device conversion on route changes
without changing game tempo. Keep optional filtering and volume separate
from the reference signal.

### Remastered mode

Keep the guest video mode independent of the [presentation switch](remaster.md).
The planned native app should allow a running EGA session to switch between original and high-resolution
artwork without changing drivers, reloading the save or restarting audio.

### Starflight 1 display selection

Use **5. EGA** for the primary reference. All five choices have separate
SDL presentations. Black and white, RGB and composite share packed CGA
memory. Hercules uses a 720 × 348 frame with the playfield centered.
The [display tests](../sdl/sdl-field-tests.md#alternate-display-modes) cover
screen copies, walking and save restoration.

The [game's menu](../../starflt1-out/overlays/GAME-OV.c#L2652) selects code,
[color maps](../../starflt1-out/starflt.c#L21883), [buffer layouts](../../starflt1-out/starflt.c#L25602)
and [display waits](../../starflt1-out/starflt.c#L20622). Its EGA selection sets
MONITOR to 3 and ?EGA to true. Composite uses 3 with ?EGA false. The
[SDL frontend](../../src/emul/graphics.c) presents one software framebuffer
in a resizable 4:3 viewport. For Hercules, SDL samples the 640 × 200
rectangle at (40, 74) within the original 720 × 348 frame. This gives
a 5:12 dot aspect ratio while retaining the full buffer for replay.
The SF1 window starts at 640 × 480. The renderer
fits the image to the drawable in physical pixels on Retina displays.
Use each frame’s width, height and stride when
presenting it in the native app.

For the native app, default to EGA through the game's own initialization
and hide the hardware prompt in normal startup. Keep the original selector
available for development. Offer appearance settings such as monochrome,
scanlines and pixel scaling independently. Label approximations as filters.
Faithful alternate modes require the corresponding guest operations,
palette and memory behavior, timing tests and reference captures. Do not
infer Starflight 2's startup options from this menu.

### Input and lifecycle

Map keyboard, [Game Controller](https://developer.apple.com/documentation/gamecontroller)
and touch to the same timestamped game commands. Start with keyboard controls
and native menus on Mac. Add hardware keyboard and configurable touch controls
on iPad, then test compact layouts, text entry and zoom on iPhone. Test both
short taps and held directions. A command arriving near an alien response
deadline must have the same meaning across devices.

Under the proposed policy, pause on explicit pause and app suspension. Rebase host
time on resume, clear stale held keys, and coordinate audio interruptions.
Keep ordinary in-game menus subject to the game's own rules. Decide separately
whether an unfocused Mac window should pause.

### Data and saves

See the [save-state proposal](../saves/save-state.md) for the SDL validation path,
DOS file pairs, optional conversion and mobile resume behavior.
During development, [recreate test scenarios](../saves/save-state.md#recreating-a-test-scenario)
in DOS or SDL to investigate individual behaviors before full save exchange works.

Import user-supplied game files, identify the build and keep reference bytes
immutable. Use app-private Application Support storage per game, build and
slot. Write changes to a working copy. Commit a consistent set atomically
with a previous-generation backup. Test DOS round trips and interrupted
writes before promising compatibility.

Treat snapshots as a separate, versioned feature. Capture memory, registers,
disk state, pending input, timers, audio phase, RNG and display pages at a
safe point. Store the build fingerprint and timing profile. Never serialize
host pointers or wall-clock deadlines. Test resume locally before adding
optional cloud sync. Plan distribution and permissions for any bundled
content separately.

## Proposed sequence and effort

These are rough planning ranges for one experienced developer. They overlap,
exclude release administration and assume existing code can be reused.
The earlier estimate of a few days for regression tests covers scaffolding
only. Timing calibration needs its own investigation.

| Milestone | Initial estimate | Exit test |
| --- | --- | --- |
| Reference fixtures and timing investigation | Several days to set up, then measure | Replay a countdown, short sound and deadline at multiple CPU settings |
| Isolate the C core and clock | 1–2 weeks for first pass | Headless and SDL runs agree on the same input trace |
| Native Mac shell and Metal | 1–2 weeks | Window resize, Retina, fullscreen and varying refresh leave game state unchanged |
| Apple audio and input | 3–5 days for first integration | Matching pitch, timing and controls on both frontends |
| Virtual disks and snapshots | 1–2 weeks for first pass | Save, relaunch and recover from an interrupted write |
| Starflight 1 compatibility | 2–8+ weeks, high uncertainty | Pass the timing matrix and longer gameplay sessions |
| iPad and iPhone | 2–4+ weeks | Controls, suspension and audio interruption tests on hardware |
| Starflight 2 | 1–4+ months, high uncertainty | Independent startup, game-specific timing and gameplay validation |

Full Xcode is needed for the proposed Apple app and mobile workflow. The
existing command-line build remains useful during review. Revisit the effort
ranges after the first measurements. If one model cannot reproduce both
clock-driven deadlines and CPU-sensitive effects, compare a more detailed
interpreter model with the DOS runtime option before funding a rewrite.
