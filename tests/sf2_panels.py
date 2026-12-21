"""Replay the DOS bridge panel timing fixture on an isolated landed SF2 save."""
import argparse
from contextlib import closing
from pathlib import Path
import re
import sqlite3
from tempfile import TemporaryDirectory

from saves import ROOT, ENV, play

# From Captain on the main bridge. The fifth Down is a no-op on panels
# with only five buttons. It helps distinguish button clicks from polling.
ACTIONS = [32]+[336]*5+[32,336,32]+[336]*5+[32,336,32]+[336]*5+[32,328,336,27]
PANELS = [(0xf3b3, 0)]
for officer, handler in enumerate((0xf0e3, 0xf19d, 0xf208)):
    PANELS.extend((handler, min(i, 5 if officer == 2 else 4)) for i in range(6))
    PANELS.extend([(0xf3b3, officer), (0xf3b3, officer+1 if officer < 2 else 1)])
PANELS.append((0xf3b3, 2))


def check(folder, args, mute):
    keys = folder/"panels.keys"
    keys.write_text("5000 32\n6000 32\n" + ("15600 19\n" if mute else "") +
                    "".join(f"{18000+i*100} {a}\n" for i,a in enumerate(ACTIONS)) +
                    "37000 55\n40000 32\n")
    trace, _ = play(folder, 2, keys, "--slot", str(args.slot), "--generation", str(args.generation))
    events = [(int(t), int(h,16), int(i)) for t,h,i in
              re.findall(r"replay (\d+) panel (\w+) button=(\d+)",trace) if 18000 <= int(t) < 37000]
    assert [(h,i) for t,h,i in events] == PANELS and "stop exit" in trace
    times = [t for t,h,i in events]
    if mute:
        assert times == list(range(18000,20600,100)), times
    else:
        # Compare cumulative reads to DOS. The clock phase can move a
        # single click between the opening and first highlight intervals.
        assert abs((times[-1]-times[0])-4171) < 150
        for j in (6, 14, 22):
            assert abs((times[j+1]-times[j])-480) < 60
    print("SF2 bridge", "Ctrl+S" if mute else "sound on", times[-1]-times[0], "ms")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("database", type=Path)
    parser.add_argument("--generation", required=True, type=int)
    parser.add_argument("--slot", type=int, default=1)
    args = parser.parse_args()
    ENV["SF_VGA_TRACE"] = "1"
    with TemporaryDirectory(dir=ROOT/"build") as tmp:
        folder = Path(tmp)
        with closing(sqlite3.connect(args.database.resolve().as_uri()+"?mode=ro", uri=True)) as src, \
             closing(sqlite3.connect(folder/"replay-sf2.sqlite3")) as db:
            src.backup(db)
        for mute in (False, True):
            check(folder, args, mute)
