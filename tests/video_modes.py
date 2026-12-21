"""DOSBox Staging video RAM fingerprints at blocking BIOS key reads."""
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

from saves import ENV, ROOT, play, rows


def sf1(folder):
    ENV["SF_VIDEO_TRACE"] = "1"
    script = (ROOT/"tests/sf1.keys").read_text()
    frames = set()
    for choice in "12345":
        keys = folder/"port.keys"
        keys.write_text(script.replace("1200 53", f"1200 {ord(choice)}"))
        log, _ = play(folder, 1, keys, "--new")
        frames.add(re.search(r"13000 state .* frame=(\w+)", log)[1])
        if choice == "5":
            continue
        expected = ("09c1f002 e9370c9c aef20bf2 d7a672f0" if choice == "4" else
                    "8e556d10 fd9d1bf2 36dddd84 54aa728e")
        def route(name):
            keys.write_text((ROOT/"tests"/name).read_text().replace("1200 53", f"1200 {ord(choice)}"))
            return keys

        play(folder, 1, route("sf1-port-save.keys"), "--new")
        resumed, _ = play(folder, 1, route("sf1-port-load.keys"))
        for trace in (log, resumed):
            assert re.findall(r"packed-before-key (\w+)", trace)[-4:] == expected.split(), choice
    assert len(frames) == 5, frames
    print("SF1 five distinct displays, packed starport, steps and menu match DOS")


def sf2(folder, mode):
    ENV["SF_VGA_TRACE"] = "1"
    keys = folder/"port.keys"
    keys.write_text("5000 32\n6000 32\n18000 333\n19000 333\n21000 27\n25500 50\n30000 32\n31500 32\n")
    expected = ("aecc8950 42887295 a26aa2ff cdbba614" if mode == "cga" else
                "12a9d8c9 e92155ba 00f73ca5 bc5be1cb 6cfd216c c86f6ae5 c414490a 8dafb33d "
                "a732949c 1f028855 eb5467fa 864e77c6 6688275c 6688275c 6688275c 6688275c").split()
    planes = len(expected)//4
    log, _ = play(folder, 2, keys, "--video", mode)
    tag = mode + r"-before-key (\w+)"
    assert re.findall(tag, log)[planes:5*planes] == expected, mode
    saved, = rows(folder/"replay-sf2.sqlite3")
    log, _ = play(folder, 2, keys)
    assert f"SF2 {mode.upper()} driver (resumed game)" in log
    assert re.findall(tag, log)[planes:2*planes] == expected[2*planes:3*planes]
    first, second = rows(folder/"replay-sf2.sqlite3")
    assert saved == first and second[1] == first[0]
    recording = folder/"intro.sfr"
    args = ["--save-dir",folder]
    subprocess.run([ROOT/"build/test-record2",*args,"--video",mode,"--new","--record",recording],
                   input=b"5000 32\n6000 32\n12000 0\n",env=ENV,capture_output=True,check=True,timeout=60)
    assert recording.read_text().splitlines()[0] == f"SFR2 2 1 0 1 {2 if mode == 'cga' else 1}"
    play(folder, 2, None, "--playback", recording)
    print(f"SF2 {mode.upper()} starport, steps and menu match DOS, restored frame matches")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    with TemporaryDirectory(dir=ROOT/"build") as tmp:
        sf1(Path(tmp))
    for mode in ("cga", "ega"):
        with TemporaryDirectory(dir=ROOT/"build") as tmp:
            sf2(Path(tmp), mode)
