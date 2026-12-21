"""Check held flight against DOSBox 3000 using a disposable home system save."""
from itertools import groupby
from pathlib import Path
from tempfile import TemporaryDirectory
import shutil

from replay import ASSETS, launch_disk
from saves import ROOT, play


def measure(trace, arrow):
    ctx = None
    reads = []
    for line in trace.splitlines():
        fields = line.split()
        if fields[:1] != ["replay"] or len(fields) < 4:
            continue
        if fields[2] == "context":
            ctx = int(fields[4])
        elif fields[2:4] == ["consume", str(arrow)]:
            reads.append((ctx, int(fields[1])))
    assert 18500 <= reads[0][1] < 18520 and 40400 <= reads[-1][1] < 40500
    assert "stop exit" in trace
    return [(ctx, [t for _, t in group]) for ctx, group in groupby(reads, lambda row: row[0])]


def maneuver_save(folder):
    source = ROOT/"starflt2-in"
    media = folder/source.name
    media.mkdir()
    for name in ASSETS.split() + ["STARFLT2.COM", "STAR2A.COM"]:
        shutil.copyfile(source/"gog"/name, media/name)
    name, data = launch_disk(2, source)
    (media/name).write_bytes(data)
    keys = folder/"flight.keys"
    launch = (ROOT/"tests/sf2-launch.keys").read_text().split("65000 333")[0]
    keys.write_text(launch + "65500 27\n68500 50\n71500 32\n72500 32\n")
    trace, _ = play(folder, 2, keys, cwd=folder)
    assert "maneuver x=65403 y=65196" in trace and "stop saved" in trace



def main(folder):
    maneuver_save(folder)
    keys = folder/"flight.keys"
    # (context, read count, elapsed guest ms from first to last DOS read).
    # DOS may drain buffered keys after release. Compare cadence on the final leg.
    routes = {
        333: [(2, 51, 3131), (3, 257, 18977)],
        336: [(2, 1, 0), (1, 1, 0), (2, 11, 537), (3, 26, 1494),
              (2, 73, 4588), (3, 193, 10438)],
    }
    for arrow, target in routes.items():
        keys.write_text(f"5000 32\n6000 32\n18500 +{arrow}\n40500 -{arrow}\n43000 27\n46000 55\n49000 32\n")
        trace, _ = play(folder, 2, keys, cwd=folder)
        legs = measure(trace, arrow)
        assert len(legs) == len(target), legs
        for (ctx, times), (expected, count, duration) in zip(legs, target):
            assert ctx == expected
            elapsed = times[-1] - times[0]
            print(arrow, ctx, len(times), elapsed)
            if times is legs[-1][1]:
                assert abs(len(times)-count) <= 10
                assert abs(elapsed/(len(times)-1) - duration/(count-1)) < 6
            else:
                assert len(times) == count and abs(elapsed-duration) <= max(60, duration*0.07)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    (ROOT/"build").mkdir(exist_ok=True)
    with TemporaryDirectory(dir=ROOT/"build") as tmp:
        main(Path(tmp))
