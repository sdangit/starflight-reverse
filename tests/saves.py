"""Cold boot and interruption checks. No access to live slots."""
from contextlib import closing
from hashlib import sha256
import os
from pathlib import Path
import shutil
import sqlite3
from struct import unpack_from
import subprocess
import sys
from tempfile import TemporaryDirectory

from replay import ASSETS, identity, launch_disk
from save_audit import RANGES
from start_state import inspect

ROOT = Path(__file__).resolve().parents[1]
ENV = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software", SDL_AUDIODRIVER="dummy")
FAULT = ROOT / "build/test-save-fault"


def play(folder, game, keys, *args, fails=False, cwd=ROOT):
    program = ROOT / f"dist/sdl/sf{game}/emulatesdl"
    cmd = [program, "--save-dir", folder]
    if keys:
        cmd += ["--replay", ROOT / "tests" / keys]
    result = subprocess.run(cmd + list(args), env=ENV, cwd=cwd, capture_output=True, timeout=120)
    log = result.stderr.decode(errors="replace")
    if result.returncode != int(fails):
        raise AssertionError((cmd, result.returncode, log[-1100:]))
    return log, result.stdout


def rows(db, slot=1):
    with closing(sqlite3.connect(db)) as c:
        return c.execute("SELECT id,parent,a,b,sha_a,sha_b FROM generations WHERE slot=? ORDER BY id",
                         (slot,)).fetchall()


def check(game, row, balance):
    _, _, a, b, ha, hb = row
    assert (len(a), len(b)) == (256000, 362496)
    assert (ha, hb) == (sha256(a).hexdigest(), sha256(b).hexdigest())
    assert a[4088] == 1
    assert unpack_from("<H", a, 4086)[0] == sum(sum(a[i:j]) for i, j in RANGES[game]) % 65536
    info = inspect(game, a, b)
    assert info["master"] == info["balance"] == balance, info
    return info


def endgame(folder):
    # Only the test binary skips to the bank transaction. Every restore
    # and evaluation runs the normal SDL executable.
    db = folder/"replay-sf1.sqlite3"
    args = ["--slot","6"]
    subprocess.run([ROOT/"build/test-endgame","--save-dir",folder,*args,
                    "--replay",ROOT/"tests/sf1-port-save.keys"],cwd=ROOT,env=ENV,
                   check=True,capture_output=True,timeout=30)
    def verify(row, pending):
        check(1,row,512000)
        def cell(addr):
            return unpack_from("<H",row[2],62464+addr-0x3a48)[0]
        assert (cell(0x567c),cell(0x5c53)) == (42,pending)
    first, = rows(db,6)
    verify(first,1)
    for expected in (1,0):
        log, output = play(folder,1,"sf1-evaluate.keys",*args)
        assert b"EVALUATION" in output and "resume si=4a56" in log
        assert output.count(b"COMPLETION OF MISSION") == expected
        assert output.count(b"500,000") == expected
        verify(rows(db,6)[-1],0)
    assert [r[:2] for r in rows(db,6)] == [(1,0),(2,1),(3,2)]
    print("SF1 departure award saved, Evaluations displayed once across two cold loads.")


def walker_restore(folder):
    # The saved display includes the walker. The hidden page must still
    # contain the background for erasing it on the first post-load step.
    play(folder, 1, "sf1-port-save.keys", "--slot", "5")
    for arrow in (333, 336):
        def walk(script):
            keys = folder / "walk.keys"
            keys.write_text((ROOT/"tests"/script).read_text().replace("333", str(arrow)))
            log, _ = play(folder, 1, keys, "--slot", "5", *(
                ["--new"] if script == "sf1.keys" else []))
            frames = {int(row.split()[1]): row.split()[-1] for row in log.splitlines()
                      if row.startswith("replay ") and " state " in row}
            # Two adjacent copyright/version rows, followed by the mode menu.
            assert frames[250] == "frame=adb476f1" and frames[750] == "frame=0e6b0521"
            return frames
        original = walk("sf1.keys")
        restored = walk("sf1-port-load.keys")
        frames = [original[t] for t in (12500,13500,14500)]
        loaded = [restored[t] for t in (23500,24500,25500)]
        assert len(set(frames)) == 3 and frames == loaded, (arrow, frames, loaded)
    assert len(rows(folder/"replay-sf1.sqlite3",5)) == 1
    print("SF1 reloaded walker frames match uninterrupted play before and after two horizontal or vertical steps.")


def buy_pods(folder):
    shop = folder / "shop.keys"
    shop.write_text((ROOT / "tests/sf1-config.keys").read_text().replace("42000 57","42000 49\n50000 32"))
    play(folder, 1, shop, "--dev")


def sf1(folder):
    db = folder / "replay-sf1.sqlite3"
    buy_pods(folder)
    first, = rows(db)
    assert first[:2] == (1, 0)
    check(1, first, 8999000)
    log, _ = play(folder, 1, "sf1-options.keys")
    assert "resume si=4a56 bp=f7b4" in log and "walker 94 52 slot=0" in log
    original, second = rows(db)
    assert first == original and second[:2] == (2, 1)
    check(1, second, 8999000)
    for row in (first, second):
        assert unpack_from("<H", row[3], 0x9af0+0x1f)[0] == 3
    play(folder, 1, "sf1.keys", "--new")
    assert rows(db) == [first, second]
    play(folder, 1, "sf1-options.keys", "--new")
    third = rows(db)[-1]
    assert third[:2] == (3, 0)
    check(1, third, 12000)
    play(folder, 1, "sf1-options.keys", "--slot", "2", "--dev")
    check(1, rows(db, 2)[0], 9000000)
    # Swap a full B image and its digest. Individually valid files from
    # different generations must still fail the binding check.
    with closing(sqlite3.connect(db)) as c:
        c.execute("UPDATE generations SET b=?,sha_b=? WHERE slot=1 AND id=3",(first[3],first[5]))
        c.commit()
    err, _ = play(folder, 1, "sf1.keys", fails=True)
    assert "Cannot validate" in err
    err, _ = play(folder, 1, "sf1.keys", "--generation", "99", fails=True)
    assert "Cannot validate" in err
    # Listing uses the interactive database name. Exercise it on a copy.
    shutil.copyfile(db, folder / "sf1.sqlite3")
    _, listing = play(folder, 1, None, "--list-saves")
    assert b"* generation 3" in listing and listing.count(b"verified") == 2 and b"INVALID" in listing
    play(folder, 1, "sf1-options.keys", "--generation", "1")
    assert rows(db)[-1][:2] == (4, 1)
    play(folder, 1, "sf1-options.keys", "--generation", "1", "--dev")
    check(1, rows(db)[-1], 9000000)
    assert rows(db)[0] == first
    print("SF1 bought two pods, resumed at 4a56, moved and resaved with 8,999,000 credits. "
          "Slot isolation, new game, unsaved exit, mixed pair rejection and recovery passed.")


def sf2(folder):
    db = folder / "replay-sf2.sqlite3"
    log, _ = play(folder, 2, "sf2-resave.keys")
    assert log.count("Saved SF2 slot") == 2
    one, two = rows(db)
    assert check(2, one, 25000)["port_x"] == 18
    assert check(2, two, 25000)["port_x"] == 24
    for generation, bp, x in ((2, "f7b0", 36), (1, "f7b2", 30)):
        args = [] if generation == 2 else ["--generation", "1"]
        log, _ = play(folder, 2, "sf2.keys", *args)
        assert f"resume si=f360 bp={bp}" in log and f"walker {x} 82 slot=0" in log
        saved = rows(db)
        assert saved[:2] == [one, two] and saved[-1][1] == generation
        assert check(2, saved[-1], 25000)["port_x"] == x
    play(folder, 2, "sf2.keys", "--dev", "--generation", "1")
    check(2, rows(db)[-1], 9000000)
    assert rows(db)[0] == one
    play(folder, 2, "sf2.keys", "--new", "--dev", "--slot", "3")
    check(2, rows(db, 3)[0], 9000000)
    unsaved = folder / "quit.keys"
    route = (ROOT/"tests/sf2-resave.keys").read_text().split("40000 50")[0]
    unsaved.write_text(route + "40000 55\n")
    log, _ = play(folder, 2, unsaved, "--slot", "2")
    assert "walker 24 82 slot=0" in log and "stop exit" in log
    archived, = rows(db, 2)
    assert archived[2:] == one[2:]
    print("SF2 Save & Resume and Save & Quit both cold-loaded at f360, moved and resaved.")


def launch_bridge(folder, game):
    source = ROOT / f"starflt{game}-in"
    media = folder / source.name
    media.mkdir()
    for row in identity(game):
        name = row.split()[1]
        dirs = ("","gog","exodos","tdc") if name in ASSETS.split() else ("",)
        path = next(source/d/name for d in dirs if (source/d/name).is_file())
        shutil.copyfile(path, media/name)
    disk, b = launch_disk(game, source)
    (media/disk).write_bytes(b)
    launch = folder / "launch.keys"
    resume = folder / "resume.keys"
    keys = (ROOT / f"tests/sf{game}-launch.keys").read_text()
    launch.write_text(keys.replace("85000 57", "83000 49\n89500 32"))
    if game == 1:
        intro, actions = 5, "28000 336\n30000 27\n37000 49\n44000 32\n"
        registers, controls, frames = "si=4a56 bp=f79a", "ov=85c7 ctx=2 key=ef68", ("5c9e3465","9609b1e5")
    else:
        intro, actions = 2, "18000 336\n20500 27\n24000 50\n28000 32\n29500 32\n"
        registers, controls, frames = "si=f360 bp=f792", "ov=8480 ctx=2 key=ee3a", ("4568fdfd","17b290fd")
    resume.write_text("\n".join(keys.splitlines()[:intro]) + "\n" + actions)
    start, _ = play(folder, game, launch, "--slot", "4", cwd=folder)
    return start, resume, registers, controls, frames


def bridge(folder, game):
    start, resume, registers, controls, frames = launch_bridge(folder,game)
    end, _ = play(folder, game, resume, "--slot", "4", cwd=folder)
    assert "resume " + registers in end
    def bridge_frame(trace):
        return [line.split()[-1] for line in trace.splitlines() if controls in line][-1]
    before, after = end.split(" consume 336")
    assert bridge_frame(start) == bridge_frame(before) == "frame="+frames[0]
    assert bridge_frame(after) == "frame="+frames[1]
    pair = rows(folder/f"replay-sf{game}.sqlite3", 4)
    assert [row[:2] for row in pair] == [(1,0),(2,1)]
    print(f"SF{game} bridge resumed with the same frame, changed officer and resaved.")


def faults(folder):
    play(folder, 1, "sf1-options.keys")
    source = folder / "replay-sf1.sqlite3"
    old, = rows(source)
    def attempt(n):
        with TemporaryDirectory(dir=folder) as work:
            db = Path(work) / source.name
            shutil.copyfile(source, db)
            proc = subprocess.run([FAULT, work, str(n)], capture_output=True, timeout=15)
            assert proc.returncode == (73 if n else 0), (n, proc.stderr)
            with closing(sqlite3.connect(db)) as c:
                assert c.execute("PRAGMA integrity_check").fetchone() == ("ok",)
                head, = c.execute("SELECT generation FROM slots").fetchone()
            result = rows(db)
            assert len(result) == head and result[0] == old
            return result, proc.stdout
    complete, stdout = attempt(0)
    assert len(complete) == 2 and complete[1][:2] == (2,1)
    count = int(stdout)
    assert count > 300
    for n in range(1, count+1):
        result, _ = attempt(n)
        assert result in ([old], complete), n
    with subprocess.Popen([FAULT,folder,"wait"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as waiter:
        assert waiter.stdout.readline() == b"mounted\n"
        subprocess.run([FAULT,folder,"0"], capture_output=True, check=True)
        _, err = waiter.communicate(b"x",timeout=10)
        assert waiter.returncode == 1 and b"another session" in err
    assert rows(source) == complete
    print(f"Recovered exactly the old or new pair at {count} crash boundaries. Stale writer rejected.")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    inputs = [ROOT / name for g in (1,2) for line in
              (ROOT / f"docs/media/starflight{g}.sha256").read_text().splitlines()[:3]
              for _,name in [line.split(maxsplit=1)]]
    def hashes():
        return [sha256(p.read_bytes()).hexdigest() for p in inputs if p.exists()]
    before = hashes()
    with TemporaryDirectory(dir=ROOT / "build") as tmp:
        if "--faults" in sys.argv:
            faults(Path(tmp))
        else:
            endgame(Path(tmp))
            walker_restore(Path(tmp))
            sf1(Path(tmp))
            sf2(Path(tmp))
            for game in (1,2):
                bridge(Path(tmp), game)
    assert hashes() == before
