# SDL and DOSBox field tests

The scripts use SQLite's online backup API from a read-only connection.
The guest reads and writes temporary copies. The scripts require the
specific starting situations below and the corresponding reference media.
They do not distribute the saves. A generation number alone has no meaning
outside its original database and slot. Use only trusted local saves.

For the two local speedrun fixtures, the commands from the repo root are

```sh
saves="$HOME/Library/Application Support/Starflight/SDL"
python3 -B tests/flight_save.py "$saves/sf1.sqlite3" --generation 2
python3 -B tests/flight_save.py "$saves/sf1.sqlite3" --generation 2 --timing
python3 -B tests/flight_save.py "$saves/sf1.sqlite3" --generation 2 --combat
python3 -B tests/flight_save.py "$saves/sf1.sqlite3" --generation 3 --surface
python3 -B tests/sf1_planet.py "$saves/sf1.sqlite3" --generation 3
python3 -B tests/sf2_panels.py "$saves/sf2.sqlite3" --generation 2
python3 -B tests/sf2_planet.py "$saves/sf2.sqlite3" --generation 2
python3 -B tests/sf2_vga.py
python3 -B tests/surface_save.py "$saves/sf2.sqlite3" --generation 2
python3 -B tests/surface_save.py "$saves/sf2.sqlite3" --generation 2 --move
python3 -B tests/surface_save.py "$saves/sf2.sqlite3" --generation 2 --rotate
python3 -B tests/surface_save.py "$saves/sf2.sqlite3" --generation 2 --actors
python3 -B tests/surface_save.py "$saves/sf2.sqlite3" --generation 2 --creatures
```

## SF1 flight and combat

In a separate manual smoke test, the player copied an exported SF1
speedrun save into an independent DOS installation. DOS resumed at the
expected point and the player triggered the endgame. This checks the
SDL-to-DOS direction for that save. No return trip was reported for
that endgame session. See also the [SF2 export test](#sf2-manual-playthrough).

### Held arrows at 3000 cycles

Tested with DOSBox Staging 0.83.1 normal core using one SDL key-down
and one key-up in its dummy video driver. DOSBox generated the repeats.
On disposable media, the probe redirected the instruction after the
[BIOS key read](../../starflt1-out/starflt.c#L8224) to the unused LIST
body, logged the key, guest clock and coordinates to redirected DOS
output, then continued the original key translation. Positions are
sampled **before** each action. Clock quantization and probe overhead
limit precision. SDL replays use the corresponding down and up events.

| SF1 measurement | DOS | Milestone 10 | Milestone 11 |
| --- | ---: | ---: | ---: |
| 192,152 system, first to last in-system Down read | 1264 ms | still inside after 13 s | 1222 ms |
| 132,165 system, first to last in-system Down read | 1698 ms | 30494 ms | 1711 ms |
| Interstellar reads per second after leaving 132,165 | 21.5 | 11.9 | 22.0 |
| Starport Right, 3.5 s | 13 strides | 13 | 13 |
| Terrain vehicle Up, 6.5 s | 51 reads | 70 | 52 |

The first hold starts at Navigator → Maneuver on the exported generation
3 and lasts 13 s. The second starts in Maneuver on generation 2 and lasts
52 s. Rates use intervals between the first and last interstellar reads.
Generation 3 also provides the landing route. It returns to planet 1,
lands at the default site, then saves in the vehicle menu. Both guests
start at (1152,480) on that pair. Median intervals after the first repeat
were 110 ms in DOS and 114 ms in SDL. More varied terrain, populations,
ship configurations and different DOSBox repeat settings remain untested.

[DOTASKS](../../starflt1-out/starflt.c#L25529) clears SKEY and LKEY on an
empty poll. [SET-DESTINATION](../../starflt1-out/overlays/HYPER-OV.c#L3985)
then starts at one again. The old repeat period was 80 ms from consumption.
Even a 33 ms repeat alone left empty polls between fast SDL redraws.
With DOS-like repeat timing and the missing drawing work accounted for,
DOS and SDL reached KEYINC 12 in both systems.
The original Forth controls acceleration, collision and fuel use.

The [scheduler](../../src/emul/sf1_step.c) charges an estimated 7 ms for
the outstanding system view work, 13 ms for interstellar and 30 ms for
terrain vehicle redraws. These are empirical costs for specific call
sites, not explicit delays found in the game. Input, audio, clock ticks
and display refresh continue. Use milestone 10 for older SF1 recordings
whose state checkpoints depend on the previous timing.

### Planetary descent and ascent

[The timing test](../../tests/sf1_planet.py) flies from the 192,152 Navigator
save to planet 1. Two separate temporary saves have Land and Launch
selected respectively. Both engines start each run with the same pair.
The DOS probe wraps three calls in a disposable ORBIT-OV with TIME 2@
and writes four timestamps to redirected output. The guest restores the
resident callers from A, so a probe installed only at those addresses in
STARFLT.COM would be overwritten. SDL logs the corresponding phase entries.
The test excludes input, the countdown and subsequent bridge updates.

| Phase | DOSBox Staging normal 3000 (ms) | SDL 11 (ms) | SDL 12 (ms) |
| --- | ---: | ---: | ---: |
| Descent preparation and globe | 3343 | 300 | 3313 |
| Grid approach | 1532 | 591 | 1524 |
| Final descent | 3827 | 1552 | 3819 |
| **Total descent** | **8702** | **2443** | **8656** |
| Initial climb | 3650 | 1399 | 3654 |
| Grid transition | 1560 | 606 | 1560 |
| Receding globe | 1915 | 219 | 1915 |
| **Total ascent** | **7125** | **2224** | **7129** |

[DESCEND and ASCEND](../../starflt1-out/overlays/ORBIT-OV.c#L3592)
perform very different drawing work per Forth word. The interpreter
uses measured work budgets per phase, restoring normal speed at
SAVE-OVERLAY. Input, guest time, presentation and sound keep advancing.
The comparison covers one landing site with no intervening keypresses.
The DOS clock and instrumentation limit precision. These results do not
establish frame delivery or timing on every planet. Use milestone 11
to replay recordings dependent on the earlier timing.

### Flare ending

In a manual SF1 run before milestone 11, the player let time advance
in system 192,152 and saw the loss sequence on stardate 03-02-4620.
[HYPERMSG-OV](../../starflt1-out/overlays/HYPERMSG-OV.c#L1001) prints
the date and ship name, waits for keyboard input after GAME OVER and
calls BYE. This verifies the reported exit path, without independently
measuring the time until the flare.

### Flux and combat

The starting point is Maneuver inside the 132,165 system. The first
script holds Down from 23.5 s. The guest enters interstellar space at
about 26 s, then turns west just north of the 128,143 node. The complete
route reached (1027,1145) in internal units, emerged near 123,126 and
accepted a Right key at 38004 ms. By the 38250 ms sample X had increased
from 988 to 989. The effect gate spanned 36423–37202 ms.
The instrumented DOS run started from a separate SDL save one step before
entry and measured 791 ms inside the 150-frame loop. The 779 ms SDL gate
is 12 ms shorter. The timer boundaries differ slightly. This comparison
excludes approach and post-jump redraw time.

In the uninstrumented DOS continuation a Left key triggered the jump.
DOS saved at (980,1016). SDL restored Maneuver at SI 4a56, BP f78a.
Right crossed the node again and returned to (1024,1148). A later
move to (1024,1147) triggered a second jump to (988,1012) without
a second key read. The test checks each jump before subsequent movement.
The
[original jump routine](../../starflt1-out/overlays/HYPER-OV.c#L3363)
randomizes direction and offsets the ship beyond the collision radius.
The tests allow different exit directions. NAV-TIME gates the displayed
coordinates, so coordinates are checked in guest memory.

Delaying the westward turn until 35.5 s triggers an encounter. The combat script
exits Maneuver, selects Combat and saves while context 4 has two vessels.
DOS loads, takes a directional input and saves. SDL resumes at 4a56/f784
with key handler f3bc and cleanup f352. Two vessels remain and the
next Right input advances X from 0 to 1. The game resaves in combat.
This checks the task and a movement outcome. It does not establish
identical enemy decisions, ammunition, damage timing or projectile state.

## SF2 manual playthrough

The player reached the endgame on a speedrun in the SF2 SDL reference
build. Separate manual tests exercised fuel exhaustion, death and combat.
The player also confirmed successful communication with Gorzek. This
provides a gameplay example alongside the [timing tests](sf2-gorzek.md).
The build used for that conversation remains unconfirmed.

**SDL to DOS endgame test passed.** The player copied the SF2 slot 1,
generation 9 export into a DOS installation, loaded the save and triggered
the endgame there. This verifies that the exported progress was sufficient
to complete the game in DOS. A return trip to SDL from this session and
resuming saves taken during combat or mid-conversation remain untested.

## SF2 held flight at 3,000 cycles

Run `python3 -B tests/sf2_flight_hold.py` after building SF2. The test
launches the preflight fixture, selects Maneuver and saves at (-133,-340).
Each route reloads that save and holds one direction for 22 seconds.
The DOSBox Staging normal-core reference used the SF1 measurement method
above with SF2 context 0x5c2c, coordinates 0x5f31/0x5f3c, KEYINC 0xe8c5
and SKEY 0x5f05. The clock is quantized, so compare whole legs.

| First to last direction read in each leg | DOS | SDL with 80 ms repeats | Updated SDL |
| --- | ---: | ---: | ---: |
| Right across home system, 51 reads | 3,131 ms | still inside at 22 s | 3,038 ms |
| Right in interstellar space, first 251 reads | 18,373 ms | never reached | 17,649 ms |
| Down after leaving home orbit, 11 reads | 537 ms | 4,402 ms for 53 reads | 497 ms |
| Down between systems, 26 reads | 1,494 ms | 2,110 ms | 1,433 ms |
| Down across next system, 73 reads | 4,588 ms | still inside at release | 4,381 ms |

SF2's [acceleration logic](../../starflt2-out/overlays/HYPER-OV.c#L3113)
uses a counter and ship-dependent delay. Both games now use the same
500 ms initial delay and independent 33 ms keyboard clock. SF2 keeps
its own CPU timing and movement logic. No SF1 redraw charges were added.
The updated runs are about 3–7% faster over these legs. DOS can drain
buffered keys after release. SDL cancels pending repeats on release.
Different equipment, crew and terrain remain uncalibrated.

## SF2 surface and orbit

The second starting point is the landed bridge at internal (1152,480).
The two round trips use separate terrain vehicle menu and movement
callbacks. DOS advances the menu from 1 to 2 or moves X from 1153 to
1154. SDL restores the expected callback pair and moves left to 1 or
1153. Y remains 480. The last two saves use the original archive path
and the test checks both complete LASTSAVE copies.

The in-game hour period was 10000 ms. [The guest](../../starflt2-out/starflt.c#L26005)
requires the absolute time difference to exceed the period.
[DO-STORM](../../starflt2-out/overlays/TVCON-OV.c#L485) decrements STORM
in atmosphere. The movement test saw the remaining storm count progress
from 4 to 3 to 2 across the handoff and the following hour. The hour
write and the weather update straddled a 250 ms sample. Compare settled
values within each hour. A storm redraw, a new random weather choice
and the tick that advances the hour can occur at different times.

Launching from this planet runs ASCEND, then ROTATE. Both call the
same modulo-48 increment. The DOS timing fixture samples TIME and phase
after the increment in ROTATE, before rendering. The SDL observer sees
phase writes in both routines and overlay reloads, so discard identical
consecutive phases and align at the first DOS phase, 32 in this sample.
One complete revolution took 21880 ms in DOSBox Staging normal core at
3000 cycles and 21088 ms in SDL, a 3.62% shorter interval. The test
allows a 5% difference and verifies the phase sequence. It does not
measure host frame delivery. Instrumentation adds some DOS work.

### Surface turns

The idle tests sample [1SIMULATE](../../starflt2-out/overlays/BEHAV-OV.c#L2257)
just before @INST-C. The temporary DOS probe borrows DO.WEAPONS space,
so these runs cannot exercise weapons. SDL logs dispatches only during
the instrumented replay. Compare class, X, Y, index and local count in
order. The two boots have different clock origins. Compare weather and
hour separately using the movement test above.

| Fixture | Matching turns observed | Checked prefix | Median DOS | Median SDL |
| --- | ---: | ---: | ---: | ---: |
| Disembark at (1152,480), delay after a trader turn | 23 | 20 | 604 ms | 574 ms |
| Reload at (1152,535), time between turns for creature 9 | 64 | 60 | 6087 ms | 5865 ms |

The first interval measures the time to dispatch the next actor. The
second measures a complete cycle back to the same creature. Index 9
moved west from (1167,535) to (1164,535) across four observations.
Index 14 stayed at (1162,540). Medians use the checked prefix so the
last partial cycle can vary. The 10% diagnostic tolerance allows for
probe work and sampling variation. This is one local population and
does not establish long-term synchronization or combat behavior.

## Bridge controls and game sound

[SF2 CLICK](../../starflt2-out/starflt.c#L23395) sets a 100 ms duration.
[BEEP](../../starflt2-out/starflt.c#L8532) waits in the guest while the
sound flag is set. [SHIPBUTTONS](../../starflt2-out/overlays/SHIPBUTTONS.c#L303)
calls CLICK around the selected action and redraws the old controls on
return. [Ctrl+S](../../starflt2-out/starflt.c#L24461) toggles that flag.
The [SF1 handler](../../starflt1-out/starflt.c#L24382) uses the same ASCII
code, 0x13. SDL now passes this chord through for both games.

[The SF2 regression](../../tests/sf2_panels.py) starts at Captain on the
landed bridge, opens Captain, Science and Navigator in turn, returns
from each and finishes with Up, Down and Escape. The 26 inputs are
scheduled 100 ms apart. The DOSBox Staging 3,000-cycle baseline used
AUTOTYPE at -p 0.05 and logged the BIOS key, TIME, 'BUTTON (0x5e32)
and THIS-BU (0x5d3d) after each INT 16h read on disposable media.
The muted control sent Ctrl+S before the first panel. SDL samples the
same fields at consumption with SF_VGA_TRACE=1.

| Interval in guest ms | DOS | SDL |
| --- | ---: | ---: |
| First action to Escape, sound on | 4,171 | 4,082 |
| First action to Escape, Ctrl+S | 2,527 | 2,500 |
| Enter Captain / Science / Navigator to next read, sound on | 219 / 222 / 223 | 272 / 301 / 307 |
| Return to bridge to next read, sound on | 478–481 | 494–495 |
| Enter panel through first highlight change to next read | 347–386 | 330–384 |

Individual opening reads were up to 84 ms later in SDL. The first arrow
after opening often took less time. The traces include queued keys and
guest clock quantization. They measure when the guest reads commands,
not physical keyboard or monitor latency. The muted sequence is limited
by input spacing. No extra UI delay was added. In orbit the same first
Space from Captain opens landing-site controls. That transition took
1,098 ms in DOS and 1,024 ms in SDL.

In SF1 EGA the Navigator → Bridge transition took 1,440 ms in DOS and
1,428 ms in SDL. With Ctrl+S it took 1,023 ms in DOS and 1,029 ms in SDL.
[Button labels](../../starflt1-out/starflt.c#L24710) use
12 characters per row. [The font](../../starflt1-out/starflt.c#L21569) waits
for retrace per character even with sound off. Rapid keys can be dropped
by SF1's keyboard handler during that redraw.

## SF2 planetary and display comparisons

[The planetary test](../../tests/sf2_planet.py) uses the landed bridge
fixture, launches and saves in orbit, then lands at the same site.
Each DOS run wraps three balanced ORBIT-OV calls with TIME 2@. The SDL
replay reads the original Forth dispatch addresses with SF_PLANET_TRACE=1.
The measurements exclude countdown, site selection and bridge restoration.

| SF2 guest ms | DOS 3000 | SDL |
| --- | ---: | ---: |
| Initial climb / transition / receding globe | 3923 / 1332 / 3273 | 3803 / 1276 / 3137 |
| Total ascent | 8528 | 8216 |
| Preparation / approach / final descent | 998 / 4301 / 4331 | 928 / 4134 / 4176 |
| Total descent | 9630 | 9238 |

SF2 executes the original drawing loops. Both totals were within 5%,
so the SF1 interpreter's extra drawing costs were left out. This covers
one site. The SF2 flux and rotation checks measure separate sequences.

A 3.5 s Right hold in the starport gave 13 strides in both engines.
Holding Up for 6.5 s in the vehicle from (1153,480) gave 17–18 reads
during the hold in DOS and 18 in SDL. Median intervals after the first
repeat were 384–385 ms and 370.5 ms respectively. Two DOS runs reached
21 reads by 7.75–7.80 s, including buffered input after release. SDL
stopped at 18 and finished at (1153,498). The reference still drops
missed repeat pulses to avoid runaway movement.

[The VGA test](../../tests/sf2_vga.py) compares fingerprints of the 64,000
mode 13h pixel indices immediately before keys are consumed. DOSBox
writes A000:0000 to redirected output on a temporary copy. The fresh
starport, reload after two steps, and four Right then four Left in
Maneuver matched at 5, 5 and 11 samples respectively. These include
the first VGA splash and the options panel on each route. This checks
the guest pixels only. Palette conversion, window presentation and
intermediate animation frames are outside this comparison.

## Alternate display modes

Run `make test-video-modes` with both reference trios, the installed SF2
EGA assets and the usual SDL build dependencies. It uses temporary slots.
[Pixel tests](../../tests/graphics.c) check bit positions, palette lookup,
plane combinations, row interleaving and Hercules centering.
[Guest tests](../../tests/video_modes.py) compare FNV-1a fingerprints of
video RAM and check the five SF1 presentations are distinct.

The reference samples came from disposable DOSBox Staging installations
at 3,000 cycles with the normal CPU core. For Hercules the machine was
set to hercules. As in [the VGA comparison](../../tests/sf2_vga.py), the
copy of KEY jumped from 25e1 to a LIST stub at 2928 after INT 16h. The
stub wrote display memory to redirected stdout, restored the registers,
ran the displaced instructions and returned to 25e5. The samples cover
the starport before movement, after one and two right steps, and Game
Options before choosing an action.

| Mode | Bytes per sample | Result |
| --- | --- | --- |
| SF1 black and white, RGB, composite | B800, 16,384 bytes | All four samples match for each choice |
| SF1 Hercules | B000, 32,768 bytes | All four match |
| SF2 CGA | B800, 16,384 bytes | All four match with spaced steps |
| SF2 EGA | A000, 8,000 bytes per plane via read map 0–3 | All 16 plane comparisons match |

SF1 uses the guest's 80-byte linear hidden rows and interleaved display
rows. Switching from EGA to RGB through Game Options can change packed
8 to C. Both map to EGA brown, and E>CGA searches the palette backwards.
The converted two-step sample matched that transformation. The composite
decoder uses four adjacent dots and the game's colour tables to approximate
a TV. Analogue colours and edge effects remain estimates. The RGB intro samples differed
in 214 bytes. The entire 12-byte × 33-row planet rectangle matched
PHAZES frame 0 in DOS and frame 3 in SDL (STARA 0xd010 + 512 × frame).
The input schedules sampled different animation frames. Text pages also
differ in unused memory beyond the visible 4,000 bytes.

SF2 starts R2 with the selected command line. Its CGA path sets BIOS
modes 4 then 5 and uses the EGA asset set. On resume R2 switches back to
the saved driver. SDL reads MONITOR from STAR2A at 76800 + 0x59fe − 0x3a48
before asset loading (3 CGA, 5 EGA, 6 VGA). This keeps the startup and
restored drivers consistent without modifying either disk. The original
save profile strings identify the compatible runtime and remain unchanged.
The EGA implementation covers the graphics controller operations observed
in R2. CGA can still be drawing the first step if the second key arrives
early. The comparison spaces the steps one second apart.

All six alternate paths also reached the countdown in disposable preflight
runs. Both SF2 flights saved and the SF1 flights exited through Game Options.
Full manual endgame and DOS transfer coverage remains on SF1 EGA and SF2 VGA.
