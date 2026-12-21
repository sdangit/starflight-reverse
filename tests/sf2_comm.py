"""Run isolated SF2 communication words on temporary copies of the DOS media."""
import argparse
from pathlib import Path
import re
import shutil
import struct
import subprocess
from tempfile import TemporaryDirectory

from replay import ROOT, ASSETS, identity
from dos_saves import dos_save, check_resave
from saves import ENV


def cells(*args):
    return struct.pack("<" + "H"*len(args), *args)


PROMPTS = {"gorzek":"18000 32", "no":"17000 336\n18000 32",
           "cancel":"16000 336\n17000 336\n18000 32",
           "before":"66570 32", "after":"66575 32", "timeout":""}
MODES = ("initial","talk","hail","alone","bypass","reply","missing","cargo",*PROMPTS,
         "unflushed","weapon")


def fixture(folder, before, mode, dos):
    media = folder/"starflt2-in"
    media.mkdir()
    for row in before:
        name = row.split()[1]
        dirs = ("","gog","exodos","tdc") if name in ASSETS.split() else ("",)
        src = ROOT/media.name
        shutil.copyfile(next(src/d/name for d in dirs if (src/d/name).is_file()),media/name)
    a,b = (media/f"STAR2{x}.COM" for x in "AB")
    image = bytearray(a.read_bytes())
    assert image[0x3dba3:0x3dba5] == cells(0xd505)
    talk = mode in ("talk","hail","bypass","alone","initial","reply")
    image[0x3dba3:0x3dba5] = cells(0xbf04 if talk else 0xc330)
    a.write_bytes(image)
    image = bytearray(b.read_bytes())
    origin = cells(0x175d,0x9cce,0x64ef,0x6d16,0xf20,0x175d,0x64f3,0x6d16)
    if talk:
        base = 0x7b030 - 256000 - 0xd7e0
        pc = 0xf013
        assert image[base+0xe5fe:base+0xe608] == cells(0x3b8f,0x53a7,0xfc4,0x521e,0x6d16)
        # Point (AORIGI) at the real originator. Invoke each posture
        # multiplier and the fixed 25 rule, then read %TALK.
        assert image[0x9cce+9:0x9cce+13] == bytes([52,18,7,20])
        code = cells(0x53a7) + origin
        for word in (0xe722,0xe718,0xe72c,0xe6fa,0xe704,0xe70e):
            code += cells(word-2,0x521e,0xbae)
        size = 14
        if mode in ("hail","alone","bypass"):
            # Test the actual WE9C8 eligibility predicate 200 times.
            # One vessel in posture 4 uses the unmodified base rate.
            posture = 1 if mode == "bypass" else 4
            count = 0 if mode == "alone" else 1
            code = origin + cells(0xd804,0x644f,0x6d4c,0x175d,posture,0x5652,0x6d16,0x175d,count,0x593b,0x6d16,
                                  0xe716,0x53a7,0x521e,0xbae,
                                  0xf20,0x175d,200,0xf20,0x15b8,0xe9c6,0xf72,0x15d0,0xfffa)
            size = 6
        if mode == "reply":
            # WDD35 sets the ordinary deadline. Poll WEA9C until expired.
            code = cells(0xdd33,0xea9a,0x15fa,0xfffc,0xea9a,0x2a98,0xc38,0xd925,0xc38)
            size = 10
        if mode == "initial":
            # Normal originator initialization and first <TALK> decision.
            code = cells(0x175d,0x9cce,0xf20,0xf326,0x53a7,0x5652,0xbae,
                         0x521e,0xbae,0xab61,0x6d57,0x175d,0xec23,0xabfb,0xec21,0xe32,0x521e,0xbae)
            size = 8
    else:
        base = 0x7cdb0 - 256000 - 0xe540
        assert image[base+0xf53d:base+0xf53f] == cells(0xf51b)
        # Call an unused word in place of the encounter dispatcher.
        image[base+0xf53d:base+0xf53f] = cells(0xe8bd)
        # Stop after the decision. There is no resident encounter for
        # the two EDL updates or the outgoing transmission.
        for addr, target in ((0xe8a5,0xe57e),(0xe8ad,0xe57e),(0xe8b3,0xe41)):
            assert image[base+addr:base+addr+2] == cells(target)
            image[base+addr:base+addr+2] = cells(0x1690 if addr == 0xe8b3 else 0xe32)
        pc = 0xe8bf
        if mode in ("weapon","unflushed"):
            code = cells(0xea61) + (cells(0x7b7a) if mode == "weapon" else b"") + cells(0x53a7)
            size = 2
        else:
            # A private fixture repurposes the ship's element box and
            # its sole child for the OV?ART lookup only.
            if mode != "missing":
                assert image[0x26809:0x2680b] == bytes((11,10))
                assert image[0x263f4:0x263f6] == bytes((26,6))
                image[0x2680a] = 15
                image[0x263f4:0x263f6] = bytes((28,54))
            code = cells(0x175d,54,0xe554)
            if mode in PROMPTS:
                code = origin + cells(0xeb62)
                pos = image.index(cells(0xe84d,0x15fa),base+0xeb64,base+0xeb98)+2
                image[pos:pos+4] = cells(0x1660,(base+pc+len(code)-pos-2)&65535)
            size = 2
    # DOS writes its Forth stack to redirected output. The SDL probe
    # returns the answer via INT 21h exit status without a host file.
    start = pc + len(code)
    code += cells(start+2,start+4)
    if dos:
        code += bytes.fromhex('89e2 b9') + cells(size) + bytes.fromhex('bb0100 b440 cd21 cd20')
    else:
        skip = {10:8,14:12}.get(size,0)
        code += bytes([0x83,0xc4,skip]) + bytes.fromhex('58 b44c cd21')
    image[base+pc:base+pc+len(code)] = code
    b.write_bytes(image)
    return media


def transfer(media):
    # Run the real DOS update, then undo the test instrumentation by
    # carrying the two verified records into clean copies for a cold boot.
    verify_dos(media,"weapon",3000)
    a,b = media/"STAR2A.COM",media/"STAR2B.COM"
    src = ROOT/"starflt2-in"
    changed = b.read_bytes()
    data = bytearray((src/b.name).read_bytes())
    for start,end in ((196097,196098),(187296,187320)):
        data[start:end] = changed[start:end]
    b.write_bytes(data)
    shutil.copyfile(src/a.name,a)
    dos_save(media,[a,b],2,"gorzek")
    verify_weapon("weapon",b.read_bytes())
    result = subprocess.run([ROOT/"dist/sdl/sf2/emulatesdl","--replay",ROOT/"tests/sf2.keys"],
                            cwd=media.parent,env=ENV,capture_output=True,timeout=90)
    trace = result.stderr.decode(errors="replace")
    (ROOT/"build/dos-gorzek-sf2.trace").write_text(trace)
    assert result.returncode == 0 and "resume si=f360" in trace, trace[-600:]
    check_resave(2,trace)
    verify_weapon("weapon",log=trace,file="LASTSAVE.SVB")
    print("SF2 DOS weapon change persisted through LASTSAVE, SDL cold load and second save.")


def verify_dos(media, mode, cycles):
    keys = "space "*32
    if mode == "timeout":
        keys = "space space space space , , , , , , space"
    cmd = ["dosbox-staging","--noprimaryconf","--nolocalconf","--set","output=texture",
           "--set",f"cpu_cycles={cycles}","--set","core=normal","-c","mount c .","-c","c:",
           "-c","autotype -w 1 -p 0.5 "+keys,"-c","STARFLT2 VGA >OUT.BIN","-c","exit"]
    subprocess.run(cmd,cwd=media,env=dict(ENV,SDL_AUDIO_DRIVER="dummy",SDL_VIDEO_DRIVER="dummy"),
                   capture_output=True,check=True,timeout=100)
    data = (media/"OUT.BIN").read_bytes()
    values = struct.unpack("<"+"H"*(len(data)//2),data)
    print(f"DOS {cycles} {mode} {values}",flush=True)
    if mode == "initial":
        final,raw,posture,mps = values
        assert (raw,posture,final) == (20,4,100//mps)
        if cycles == 3000:
            assert mps == 9
    elif mode == "talk":
        assert values[:-1] == tuple(5*x//values[-1] for x in (50,40,30,25,20,10))
    elif mode in ("hail","bypass","alone"):
        passed,chance,mps = values
        assert chance == 100//mps and 0 <= passed <= 200
        if mode == "bypass":
            assert passed == 200
        elif mode == "alone" or not chance:
            assert passed == 0
        elif cycles == 3000:
            assert passed > 0
    elif mode == "reply":
        dh,dl,nh,nl,expired = values
        assert expired and 0 < ((nh-dh)*65536+nl-dl) < 100
    elif mode in ("weapon","unflushed"):
        verify_weapon(mode, (media/"STAR2B.COM").read_bytes())
    else:
        assert values == (int(mode in ("cargo","gorzek")),)


def verify_weapon(mode, disk=None, log=None, file="STAR2B.COM"):
    expected = bytearray((ROOT/"starflt2-in/STAR2B.COM").read_bytes())
    expected[196097] = 6
    if mode == "weapon":
        expected[187296:187320] = expected[154917:154941]
    for start in (195584,186368):
        block = expected[start:start+1024]
        if disk is not None:
            assert disk[start:start+1024] == block
        else:
            h = 2166136261
            for byte in block:
                h = ((h ^ byte)*16777619) & 0xffffffff
            writes = re.findall(rf" write {re.escape(file)} {start} 1024 (\w+)",log)
            assert writes == ([] if mode == "unflushed" and start == 186368 else [f"{h:08x}"]),writes


def verify_sdl(folder, mode):
    keys = folder/"test.keys"
    taps = PROMPTS.get(mode,"")
    keys.write_text("5000 32\n6000 32\n"+(taps+"\n" if taps else "")+"85000 32\n")
    result = subprocess.run([ROOT/"dist/sdl/sf2/emulatesdl","--replay",keys],
                            cwd=folder,env=dict(ENV,SF_COMM_TRACE="1"),capture_output=True,timeout=120)
    log = result.stderr.decode(errors="replace")
    (ROOT/f"build/comm-{mode}.log").write_text(log)
    # Deliberate DOS exit before any save. The normal replay validator
    # must reject this incomplete game, and the guest must exit via 4c.
    assert result.returncode == 1 and "stop incomplete" in log, log[-600:]
    end,answer = map(int,re.search(r"SF2 (\d+) ms  DOS exit INT 21h AH=4c status=(\d+)",log).groups())
    rates = list(map(int,re.findall(r" comm %TALK=(\d+)",log)))
    if mode == "talk":
        assert rates == [5,11,13,16,22,27] and answer == 9
    elif mode == "initial":
        assert rates == [11,20,11] and answer == 11
    elif mode in ("hail","bypass","alone"):
        assert rates == [11] and answer == {"hail":3,"bypass":200,"alone":0}[mode]
        if mode == "hail":
            retries = re.findall(r"comm OK-TALK=(\d+) time=(\d+)",log)
            assert 190 <= len(retries) <= 201
            assert all(int(a)-int(b) in range(50,107) for a,b in retries[1:])
    elif mode == "reply":
        start,deadline,now = map(int,re.search(r"SF2 (\d+) ms  comm reply=(\d+) time=(\d+)",log).groups())
        assert deadline-now == 15000 and answer == 1 and abs(end-start-15000) <= 60
    elif mode in ("weapon","unflushed"):
        assert answer == 9
        verify_weapon(mode,log=log)
    elif mode in PROMPTS:
        start,deadline,now = map(int,re.search(
            r"SF2 (\d+) ms  comm TIRED-T=(\d+) time=(\d+) mps=9 origin=9cce:00",log).groups())
        assert deadline-now == 60000 and answer == int(mode in ("gorzek","before"))
        if mode in ("timeout","after"):
            assert end == 66571 and "consume 32" not in log.split("comm TIRED-T=")[1]
        else:
            assert end == int(taps.splitlines()[-1].split()[0])
        if mode == "cancel":
            assert "comm STOP-C=1 " in log
    else:
        assert answer == int(mode == "cargo")
    print(f"SDL {mode} result {answer} at {end} ms",flush=True)


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Assertions required")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("modes",nargs="*",help="Default runs all SDL cases")
    parser.add_argument("--cycles",type=int,nargs="+",choices=(1500,3000,6000,30000,60000))
    args = parser.parse_args()
    (ROOT/"build").mkdir(exist_ok=True)
    before = identity(2)
    sdl_only = ("no","cancel","before","after")
    modes = args.modes or [mode for mode in MODES if not args.cycles or mode not in sdl_only]
    for mode in modes:
        if mode == "transfer":
            with TemporaryDirectory(dir=ROOT/"build") as tmp:
                transfer(fixture(Path(tmp),before,"weapon",True))
            assert identity(2) == before
            continue
        if mode not in MODES or (args.cycles and mode in sdl_only):
            parser.error(f"Unsupported case {mode}")
        for cycles in args.cycles or [0]:
            with TemporaryDirectory(dir=ROOT/"build") as tmp:
                media = fixture(Path(tmp),before,mode,cycles)
                if cycles:
                    verify_dos(media,mode,cycles)
                else:
                    verify_sdl(Path(tmp),mode)
            assert identity(2) == before
