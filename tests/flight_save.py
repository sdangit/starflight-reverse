"""Run the SF1 outbound route from a read-only copy of the speedrun save."""
import argparse
from contextlib import closing
from pathlib import Path
import re
import shutil
import sqlite3
from statistics import median
import struct
import subprocess
from tempfile import TemporaryDirectory

from dos_saves import dos_save, check_resave
from dos_timing import flux_probe
from replay import identity
from saves import ROOT, ENV, play, rows


def coords(trace):
    return [(int(x),int(y)) for x,y in re.findall(r'interstellar x=(\d+) y=(\d+)',trace)]


def surface_hold(folder,db,slot,args):
    # First fly from the same Navigator save used for the DOS export.
    flight,_ = play(folder,1,"sf1-flight-hold.keys",*args)
    (ROOT/"build/sf1-flight-hold.trace").write_text(flight)
    times = [int(t) for t in re.findall(r"replay (\d+) consume 336",flight)]
    assert times[0] >= 25500 and times[-1] < 38500
    assert len(re.findall(r"flight ctx=2 step=",flight)) == 23
    assert abs(times[22]-times[0]-1264) < 90
    assert "flight ctx=2 step=12 x=65508 y=65134" in flight
    # DOS consumed 219 interstellar inputs in the remaining ten seconds.
    assert abs((len(times)-23)-219) <= 15
    assert len(set(coords(flight)[-5:])) == 1
    print(f"SF1 last system input at +{times[22]-times[0]} ms, {len(times)-23} interstellar inputs")
    # Reopen the original generation, land, disembark and save.
    landing,_ = play(folder,1,"sf1-land-tv.keys",*args)
    assert "surface x=1152 y=480" in landing and "ctx=0 key=f077" in landing
    saved = rows(db,slot)[-1]
    assert saved[1] == int(args[-1])
    trace,_ = play(folder,1,"sf1-tv-hold.keys","--slot",str(slot),"--generation",str(saved[0]))
    (ROOT/"build/sf1-tv-hold.trace").write_text(trace)
    assert "ctx=0 key=f3a7" in trace
    steps = [int(t) for t in re.findall(r"replay (\d+) consume 328",trace)]
    assert steps[0] >= 30000 and steps[-1] < 36500
    period = median(b-a for a,b in zip(steps[1:],steps[2:]))
    assert abs(period-110) < 10 and abs(len(steps)-51) <= 3
    assert f"39000 surface x=1152 y={480+len(steps)} " in trace
    check_resave(1,trace)
    print(f"SF1 terrain vehicle {len(steps)} steps in 6.5 s, median {period} ms")


def run(source,slot,generation,timing,combat,surface):
    before = identity(1)
    with TemporaryDirectory(dir=ROOT/"build") as tmp:
        folder = Path(tmp)
        db = folder/"replay-sf1.sqlite3"
        with closing(sqlite3.connect(source.resolve().as_uri()+"?mode=ro",uri=True)) as src, \
             closing(sqlite3.connect(db)) as dst:
            src.backup(dst)
        args = ["--slot",str(slot),"--generation",str(generation)]
        if surface:
            surface_hold(folder,db,slot,args)
            assert identity(1)==before
            return
        label = "combat" if combat else "flux"
        if combat:
            log,_ = play(folder,1,"sf1-combat.keys",*args)
            (ROOT/"build/combat-start.trace").write_text(log)
            assert "ctx=4 key=f3bc cleanup=f352" in log
            assert "combat x=0 y=0 vessels=2" in log
        else:
            log,_ = play(folder,1,"sf1-flux.keys",*args)
            (ROOT/"build/flux-start.trace").write_text(log)
            start,finish = [int(t) for t in re.findall(r"replay (\d+) audio gate [01]",log)
                            if 36000 <= int(t) < 38000]
            right = int(re.search(r"replay (\d+) consume 333",log)[1])
            assert finish-start == 779 and 38000 <= right < 38020
            # Same route as the DOS held-key probe. Catch a fast polling loop
            # resetting KEYINC, or a host repeat backlog after release.
            inputs = [int(t) for t in re.findall(r"replay (\d+) consume 336",log)]
            moves = [int(step) for step in re.findall(r"flight ctx=2 step=(\d+)",log)]
            assert moves[-36:] == [1] + list(range(1,13)) + [12]*23
            assert abs(inputs[35]-inputs[0]-1698) < 90
            assert 34000 < inputs[-1] < 34480
            assert abs(inputs[-1]-inputs[36]-170*46.6) < 500
            assert coords(log)[-1] == (989,1012)
            print(f"SDL flux {start}..{finish} ms, Right accepted at {right} ms",flush=True)
            pre,_ = play(folder,1,"sf1-preflux.keys",*args)
            assert coords(pre)[-1] == (1028,1145) and "starfield" not in pre
        pair = rows(db,slot)[-1]
        assert pair[1] == generation
        media = folder/"starflt1-in"
        media.mkdir()
        shutil.copyfile(ROOT/media.name/"STARFLT.COM",media/"STARFLT.COM")
        disks = [media/"STARA.COM",media/"STARB.COM"]
        for disk,data in zip(disks,pair[2:4]):
            disk.write_bytes(data)
        if timing:
            flux_probe(media,1,True)
            events = "5 enter , space , space , space " + ", "*14 + "left"
            cmd = ["dosbox-staging","--noprimaryconf","--nolocalconf","--set","output=texture",
                   "--set","cpu_cycles=3000","--set","core=normal","-c","mount c .","-c","c:",
                   "-c","autotype -w 1 -p 0.5 "+events,"-c","STARFLT.COM >TIME.BIN","-c","exit"]
            subprocess.run(cmd,cwd=media,env=dict(ENV,SDL_AUDIO_DRIVER="dummy",SDL_VIDEO_DRIVER="dummy"),
                           capture_output=True,check=True,timeout=55)
            h2,l2,h1,l1 = struct.unpack("<4H",(media/"TIME.BIN").read_bytes())
            elapsed = (h2-h1)*65536 + l2-l1
            print(f"DOS flux {elapsed} ms")
            assert abs(elapsed-(finish-start)) < 60
        else:
            dos_save(media,disks,1,label)
            keys = folder/"return.keys"
            keys.write_text("1200 53\n1600 32\n5000 32\n8500 32\n12000 32\n28000 333\n31000 27\n38000 49\n46000 32\n")
            result = subprocess.run([ROOT/"dist/sdl/sf1/emulatesdl","--replay",keys],
                                    cwd=folder,env=ENV,capture_output=True,timeout=90)
            trace = result.stderr.decode(errors="replace")
            (ROOT/f"build/{label}-return.trace").write_text(trace)
            assert result.returncode == 0,trace[-500:]
            check_resave(1,trace)
            if combat:
                assert "ctx=4 key=f3bc cleanup=f352" in trace
                assert " consume 333" in trace
                assert "resume si=4a56 bp=f784" in trace
                prior,after = trace.split(" consume 333")
                assert "combat x=0 y=0 vessels=2" in prior
                assert "combat x=1 y=0 vessels=2" in after
                print("Active combat restored, moved and resaved")
            else:
                arrival = coords(trace)[0]
                assert "resume si=4a56 bp=f78a" in trace
                assert " consume 333" in trace
                # JMPSHP picks a random exit direction. A Right tap
                # from west of the node can send us straight back.
                if "starfield" in trace:
                    # A later guest move can cross back before the save.
                    # Check the exit after each actual 150 frames and final clear.
                    jumps = re.findall(r"replay \d+ starfield [0-9a-f]+", trace)
                    assert len(jumps) in (151,302)
                    for i in range(0,len(jumps),151):
                        after = trace.split(jumps[i+150],1)[1]
                        x,y = coords(after)[0]
                        cx,cy = (1024,1144) if i == 0 else (984,1016)
                        assert max(abs(x-cx),abs(y-cy)) == 4
                else:
                    assert coords(trace)[-1] != arrival
                assert max(abs(arrival[0]-984),abs(arrival[1]-1016)) == 4
                print("DOS exit near 123,126 restored at",arrival)
        assert identity(1)==before


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("database",type=Path)
    parser.add_argument("--generation",required=True,type=int)
    parser.add_argument("--slot",type=int,default=1)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--timing",action="store_true")
    mode.add_argument("--combat",action="store_true")
    mode.add_argument("--surface",action="store_true",help="Use the Navigator save at 192,152")
    args = parser.parse_args()
    run(args.database,args.slot,args.generation,args.timing,args.combat,args.surface)
