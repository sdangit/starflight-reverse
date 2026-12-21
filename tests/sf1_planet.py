"""Compare SF1 DESCEND and ASCEND using the local Navigator save at 192,152."""
import argparse
from contextlib import closing
from pathlib import Path
import re
import sqlite3
import struct
import subprocess
from tempfile import TemporaryDirectory

from replay import identity
from saves import ENV, ROOT, play, rows


def wrap_calls(com, image, base, sites):
    """Time three balanced ORBIT calls on disposable SF1 or SF2 media."""
    tick = bytes.fromhex("982a 380c")
    code = bytearray()
    for offset,expected in sites:
        assert struct.unpack_from("<H",image,base+offset)[0] == expected
        struct.pack_into("<H",image,base+offset,0x2928+len(code))
        code += bytes.fromhex("4c22")+tick+struct.pack("<HH",expected,0x1690)
    code = code[:-2]+tick
    pc = 0x2928+len(code)
    code += struct.pack("<HH",pc+2,pc+4)+bytes.fromhex("89e2 b91000 bb0100 b440 cd21 cd20")
    assert len(code) <= 62
    com[0x2828:0x2828+len(code)] = code


def measure_dos(media, pair, up):
    # Wrap three balanced ORBIT-OV calls with TIME 2@. The wrappers fit
    # in the unused LIST body of a disposable STARFLT.COM. The guest
    # restores the resident C3xx callers from STARA, so instrument the
    # overlay itself. The last wrapper writes four times and terminates.
    a, b = pair
    com = bytearray((ROOT/"starflt1-in/STARFLT.COM").read_bytes())
    base = 0x81860 - len(a) - 0xdb70
    image = bytearray(b)
    sites = ([(0xf387,0xf244),(0xf389,0xf2b2),(0xf38b,0xf312)] if up else
             [(0xf1b7,0xa528),(0xf211,0xeecf),(0xf240,0xf19b)])
    wrap_calls(com, image, base, sites)
    media.mkdir()
    (media/"STARFLT.COM").write_bytes(com)
    (media/"STARA.COM").write_bytes(a)
    (media/"STARB.COM").write_bytes(image)
    keys = "5 enter , space , space , space "+", "*19+"space"+(" , , right" if up else "")
    cmd = ["dosbox-staging","--noprimaryconf","--nolocalconf","--set","output=texture",
           "--set","cpu_cycles=3000","--set","core=normal","-c","mount c .","-c","c:",
           "-c","autotype -w 1 -p 0.5 "+keys,"-c","STARFLT.COM >TIME.BIN","-c","exit"]
    subprocess.run(cmd,cwd=media,env=dict(ENV,SDL_AUDIO_DRIVER="dummy",SDL_VIDEO_DRIVER="dummy"),
                   capture_output=True,check=True,timeout=65)
    data = (media/"TIME.BIN").read_bytes()
    assert len(data) == 16
    return [hi*65536+lo for hi,lo in struct.iter_unpack("<HH",data)][::-1]


def compare(folder, db, args, up):
    route = (ROOT/"tests/sf1-land-tv.keys").read_text()
    label = "ascent" if up else "descent"
    keys = folder/"route.keys"
    # Save with Land selected or, after landing, Launch selected.
    keys.write_text(route.split("62500 " if up else "51500 ")[0]+
                    "65000 27\n73000 49\n81000 32\n")
    slot = str(args.slot)
    play(folder,1,keys,"--slot",slot,"--generation",str(args.generation))
    saved = rows(db,args.slot)[-1]
    assert saved[1] == args.generation
    keys.write_text(route.split("22500 ")[0]+"24500 32\n"+
                    ("26100 333\n" if up else "")+"49000 27\n57000 57\n")
    trace,_ = play(folder,1,keys,"--slot",slot,"--generation",str(saved[0]))
    (ROOT/f"build/sf1-{label}.trace").write_text(trace)
    marks = [(int(t),name) for t,name in re.findall(r"replay (\d+) planet-phase (\w+)",trace)]
    assert [name for _,name in marks] == (["ascent","climb","globe","complete"] if up else
                                        ["descent","site","approach","landing","complete"])
    assert f"ctx={int(up)} key=ef68" in trace.split("planet-phase complete")[1]
    times = [t for t,name in marks if name != "site"]
    reference = measure_dos(folder/label,saved[2:4],up)
    for clock in [reference,times]:
        print(label, "DOS" if clock is reference else "SDL",
              [b-a for a,b in zip(clock,clock[1:])],clock[-1]-clock[0],flush=True)
    for i in range(3):
        elapsed = reference[i+1]-reference[i]
        assert abs(times[i+1]-times[i]-elapsed) < max(70,elapsed*0.05)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("database",type=Path)
    parser.add_argument("--generation",type=int,required=True)
    parser.add_argument("--slot",type=int,default=1)
    args = parser.parse_args()
    before = identity(1)
    with TemporaryDirectory(dir=ROOT/"build") as tmp:
        folder = Path(tmp)
        db = folder/"replay-sf1.sqlite3"
        with closing(sqlite3.connect(args.database.resolve().as_uri()+"?mode=ro",uri=True)) as src, \
             closing(sqlite3.connect(db)) as dst:
            src.backup(dst)
        for up in (False, True):
            compare(folder,db,args,up)
        assert identity(1) == before
