"""Check SDL -> DOS -> SDL continuations on disposable media."""
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
import shutil
import subprocess
import time
import argparse
from struct import unpack_from
from save_audit import RANGES

from replay import ASSETS, identity
from saves import ENV, ROOT, check, play, rows, launch_bridge, buy_pods


def check_resave(game, trace):
    # Ignore earlier writes during restoration and movement.
    choice = " consume 49\n" if game == 1 else " consume 50\n"
    assert choice in trace
    tail = trace.rsplit(choice, 1)[1]
    writes = [line.split()[3:6] for line in tail.splitlines() if " write " in line]
    if game == 1:
        # The fourth A block holds the save checksum and resume flag.
        assert ["STARA.COM", "3072", "1024"] in writes
        assert "stop exit" in tail
    else:
        for name, size in (("LASTSAVE.SVA",256000), ("LASTSAVE.SVB",362496)):
            actual = [(int(pos),int(n)) for disk,pos,n in writes if disk == name]
            assert actual == [(pos,1024) for pos in range(0,size,1024)], name
        assert "stop saved" in tail


def dos_save(media, disks, game, label, bridge=False, burst=False):
    # Move the walker or select the next officer, then Save & Quit.
    # Commas wait one second even at half-second key spacing.
    events = ("5 enter , space , space , space , space".split() if game == 1
              else ["space"]*12)
    if label in ("surface","surface-move","gorzek"):
        # Fresh SF2 startup, as in the launch timing fixture.
        events = ", , , , space , space".split()
    if (bridge or label in ("flux","combat")) and game == 1:
        # A fourth Space activates Maneuver on the restored bridge.
        events = events[:-2]
    events += [","]*14 + ["left" if label == "flux" else "down" if bridge else "right",",",",","esc"] + [","]*4 + [str(game)]
    events += [","]*7 + ["a","b","c","d"]
    interval = 0.5
    if burst:
        interval = 0.04
        # At -p .04 each comma and each key take about 80 ms.
        intro = (["5","enter"] + ([","]*26+["space"])*4 if game == 1
                 else ([","]*11+["space"])*7)
        events = intro + [","]*140 + ["right"]*4 + [","]*40 + ["esc"]
        events += [","]*55 + [str(game)] + [","]*85 + ["a","b","c","d"]
    cmd = ["dosbox-staging","--noprimaryconf","--nolocalconf","--set","output=texture",
           "--set","cpu_cycles=3000","--set","core=normal","-c","mount c .","-c","c:",
           "-c",f"autotype -w 1 -p {interval} " + " ".join(events),
           "-c","STARFLT.COM" if game == 1 else "STARFLT2 VGA","-c","exit"]
    log = ROOT / f"build/dos-{label}-sf{game}.log"
    with log.open("w") as out:
        with subprocess.Popen(cmd,cwd=media,env=dict(ENV,SDL_VIDEO_DRIVER="dummy",SDL_AUDIO_DRIVER="dummy"),
                              stdout=out,stderr=subprocess.STDOUT) as dos:
            try:
                if game == 1:
                    assert dos.wait(timeout=55) == 0
                else:
                    # DOS creates both LASTSAVE files before its final key wait.
                    # Verify full copies against the working files, then end
                    # only this disposable process if still awaiting a key.
                    copies = [media/f"LASTSAVE.SV{x}" for x in "AB"]
                    deadline = time.monotonic()+55
                    while time.monotonic() < deadline:
                        if all(x.is_file() and x.read_bytes()==y.read_bytes()
                               for x,y in zip(copies, disks)):
                            break
                        if dos.poll() is not None:
                            raise RuntimeError("DOS exited before both copies matched")
                        time.sleep(.1)
                    else:
                        raise RuntimeError([(p.name,p.stat().st_size) for p in media.iterdir()])
            finally:
                if dos.poll() is None:
                    dos.terminate()
                    dos.wait(timeout=5)
    if game == 2:
        for disk, letter in zip(disks,"AB"):
            shutil.copyfile(media/f"LASTSAVE.SV{letter}",disk)


def compare(game, burst=False, bridge=False, purchase=False):
    balance = 8999000 if purchase else (12000 if game == 1 else 25000)
    label = "bridge" if bridge else "save"
    if purchase or burst:
        label = "purchase" if purchase else "burst"
    before = identity(game)
    with TemporaryDirectory(dir=ROOT / "build") as temp:
        folder = Path(temp)
        media = folder / f"starflt{game}-in"
        if bridge:
            start, resume, registers, controls, frames = launch_bridge(folder,game)
            original, = rows(folder/f"replay-sf{game}.sqlite3",4)
            keys = folder/"return.keys"
            keys.write_text(resume.read_text().replace(" 336"," 328"))
        else:
            media.mkdir()
            keys = "sf1-options.keys" if game == 1 else "sf2.keys"
            if purchase:
                buy_pods(folder)
            else:
                play(folder, game, keys)
            original, = rows(folder / f"replay-sf{game}.sqlite3")
            check(game, original, balance)
            source = ROOT / media.name
            for row in before:
                name = row.split()[1]
                dirs = ("","gog","exodos","tdc") if name in ASSETS.split() else ("",)
                path = next(source/d/name for d in dirs if (source/d/name).is_file())
                shutil.copyfile(path, media/name)
        disks = [media / f"STAR{'2' if game == 2 else ''}{letter}.COM" for letter in "AB"]
        for disk, payload in zip(disks, original[2:4]):
            disk.write_bytes(payload)
        dos_save(media, disks, game, label, bridge, burst)
        a,b = (disk.read_bytes() for disk in disks)
        assert a != original[2]
        if bridge:
            assert a[4088] == 1 and unpack_from("<H",a,4086)[0] == sum(
                sum(a[i:j]) for i,j in RANGES[game]) % 65536
            bank = 0x96fb if game == 1 else 0x2279a
            assert b[bank:bank+8] == original[3][bank:bank+8]
        else:
            check(game,(0,0,a,b,sha256(a).hexdigest(),sha256(b).hexdigest()),balance)
            if purchase:
                assert unpack_from("<H",b,0x9af0+0x1f)[0] == 3
        # Run only this locally produced DOS pair in the RAM-only replay.
        result = subprocess.run([ROOT/f"dist/sdl/sf{game}/emulatesdl","--replay",ROOT/"tests"/keys],
                                cwd=folder,env=ENV,capture_output=True,timeout=60)
        trace = result.stderr.decode(errors="replace")
        (ROOT/f"build/dos-{label}-sf{game}.trace").write_text(trace)
        assert result.returncode == 0, trace[-600:]
        check_resave(game, trace)
        if bridge:
            assert "resume "+registers in trace
            def frame(log):
                return [line.split()[-1] for line in log.splitlines() if controls in line][-1]
            loaded, moved = trace.split(" consume 328")
            actual = frame(start),frame(loaded),frame(moved)
            assert actual == tuple("frame="+x for x in (frames[0],frames[1],frames[0])),actual
            assert identity(game) == before
            print(f"SF{game} SDL -> DOSBox 3000 -> SDL, changed officer and back, {actual}")
            return
        # The saved overlay can lag the resumed walker. Measure the final
        # visible pose after the known SDL steps on either side of DOS.
        pose = [line.split()[3:6] for line in trace.splitlines() if " walker " in line][-1]
        base, y = (16+6*6,99) if game == 1 else (6+4*6,82)
        if purchase:
            base, y = 94,52
        strides, remainder = divmod(int(pose[0])-base,6)
        assert pose[1:] == [str(y),"slot=0"] and not remainder, pose
        assert strides in (range(2,5) if burst else (1,)), strides
        expected = f"{strides} DOS strides, walker " + " ".join(pose)
        assert identity(game) == before
        print(f"SF{game} SDL -> DOSBox 3000 -> SDL, resaved after movement, {expected}")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--burst", action="store_true")
    mode.add_argument("--bridge", action="store_true")
    mode.add_argument("--purchase", action="store_true")
    parser.add_argument("game", nargs="?", type=int, choices=(1,2))
    args = parser.parse_args()
    if args.purchase and args.game == 2:
        parser.error("The cargo pod purchase fixture requires SF1")
    games = (args.game,) if args.game else (1,) if args.purchase else (1,2)
    for game in games:
        compare(game, args.burst, args.bridge, args.purchase)
