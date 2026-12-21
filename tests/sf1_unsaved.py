"""Verify the original SF1 load/quit/retry policy on disposable DOS disks."""
import shutil
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

from replay import identity
from saves import ENV, ROOT, play, rows


def dos(media, action):
    events = {
        "save": ", space " + ", "*12 + "esc " + ", "*5 + "1 " + ", "*6 + "space",
        "quit": ", "*15 + "esc " + ", "*5 + "9",
        "retry": ", "*12 + "space",
    }
    cmd = ["dosbox-staging","--noprimaryconf","--nolocalconf","--set","output=texture",
           "--set","cpu_cycles=3000","--set","core=normal","-c","mount c .","-c","c:",
           "-c","autotype -w 1 -p 0.5 5 enter , space , space , space "+events[action],
           "-c","STARFLT.COM","-c","exit"]
    subprocess.run(cmd,cwd=media,env=dict(ENV,SDL_VIDEO_DRIVER="dummy",SDL_AUDIO_DRIVER="dummy"),
                   check=True,capture_output=True,timeout=55)


def check(source):
    original = identity(1)
    with TemporaryDirectory(dir=ROOT/"build") as tmp:
        folder = Path(tmp)
        media = folder/"starflt1-in"
        if source == "SDL":
            play(folder,1,"sf1-options.keys")
        media.mkdir()
        for row in original:
            shutil.copy(ROOT/media.name/row.split()[1],media)
        disks = [media/f"STAR{x}.COM" for x in "AB"]
        if source == "DOS":
            dos(media,"save")
        else:
            saved, = rows(folder/"replay-sf1.sqlite3")
            for file,data in zip(disks,saved[2:4]):
                file.write_bytes(data)
        before = [file.read_bytes() for file in disks]
        dos(media,"quit")
        after = [file.read_bytes() for file in disks]
        for a,b in zip(before,after):
            assert a[4084:4086] == b[4084:4086] != bytes(2)
            assert a[4088:4090] == b"\x01\x00" and b[4088:4090] == bytes(2)
        dos(media,"retry")
        assert after == [file.read_bytes() for file in disks]
        # Use the SDL console to identify the actual guest warning on this pair.
        result = subprocess.run([ROOT/"dist/sdl/sf1/emulatesdl","--replay",ROOT/"tests/sf1.keys"],
                                cwd=folder,env=ENV,capture_output=True,timeout=40,check=True)
        assert b"GAME IN PROGRESS BUT" in result.stdout and b"NOT SAVED." in result.stdout
        assert b"INTEGRITY ERROR" not in result.stdout
        assert identity(1) == original
        print(f"{source} save: DOS cleared both flags, unsaved exit prevented reload",flush=True)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    (ROOT/"build").mkdir(exist_ok=True)
    for source in ("SDL","DOS"):
        check(source)
