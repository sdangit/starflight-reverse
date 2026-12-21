"""Compare raw VGA indices at BIOS key reads with DOSBox Staging."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import shutil
import struct
from tempfile import TemporaryDirectory

from replay import ASSETS
from saves import ROOT, ENV, play, rows
from sf2_flight_hold import maneuver_save
from surface_save import capture


def fingerprint(block):
    h = 2166136261
    for b in block:
        h = ((h ^ b)*16777619) & 0xffffffff
    return f"{h:08x}"


def dos_frames(media, pair, route, actions):
    media.mkdir()
    for name in ASSETS.split():
        shutil.copyfile(ROOT/"starflt2-in/gog"/name, media/name)
    for letter, data in zip("AB", pair):
        (media/f"STAR2{letter}.COM").write_bytes(data)
    # At the return from INT 16h, borrow LIST to write A000:0000 to
    # redirected stdout, restore registers and resume the original KEY.
    b = bytearray((ROOT/"starflt2-in/STARFLT2.COM").read_bytes())
    assert b[0x24df:0x24e5] == bytes.fromhex("cd16 8bc8 28e4")
    code = bytes.fromhex("50 53 51 52 1e b800a0 8ed8 31d2 b900fa bb0100 b440 cd21 "
                         "1f 5a 59 5b 58 8bc8 28e4 e9")
    code += struct.pack("<h", 0x25e5-(0x2928+len(code)+2))
    b[0x2828:0x2828+len(code)] = code
    b[0x24e1:0x24e5] = bytes.fromhex("e9440390")
    (media/"STARFLT2.COM").write_bytes(b)
    keys = ", , , , space , space " + ", "*14 + actions + (" , " if route != "edge" else " ") + "esc , , , 7 , , space"
    raw = capture(media, keys, "vga-"+route)
    assert len(raw) % 64000 == 0
    return [fingerprint(raw[i:i+64000]) for i in range(0,len(raw),64000)]


def compare(folder, route, pair, actions, events):
    keys = folder/"check.keys"
    keys.write_text("5000 32\n6000 32\n" + events)
    trace, _ = play(folder, 2, keys, cwd=folder if route == "edge" else ROOT)
    frames = re.findall(r"vga-before-key (\w+)", trace)
    # DOS also captures the second intro key in text mode. Skip it and
    # stop just before the option is selected (DOS always quits unsaved).
    raw = dos_frames(folder/route, pair, route, actions)
    expected = raw[:1] + raw[2:]
    assert len(expected) == len(actions.split())+3
    assert frames[:len(expected)] == expected, (route, frames, expected)
    print(route, len(expected), "VGA samples match DOS", flush=True)
    return expected


def port(folder):
    folder.mkdir()
    pair = [(ROOT/f"starflt2-in/STAR2{x}.COM").read_bytes() for x in "AB"]
    steps = "18000 333\n19000 333\n21000 27\n"
    before = compare(folder, "port", pair, "right right",
                     steps + "24000 50\n28000 32\n29500 32\n")
    saved, = rows(folder/"replay-sf2.sqlite3")
    after = compare(folder, "resume", saved[2:4], "right right", steps + "24000 55\n29500 32\n")
    assert before[-2] == after[1]


def edge(folder):
    folder.mkdir()
    maneuver_save(folder)
    saved, = rows(folder/"replay-sf2.sqlite3")
    events = "".join(f"{18000+i*1000} {key}\n" for i,key in enumerate([333]*4+[331]*4))
    compare(folder, "edge", saved[2:4], "right "*4+"left "*4, events+"26000 27\n29500 55\n33000 32\n")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    ENV["SF_VGA_TRACE"] = "1"
    with TemporaryDirectory(dir=ROOT/"build") as tmp, ThreadPoolExecutor(2) as pool:
        jobs = [pool.submit(f, Path(tmp)/f.__name__) for f in (port, edge)]
        for job in jobs:
            job.result()
