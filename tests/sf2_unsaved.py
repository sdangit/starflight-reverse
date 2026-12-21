"""Compare direct DOS SF2 relaunch with the SF2.BAT Resume copy sequence."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
BUILDS = ("gog", "unpacked/tdc-installer", "unpacked/tdc-installer-a2")


def run(media, keys):
    cmd = ["dosbox-staging", "--noprimaryconf", "--nolocalconf", "--set", "output=texture",
           "--set", "cpu_cycles=3000", "--set", "core=normal", "-c", "mount c .", "-c", "c:",
           "-c", "autotype -w 1 -p 0.5 " + " ".join(keys), "-c", "STARFLT2 VGA", "-c", "exit"]
    subprocess.run(cmd, cwd=media, env=dict(os.environ, SDL_VIDEO_DRIVER="dummy",
                   SDL_AUDIO_DRIVER="dummy"), check=True, capture_output=True, timeout=55)


def check(build):
    with TemporaryDirectory(dir=ROOT/"build") as tmp:
        media = Path(tmp)
        for src in (ROOT/"starflt2-in"/build).iterdir():
            if src.suffix.lower() in (".com", ".ovl", ".vga", ".raw"):
                shutil.copyfile(src, media/src.name)
        live = [media/f"STAR2{x}.COM" for x in "AB"]
        archive = [media/f"LASTSAVE.SV{x}" for x in "AB"]

        def read(pair):
            return [f.read_bytes() for f in pair]

        def options(choice):
            intro = ", , , , space , space".split()
            menu = [","]*14 + ["right", ",", ",", "esc"] + [","]*4
            ack = [","]*4 + ["space"] if choice == "7" else [","]*7 + list("abcd")
            return intro + menu + [choice] + ack

        run(media, options("2"))
        saved = read(archive)
        assert saved == read(live) and saved[0][4088:4090] == b"\x01\x00", build
        run(media, options("7"))
        dirty = read(live)
        assert dirty[0][4084:4086] == saved[0][4084:4086] != bytes(2), build
        assert dirty[0][4088:4090] == bytes(2) and read(archive) == saved, build
        # No menu selection. An intact save would stay in the game.
        run(media, ["space"]*16)
        assert read(live) == dirty and read(archive) == saved, build
        for src, dst in zip(archive, live):
            shutil.copyfile(src, dst)
        run(media, options("2"))
        assert read(live) == read(archive) != saved, build
        assert live[0].read_bytes()[4088:4090] == b"\x01\x00", build
        print(build, "quit preserved LASTSAVE, direct retry exited, restored pair resaved")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    (ROOT/"build").mkdir(exist_ok=True)
    with ThreadPoolExecutor(max_workers=3) as pool:
        list(pool.map(check, BUILDS))
