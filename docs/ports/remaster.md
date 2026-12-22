# Original and remastered presentation

**Ship the first native build in Original mode.** Match the SDL and DOS
references first. Add a live Original / Remastered switch to the same
running session next. Leave both references available independently.
Treat new worlds and story changes as a later feature.

Use external, data-only replacement packs. A 32-bit image can have any
supported texture size without moving a guest byte. Keep the original
graphics, fonts, driver files, sounds and world records installed. The
guest may read, change, save or execute them even when the user sees a
replacement. The SF1 and SF2 [region](../saves/starflight1-regions.csv)
[maps](../saves/starflight2-regions.csv) even classify MUSIC as an overlay.

## Plan for the switch before implementing it

The current [session proposal](implementation-plan.md) needs one addition
from the beginning. Alongside original frames and speaker events, expose
optional, ordered observations of what the game is drawing or playing.
A finished framebuffer loses object identity. A speaker divisor alone
doesn't say which effect produced it.

1. **Game backend.** Always run the original operations, including
   decompression, hidden page writes, XOR, screen reads, palette changes,
   sound waits and random decisions. Observers copy small values at known
   call sites. Never retain a guest pointer across an overlay change.
2. **Build-specific bindings.** Match the verified starting build and
   relevant external resources, active overlay, operation and parameters.
   Translate them to names such as `sf1.starport.walker`. Keep addresses
   and file offsets in the adapter. Identify the build from the pristine
   template, since current A/B hashes change during play. Disable affected
   bindings on unknown code or data variants.
3. **Presentation state.** Fold events into a small, retained scene even
   in Original mode. Include guest timestamp and sequence, page, object
   identity, pose, logical bounds, anchor, clipping, visibility, layer
   order and palette or material state. Publish it with its corresponding
   original frame. Apply every event even when the display skips frames.
   Mirror page swaps, clears, region restore and menu occlusion. Invalidate
   on load or scene transition and rebuild from known state or a redraw.
4. **Native output.** Original presents the unmodified reference frame
   and reference audio. Remastered resolves a validated pack against the
   same state. Metal draws at display resolution using the original
   viewport transform and pixel aspect. Convert input through the inverse
   transform. Simulation and hit areas stay in guest coordinates.
5. **Switch.** Preload off the simulation and audio threads. Swap an
   immutable presentation selection at a completed frame boundary. Keep
   both audio timelines synchronized and crossfade at the corresponding
   sample boundary. Never restart the song, replay input or advance TIME.
   Keep the preference outside game saves. A missing pack must still
   allow the same save to load.

Do not simply cover the final image with a larger sprite. The original
silhouette can remain underneath transparent edges, and a background
replacement can erase labels. Start with complete, bounded layers whose
original background, actor and foreground order can be reconstructed.
Compose from a clean background on every change. If an unknown operation
touches that region, show its complete original composition until a known
redraw. Use the whole original frame when layer boundaries are uncertain.
A menu or fade can temporarily fall back without resetting the user's
preference. Log the first unsupported operation for each scene.

## First pilot — the starport

[Static binding tests](../../tests/asset_bindings.py) check the loose builds
with `make test-static`. Addresses below are hexadecimal in PORTMENU-OV.
The [SDL replays](../sdl/replay.md) verify 13 walker draws per game during
rightward motion. Other paths still need runtime coverage.

| Observation | SF1 | SF2 |
| --- | --- | --- |
| Background | [PORT-PIC](../../starflt1-out/overlays/PORTMENU-OV.c#L1674) draws TPORT-PIC 2c and BPORT-PIC 31 at y=199 and 99 | [WF091 and WF0B7](../../starflt2-out/overlays/PORTMENU-OV.c#L839) load STPORT and transfer 15,853 bytes before .RAW. The [SDL host](../../src/emul/sf2.c#L262) supplies PORT.RAW |
| Walker setup | f1e9, table f0b5 | f308, table f1d4 |
| Frame selection | f2b3 | f37e, index multiplication begins at f382 |
| Idle modification | f18b | f2aa |
| Restore then draw helpers | f293 and f2a1 | f33e and f346 |

Both pristine walker tables have the same 154 bytes. Each holds eleven
14-byte slots for 9 × 12 logical masks. The idle routine XORs the word
at offset 12 in the first slot with 0x8040. Track the **current** variant
when drawing, including after a load. Do not infer phase from elapsed
host time. The table length alone does not establish that every slot is
reachable. Share art across games only through explicit bindings.

SF1 can observe [the BLT arguments](../../src/emul/call.c#L2056) before
the source identity is lost, together with [region restoration](../../src/emul/graphics.c#L744).
SF2 [presents video RAM](../../src/emul/sf2.c#L1049). Its file reads can
identify a resource, but cannot locate all later draws. Instrument the
verified guest dispatch sites with the active overlay and capture
coordinates there. Avoid a callback on every pixel or instruction.

## Pack contract for the pilot

Keep the binding catalog shipped with the engine separate from the pack
made by an artist. One selected pack per game is sufficient initially.
The following illustrative manifest describes one strip, with cells
ordered left to right. It contains no original artwork.

```json
{
  "format": 1,
  "id": "example.starport",
  "version": "1.0.0",
  "game": "sf1",
  "catalog": 1,
  "assets": {
    "sf1.starport.walker": {
      "kind": "sprite-strip",
      "file": "art/walker.png",
      "logicalCell": [9, 12],
      "textureCell": [72, 96],
      "anchor": "top-left",
      "cells": 12,
      "slotToCell": [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10],
      "variants": { "0.idleXor": 11 }
    }
  }
}
```

This example uses an 864 × 96 RGBA image. The catalog defines valid
roles, required variants, anchors and which layers must work together.
Use the original background for a walker-only pack only if a clean
background is available. Otherwise fall back as a group. Check format,
catalog, game, unique IDs, allowed relative paths within the pack,
decoded dimensions, memory budgets and coverage before activation.
Provide diagnostics for missing or invalid entries. No guest addresses,
scripts or arbitrary memory writes in presentation packs.

## Replacement rules by asset type

| Kind | Replace at | Preserve |
| --- | --- | --- |
| Portraits, icons and backgrounds | Resource plus record, scene and scale. Allow one composite to replace several source pictures | Clipping, occlusion, highlight states, visibility and fade phase |
| Animation and effects | Guest pose and event times. Optional extra frames between known poses | Original start, contact and end times. Never delay input for a longer animation or consume guest randomness |
| Fonts | Font identity and original character code before rasterization. Include symbols and fallback glyphs | Cursor advance, wrapping, reveals and selections. [SF1 1FONT](../../starflt1-out/starflt.c#L21468) advances by 4 or 6 units depending on the glyph |
| Speech, music and effects | Named cue start, stop, loop and phase. Keep reference synthesis running and mute only a positively identified replacement | Guest waits, pitch changes, interruption and channel priority. If a cue cannot be isolated, use reference audio for that interval |
| Planets, stars, terrain and weather | Render from existing object identity, terrain, light, rotation and visible state | Coordinates, discovery, navigation, sampling, damage and simulation. Use a separate deterministic cosmetic seed |
| Dialogue and story illustrations | Chosen phrase or scene ID with resolved values, speaker and reveal progress | Choices, flags, substitutions, timers, clues and input. Keep original wording for the first remaster |

## Later content extensions

Extra poses, sound layers and unique artwork for existing worlds can
ship with the remaster if disabling them leaves play unchanged. Changing
a planet's gravity, adding a star system, editing dialogue branches or
introducing a quest changes the simulation. Even a replacement of one
existing value can cross this boundary.

Use a separate content profile chosen before starting or loading a game.
Reserve namespaced IDs for additions and typed changes to existing
records. Pin the resolved profile, versions and content hashes to each
save. Validate references and shared identities, define migrations, and
retain a backup. If required content is unavailable, offer to restore it
or open another save. Never silently discard a quest or substitute a
different world. Limit DOS scenario export to representable conditions.

Before supporting extensions, trace all consumers of the affected data,
including direct record and instance reads, procedural generation,
fixed counts, caches and writeback. A generic lookup override cannot
make the DOS program enumerate an extra planet. Choose a native subsystem
or a specific guest adapter per feature once those constraints are known.

## Acceptance gate

Replay the same timed inputs in Original, Remastered and repeated switch
runs. Compare guest state, original frames, speaker events, disk writes
and completed saves at identical guest boundaries. Require exact agreement
for the same deterministic backend and inputs. Compare the remastered
output separately with visual and audio fixtures.

Start with walk, idle XOR, direction change, room entry, menu, cold load
and missing pack. Switch mid-step and under a menu. Verify no trails,
duplicate character, stale labels or input drift. Then test a font with
both advances and one sustained sound switched mid-cue. Test background
and foreground transitions on Apple devices. Keep Original as the default
until these checks pass.
