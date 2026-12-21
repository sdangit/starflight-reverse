"""Record translated SDL events, then verify through the normal SDL builds."""
from hashlib import sha256
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory

from saves import ENV, ROOT, rows


def startup_errors(folder,game):
    program = ROOT/f"dist/sdl/sf{game}/emulatesdl"
    path = folder/"unused.sfr"
    for cwd, env, message in [(folder, ENV, b"STARFLT"),
                              (ROOT, dict(ENV,SDL_VIDEODRIVER="missing"), b"SDL video setup failed")]:
        result = run([program,"--no-save","--record",path],cwd=cwd,env=env,
                     capture_output=True,timeout=10)
        assert result.returncode == 1 and message in result.stderr, result.stderr[-500:]
        assert not path.exists()


def exercise(folder, game):
    startup_errors(folder,game)
    program = ROOT/f"dist/sdl/sf{game}/emulatesdl"
    recorder = ROOT/f"build/test-record{game}"
    db = folder/f"sf{game}.sqlite3"

    def invoke(binary, args, keys=None, fail=False):
        cmd = [binary,"--save-dir",folder,*args]
        result = run(cmd, cwd=ROOT, env=ENV, input=keys, capture_output=True, timeout=140)
        log = result.stderr.decode(errors="replace")
        assert bool(result.returncode) == fail, (cmd,log[-800:])
        return log

    def record(name, keys, *args):
        path = folder/f"{name}.sfr"
        assert "Recorded through" in invoke(recorder,["--record",path,*args],keys)
        return path

    def verify(path):
        before = sha256(db.read_bytes()).digest()
        assert "Playback verified" in invoke(program,["--playback",path])
        assert sha256(db.read_bytes()).digest() == before

    script = "sf1-port-save.keys" if game == 1 else "sf2-burst.keys"
    fresh = record("fresh",(ROOT/"tests"/script).read_bytes(),"--new")
    assert fresh.read_text().startswith(f"SFR1 {game} 1 0 1\n")
    assert len(rows(db)) == 1
    verify(fresh)
    # Resume with the first generation, cancel a held key on focus loss
    # and save again. Preserve the order of multiple events within a tick.
    if game == 1:
        keys = (ROOT/"tests/sf1-port-save.keys").read_text().split("14500")[0]
        keys += "24001 333\n24040 999\n24040 -333\n28000 27\n34000 49\n41000 32\n"
    else:
        keys = (ROOT/"tests/sf2.keys").read_text().replace("7500 333\n8500 333",
                    "15001 333\n15040 999\n15040 -333")
    resumed = record("resume",keys.encode(),"--dev")
    assert resumed.read_text().startswith(f"SFR1 {game} 1 1 2\n")
    assert len(rows(db)) == 2
    verify(resumed)
    legacy = folder/"legacy.sfr"
    legacy.write_bytes(resumed.read_bytes().replace(b"1 1 2\n", b"1 1 0\n", 1))
    assert "diverged at 0 ms" in invoke(program,["--playback",legacy],fail=True)
    before = resumed.read_bytes()
    invoke(recorder,["--record",resumed],fail=True)
    assert resumed.read_bytes() == before
    damaged = folder/"bad.sfr"
    damaged.write_bytes(before.replace(b"0 state ",b"0 state f",1))
    assert "diverged at 0 ms" in invoke(program,["--playback",damaged],fail=True)
    damaged.write_bytes(before.split(b"1000 state")[0])
    assert "Incomplete recording" in invoke(program,["--playback",damaged],fail=True)
    closed = record("close",b"111 0\n","--new","--standard-credits")
    verify(closed)
    print(f"SF{game} fresh, older generation, same-tick input, window close and recording errors passed.",flush=True)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    for game in (1,2):
        with TemporaryDirectory(dir=ROOT/"build") as tmp:
            exercise(Path(tmp),game)
