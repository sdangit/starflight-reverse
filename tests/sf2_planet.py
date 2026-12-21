"""Time the original SF2 ORBIT calls from the landed bridge fixture."""
import argparse
from contextlib import closing
from pathlib import Path
import re
import sqlite3
from statistics import median
import shutil
import struct
from tempfile import TemporaryDirectory

from replay import ASSETS
from saves import ENV, ROOT, play, rows
from sf1_planet import wrap_calls
from surface_save import capture

SITES = {
    "up": [(0xf2ab, 0xf168), (0xf2ad, 0xf1d6), (0xf2af, 0xf236)],
    "land": [(0xf0db, 0x9fd2), (0xf133, 0xe669), (0xf164, 0xf0bf)],
}


def measure_dos(media, pair, label):
    media.mkdir()
    com = bytearray((ROOT/"starflt2-in/STARFLT2.COM").read_bytes())
    a, b = pair
    image = bytearray(b)
    wrap_calls(com, image, 0x802d0 - len(a) - 0xdb20, SITES[label])
    (media/"STARFLT2.COM").write_bytes(com)
    (media/"STAR2A.COM").write_bytes(a)
    (media/"STAR2B.COM").write_bytes(image)
    for name in ASSETS.split():
        shutil.copyfile(ROOT/"starflt2-in/gog"/name, media/name)
    events = ", , , , space , space " + ", "*14
    events += "space , space , right" if label == "up" else "space , down , space"
    data = capture(media, events, "sf2-planet-" + label)
    assert len(data) == 16
    return [hi*65536+lo for hi,lo in struct.iter_unpack("<HH", data)][::-1]


def compare(folder, args):
    db = folder/"replay-sf2.sqlite3"
    with closing(sqlite3.connect(args.database.resolve().as_uri()+"?mode=ro", uri=True)) as src, \
         closing(sqlite3.connect(db)) as dst:
        src.backup(dst)
    ENV["SF_PLANET_TRACE"] = "1"
    keys = folder/"route.keys"

    def run(generation):
        return play(folder, 2, keys, "--slot", str(args.slot), "--generation", str(generation))[0]

    generation = args.generation
    for label in ("up", "land"):
        pair = next(r[2:4] for r in rows(db, args.slot) if r[0] == generation)
        intro = "5000 32\n6000 32\n18000 32\n"
        if label == "up":
            keys.write_text(intro + "19000 32\n21000 333\n39000 27\n43000 50\n47500 32\n49000 32\n")
        else:
            keys.write_text(intro + "20000 336\n22000 32\n48000 27\n52000 55\n56000 32\n")
        trace = run(generation)
        if label == "up":
            saved = rows(db, args.slot)[-1]
            assert saved[1] == generation
            generation = saved[0]
        marks = re.findall(r"replay (\d+) planet-phase (\w+)", trace)
        sites = [addr for addr, _ in SITES[label]]
        assert [int(pc,16) for _,pc in marks] == sites + [sites[-1]+2], marks
        sdl = [int(t) for t,_ in marks]
        dos = measure_dos(folder/label, pair, label)
        print(label, "DOS", dos[-1]-dos[0], "SDL", sdl[-1]-sdl[0], flush=True)
        assert abs((sdl[-1]-sdl[0])/(dos[-1]-dos[0])-1) < 0.05
        for i in range(3):
            elapsed = dos[i+1]-dos[i]
            assert abs(sdl[i+1]-sdl[i]-elapsed) <= max(110, 0.05*elapsed)

    # The DOS vehicle probe at this site accepted 17 or 18 Up reads in 6.5 s,
    # then drained more buffered inputs after release. SDL cancels repeats.
    keys.write_text((ROOT/"tests/sf2-surface-move.keys").read_text())
    run(args.generation)
    saved = rows(db, args.slot)[-1]
    assert saved[1] == args.generation
    keys.write_text("5000 32\n6000 32\n18500 +328\n25000 -328\n28500 27\n32500 55\n36000 32\n")
    trace = run(saved[0])
    times = [int(t) for t in re.findall(r"replay (\d+) consume 328", trace)]
    assert 17 <= len(times) <= 18 and times[0] >= 18500 and times[-1] < 25000
    period = median(b-a for a,b in zip(times[1:], times[2:]))
    assert abs(period-385) < 25 and f"surface x=1153 y={480+len(times)} " in trace
    print("SF2 vehicle", len(times), "steps, median", period, "ms")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("database", type=Path)
    parser.add_argument("--generation", required=True, type=int)
    parser.add_argument("--slot", type=int, default=1)
    with TemporaryDirectory(dir=ROOT/"build") as tmp:
        compare(Path(tmp), parser.parse_args())
