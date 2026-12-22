# Starflight SDL reference for Apple Silicon

This command-line release candidate includes both SDL programs and the
DOS save exporter. Supply your own compatible game files. The archive
contains no DOS installation, saved games or Homebrew libraries.

## Setup

Extract the ZIP, open Terminal in the extracted folder and install the
runtime dependencies with `brew install sdl2 unicorn`. The binaries use
the Apple Silicon Homebrew prefix `/opt/homebrew`. This is a development
build without Apple notarization.

Copy the files into the following directories under the extracted folder.
Use the listed uppercase names.

| Directory | Files |
| --- | --- |
| `starflt1-in/` | STARFLT.COM, STARA.COM, STARB.COM |
| `starflt2-in/` | STARFLT2.COM, STAR2A.COM, STAR2B.COM, R2.OVL, ANIM.RAW, PORT.RAW, STRPICS.RAW |
| SF2 VGA, same folder | CPICS.VGA, ENDPIC.VGA, SPLSH.VGA, STARS.VGA, TRPICS.VGA |
| SF2 EGA or CGA, same folder | CPICS.EGA, ENDBOT.EGA, ENDTOP.EGA, SPLSHBOT.EGA, SPLSHTOP.EGA, STARS.EGA, TRPICS.EGA |

Use the reference trio for each game. Compare the files against the first
three lines of the corresponding manifest in `docs/media/`. For example, run
`head -3 docs/media/starflight1.sha256 | shasum -a 256 -c -` for SF1.
The game opens its originals read-only.

## Play

```sh
./dist/sdl/sf1/emulatesdl
./dist/sdl/sf2/emulatesdl
```

SF1 offers five displays. Press 5 and Return for EGA. Press Escape and
choose 1 to save and exit. Resize the window to enlarge the 4:3 display.
Hercules uses the central 640×200 pixels. Composite colours are approximate.

SF2 defaults to VGA. Use `--new --video ega` or `--new --video cga` for
the other drivers. Saved games restore their driver. Press Escape and
choose 1 to save and resume or 2 to save and quit.

## Progress and compatibility

Both games default to slot 1. Saves normally live under
`~/Library/Application Support/Starflight/SDL/`. Existing SDL builds share
these slots. Back up this directory with the games closed before testing.
Use `--no-save` for a separate temporary run or `--slot 2` for another slot.
Use `--list-saves` to inspect history and `--generation N` to resume it.
Closing the window discards unsaved changes.

New SF1 games start with 12,000 credits and SF2 games with 25,000.
On each launch with `--dev`, the balance becomes 9,000,000, including
on resume. Saving retains the resulting balance.

With Python 3 installed, run `python3 tools/export_dos.py 1` or substitute
2 for SF2. Back up the DOS installation, check the executable hash and
copy both exported disks together. Keep the export as a backup. Some
DOS editions mark a session in progress and can refuse the next launch
after an unsaved exit.

Both games reached the ending in manual play and from exported saves
in DOS using the primary displays. Alternate displays had shorter tests.
Timing and save compatibility can vary by edition and scenario.
