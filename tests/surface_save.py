"""Exercise a landed SF2 bridge save on a private copy of a slot database."""
import argparse
from contextlib import closing
from itertools import groupby
from pathlib import Path
from statistics import median
import struct
import shutil
import sqlite3
import subprocess
from tempfile import TemporaryDirectory

from dos_saves import dos_save, check_resave
from replay import identity, ASSETS
from saves import ROOT, ENV, play, rows


def samples(log):
    return [dict(x.split("=") for x in line.split()[3:])
            for line in log.splitlines() if " surface x=" in line]


def revolution(samples):
    assert len(samples) >= 49
    for (phase,t),(nxt,u) in zip(samples,samples[1:]):
        assert nxt == (phase+1)%48 and 0 < u-t < 2000, (phase,t,nxt,u)
    return samples[48][1]-samples[0][1]


def compare_rotation(data,log):
    dos = [(phase,hi*65536+lo) for phase,hi,lo in struct.iter_unpack("<3H",data)]
    measured = revolution(dos)
    # ASCEND also increments WDBCC. Start at the first matching phase
    # from ROTATE and collapse duplicate writes from overlay reloads.
    sdl = []
    for line in log.splitlines():
        if " rotation " not in line:
            continue
        _,ms,_,phase = line.split()
        phase = int(phase)
        if (not sdl and phase == dos[0][0]) or (sdl and sdl[-1][0] != phase):
            sdl.append((phase,int(ms)))
    elapsed = revolution(sdl)
    print(f"48 orbital phases from {dos[0][0]}, DOS {measured} ms, SDL {elapsed} ms")
    assert abs(elapsed-measured) <= measured*0.05


def actors(media,log,creatures=False):
    b = media/"STAR2B.COM"
    image = bytearray(b.read_bytes())
    base = 0x8aeb0 - 256000 - 0xe470
    # Interpose before @INST-C in 1SIMULATE. This idle-only run
    # borrows the body of DO.WEAPONS, which must never be selected.
    assert image[base+0xef16:base+0xef1a] == bytes.fromhex("2275 c4ee")
    image[base+0xef16:base+0xef18] = bytes.fromhex("d2f0")
    sample = [0x2a98,0xc38,0x6127,0xbae,0x5bc3,0xbae,0x74bb,0xbae,
              0x74c9,0xbae,0x7522,0x5c41,0xbae,0x5ff2,0xbae]
    cfa = 0xf0d4 + 2*len(sample) + 6
    sample += [cfa,0x7522,0x1690,cfa+2]
    code = struct.pack("<"+"H"*len(sample),*sample)
    code += bytes.fromhex("89e2 b91200 bb0100 b440 cd21 83c412 ad 89c3 ff27")
    assert 0xf0d4+len(code) <= 0xf113
    image[base+0xf0d4:base+0xf0d4+len(code)] = code
    b.write_bytes(image)
    events = ", , , , space , space " + ", "*14 + "space , down , space " + ", "*30 + "esc , , , , 7 , , , , space"
    if creatures:
        events = ", , , , space , space " + ", "*35 + "esc , , , , 7 , , , , space"
    data = capture(media,events,"creatures" if creatures else "actors")
    compare_actors(data,log,creatures)


def compare_actors(data,log,creatures):
    # Match dispatch order independently of guest clock origin and weather.
    dos = [(hi*65536+lo,cl,x,y,index,local)
           for hour,storm,cl,y,x,local,index,hi,lo in struct.iter_unpack("<9H",data)]
    sdl = []
    for line in log.splitlines():
        if " actor " in line:
            fields = dict(item.split("=") for item in line.split()[3:])
            sdl.append((int(line.split()[1]), *(int(fields[k]) for k in
                                                ("class","x","y","index","local"))))
    count = 60 if creatures else 20
    assert min(len(dos),len(sdl)) >= count, (len(dos),len(sdl))
    for i,(a,b) in enumerate(zip(dos[:count],sdl)):
        assert a[1:] == b[1:], (i,a,b)

    def interval(events):
        events = events[:count]
        if creatures:
            turns = [t for t,cl,x,y,index,local in events if cl == 68 and index == 9]
            assert len(turns) >= 4
            return median(b-a for a,b in zip(turns,turns[1:]))
        return median(b[0]-a[0] for a,b in zip(events,events[1:]) if a[1] == 21)

    reference,elapsed = interval(dos),interval(sdl)
    print(f"{count} matching dispatches, median interval DOS {reference} ms, SDL {elapsed} ms")
    assert abs(elapsed-reference) <= reference*0.10


def orbit(media,log):
    b = media/"STAR2B.COM"
    image = bytearray(b.read_bytes())
    p = 0x802d0 - 256000 + 0xf37b - 0xdb20
    assert image[p:p+6] == bytes.fromhex("1ef2 1ee6 9016")
    # After WF220 increments the phase, sample TIME 2@ and WDBCC @.
    # Write six bytes to redirected stdout before the original render.
    # Use the unused tail of the disposable ORBIT overlay.
    code = struct.pack("<9H",0xf21e,0x2a98,0xc38,0xdbca,0xbae,
                       0xf38b,0xe61e,0x1690,0xf38d)
    code += bytes.fromhex("89e2 b90600 bb0100 b440 cd21 83c406 ad 89c3 ff27")
    image[p:p+len(code)] = code
    b.write_bytes(image)
    events = ", , , , space , space " + ", "*14 + "space , space , right " + ", "*43 + "esc , , , , 7 , , , , space"
    compare_rotation(capture(media,events,"rotation"),log)


def capture(media,events,label):
    cmd = ["dosbox-staging","--noprimaryconf","--nolocalconf","--set","output=texture",
           "--set","cpu_cycles=3000","--set","core=normal","-c","mount c .","-c","c:",
           "-c","autotype -w 1 -p 0.5 "+events,"-c","STARFLT2 VGA >ROT.BIN","-c","exit"]
    with (ROOT/f"build/{label}-dos.log").open("w") as out:
        subprocess.run(cmd,cwd=media,env=dict(ENV,SDL_AUDIO_DRIVER="dummy",SDL_VIDEO_DRIVER="dummy"),
                       stdout=out,stderr=subprocess.STDOUT,check=True,timeout=89)
    data = (media/"ROT.BIN").read_bytes()
    (ROOT/f"build/{label}-dos.bin").write_bytes(data)
    return data


def surface(source,slot,generation,move,rotate,life,creatures):
    before = identity(2)
    with TemporaryDirectory(dir=ROOT/"build") as tmp:
        folder = Path(tmp)
        db = folder/"replay-sf2.sqlite3"
        with closing(sqlite3.connect(source.resolve().as_uri()+"?mode=ro",uri=True)) as src, \
             closing(sqlite3.connect(db)) as dst:
            src.backup(dst)
        if life or creatures:
            ENV["SF_SURFACE_TRACE"] = "1"
        label = "rotation" if rotate else "surface-move" if move else "surface"
        if creatures:
            label = "creatures"
        log,_ = play(folder,2,f"sf2-{label}.keys","--slot",str(slot),"--generation",str(generation))
        (ROOT/f"build/{label}-start.trace").write_text(log)
        latest = rows(db,slot)[-1]
        assert latest[1] == generation
        if not rotate:
            assert "key=f1ff cleanup=f4f2" in log
        media = folder/"starflt2-in"
        media.mkdir()
        for row in before:
            name = row.split()[1]
            dirs = ("","gog","exodos","tdc") if name in ASSETS.split() else ("",)
            src = ROOT/media.name
            shutil.copyfile(next(src/d/name for d in dirs if (src/d/name).is_file()),media/name)
        disks = [media/"STAR2A.COM",media/"STAR2B.COM"]
        pair = next(row for row in rows(db,slot) if row[0] == generation) if rotate or life else latest
        for disk,data in zip(disks,pair[2:4]):
            disk.write_bytes(data)
        if creatures:
            keys = folder/"watch.keys"
            keys.write_text("5000 32\n6000 32\n39000 27\n44000 50\n49000 32\n51500 32\n")
            watch,_ = play(folder,2,keys,"--slot",str(slot),"--generation",str(latest[0]))
            (ROOT/"build/creatures-return.trace").write_text(watch)
            actors(media,watch,True)
            assert identity(2)==before
            return
        if rotate or life:
            (orbit if rotate else actors)(media,log)
            assert identity(2)==before
            return
        dos_save(media,disks,2,label)
        keys = folder/"return.keys"
        keys.write_text("5000 32\n6000 32\n21000 331\n24000 27\n28000 50\n32500 32\n34500 32\n")
        result = subprocess.run([ROOT/"dist/sdl/sf2/emulatesdl","--replay",keys],
                                cwd=folder,env=ENV,capture_output=True,timeout=90)
        trace = result.stderr.decode(errors="replace")
        (ROOT/f"build/{label}-return.trace").write_text(trace)
        assert result.returncode == 0,trace[-500:]
        check_resave(2,trace)
        callback = "key=f499 cleanup=f46d" if move else "key=f1ff cleanup=f4f2"
        assert callback in log and callback in trace and "resume si=f360" in trace
        old,loaded = samples(log),samples(trace)
        for sequence in (old,loaded):
            assert all(int(row["period"],16) == 10000 for row in sequence)
            # Hour and weather writes can straddle a 250 ms sample.
            settled = [list(group)[-1] for _,group in groupby(sequence,lambda row:row["hour"])]
            assert len(settled) >= 2
            for a,b in zip(settled,settled[1:]):
                assert (int(a["hour"])+1)%24 == int(b["hour"])
                assert int(b["last"],16)-int(a["last"],16) > 10000
                if int(a["storm"]) > 1:
                    assert int(a["storm"])-1 == int(b["storm"])
        print(f'Storm counters {old[-1]["storm"]}, {loaded[0]["storm"]}, {loaded[-1]["storm"]}')
        field = "x" if move else "cursor"
        assert int(old[-1][field]) == int(old[0][field])+1
        assert int(loaded[0][field]) == int(old[-1][field])+1
        assert loaded[-1][field] == old[-1][field]
        assert old[-1]["y"] == loaded[0]["y"] == loaded[-1]["y"]
        assert identity(2)==before
        print("SF2 SDL surface -> DOS -> SDL resaved")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("database",type=Path)
    parser.add_argument("--generation",required=True,type=int)
    parser.add_argument("--slot",type=int,default=1)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--move",action="store_true")
    mode.add_argument("--rotate",action="store_true")
    mode.add_argument("--actors",action="store_true")
    mode.add_argument("--creatures",action="store_true")
    args = parser.parse_args()
    surface(args.database,args.slot,args.generation,args.move,args.rotate,args.actors,args.creatures)
