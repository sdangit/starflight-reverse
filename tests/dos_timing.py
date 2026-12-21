"""Measure startup timing and speaker output in disposable DOSBox runs."""
import argparse
from array import array
import sys
from pathlib import Path
import os
import shutil
import struct
import subprocess
from tempfile import TemporaryDirectory

from replay import ROOT, identity, ASSETS, check_idle, launch_disk


def countdown_keys(game):
    # DOSBox autotype comma delays differ from timed input in SDL.
    if game == 2:
        return (", , , , space , space , , , , , , , , " + "right "*22 +
                ", space " + ", "*6 + "space , , space " + ", "*5 +
                "right " + ", "*6 + "0 enter , , right")
    keys = [","]*96
    names = {53:"5",32:"space",13:"enter",48:"0",333:"right",336:"down"}
    for line in (ROOT/"tests/sf1-launch.keys").read_text().splitlines():
        ms, key = map(int,line.split())
        if ms > 49000:
            break
        keys[round(ms/500)-2] = names[key]
    return " ".join(keys).rstrip(", ")


def impulses(path, game, idle, countdown=False):
    # SDL disk driver output from DOSBox Staging 0.83.1, 48 kHz stereo.
    samples = array("f", path.read_bytes())
    if sys.byteorder != "little":
        samples.byteswap()
    bursts = []
    left = samples[::2]
    silence = 1440 if countdown else 480
    for i, value in enumerate(left):
        if abs(value) <= 0.02:
            continue
        if not bursts or i - bursts[-1][1] > silence:
            bursts.append([i, i])
        bursts[-1][1] = i
    if countdown:
        # TONE 10000 is about 119 Hz (402 samples per cycle). In SF1
        # the preceding sweep runs into the first pulse without silence.
        # Find sustained runs of rising zero crossings near that period.
        pulses = []
        for a,b in bursts:
            if a < 30*48000 or b-a < 120*48:
                continue
            # Keep the full threshold envelope for isolated tones.
            if b-a <= 400*48:
                hz = 48000 * sum(x < 0 <= y for x,y in zip(left[a:b],left[a+1:b+1])) / (b-a)
                if 110 <= hz <= 130:
                    pulses.append((a,b))
                continue
            start = prev = None
            for i in range(a,b+2):
                if i <= b and not left[i-1] < 0 <= left[i]:
                    continue
                if prev is None or i > b or not 350 <= i-prev <= 450:
                    if start is not None and prev-start >= 120*48:
                        if pulses and start-pulses[-1][1] < 30*48:
                            pulses[-1] = (pulses[-1][0],prev)
                        else:
                            pulses.append((start,prev))
                    start = i
                prev = i
        gaps = [(c-a)/48 for (a,_),(c,_) in zip(pulses,pulses[1:])]
        if len(pulses) != (5 if game == 1 else 3) or any(not 750 < g < 1250 for g in gaps):
            raise ValueError(f"SF{game} incomplete countdown, detected {pulses}. Check autotype timing.")
        clicks = pulses
    else:
        # Exclude intro music and report short walking transients.
        clicks = [(a, b) for a, b in bursts if b-a < 96 and a >= 48000 * 6]
    if len(clicks) < 2:
        raise ValueError(f"SF{game} insufficient audio transients")
    if idle:
        check_idle(game, [a/48 for a, b in clicks if a >= 48000 * 40])
        return
    last = None
    for a, b in clicks:
        gap = "" if last is None else f"{(a-last)/48:.3f}"
        print(f"{game},{a/48:.3f},{(b-a+1)/48:.3f},{gap}", flush=True)
        last = a


def flux_probe(root, game, launch):
    """Bracket the original 150-frame loop with TIME 2@ on disposable media."""
    if game == 1:
        menu, site, port, effect = "STARB.COM",0x5255f,0xd415,0xc4e3
        disk, p, entry, frame = "STARB.COM",0x4b947,0xf517,0xf4ce
    else:
        menu, site, port, effect = "STAR2A.COM",0x3dba3,0xd505,0xc546
        disk, p, entry, frame = "STAR2B.COM",0x4a6fb,0xf4cb,0xf48c
    if not launch:
        # Replace the new-game call to PORTM after initial display setup.
        data = bytearray((root/menu).read_bytes())
        if struct.unpack_from("<H",data,site)[0] != port:
            raise ValueError("Unrecognized PORTM call")
        struct.pack_into("<H",data,site,effect)
        (root/menu).write_bytes(data)
    path = root/disk
    b = bytearray(path.read_bytes())
    loop = b[p:p+14]
    if loop != struct.pack("<7H",0x175d,150,0x0f20,0x15b8,frame,0x15d0,0xfffc):
        raise ValueError("Unrecognized FLUX loop")
    clock = bytes.fromhex("982a 380c")
    # BEEPOFF then write the two timestamps from DS:SP and terminate.
    code = clock + loop + clock + bytes.fromhex("5126")
    pc = entry + len(code)
    code += struct.pack("<HH",pc+2,pc+4) + bytes.fromhex("89e2 b90800 bb0100 b440 cd21 cd20")
    b[p:p+len(code)] = code
    path.write_bytes(b)


def measure(game, cycles, audio=False, idle=False, walk=False, countdown=False, flux=None, burst=False):
    sf1 = game == 1
    before = identity(game)
    with TemporaryDirectory(dir=ROOT / "build") as tmp:
        root = Path(tmp)
        source = ROOT / f"starflt{game}-in"
        for row in before:
            name = row.split()[1]
            dirs = ["", "gog", "exodos", "tdc"] if name in ASSETS.split() else [""]
            path = next(source / d / name for d in dirs if (source / d / name).is_file())
            shutil.copyfile(path, root / name)

        if countdown or flux == "launch":
            disk, fixture = launch_disk(game, source)
            (root/disk).write_bytes(fixture)
        if flux:
            flux_probe(root, game, flux == "launch")
        elif not audio:
            # Keep both TIME reads, the NOP loop, 2@ and 2SWAP intact. Replace
            # the final 18 bytes beginning at D- in the temporary overlay only.
            file = root / ("STARB.COM" if sf1 else "STAR2A.COM")
            image = bytearray(file.read_bytes())
            offset, pc = (0x52139, 0xf069) if sf1 else (0x3d92d, 0xefdd)
            if image[offset+40:offset+42] != bytes.fromhex("1e40" if sf1 else "ec3f"):
                raise ValueError("Unrecognized calibration loop")
            # Threaded word and code pointer, then DOS write of 10 stack bytes
            # to redirected stdout (DS:SP), followed by INT 20h termination.
            image[offset+40:offset+58] = struct.pack("<HH", pc+42, pc+44) + bytes.fromhex(
                "89e2 b90a00 bb0100 b440 cd21 cd20")
            file.write_bytes(image)

        keys = "5 enter , space , space , space , space , space , space" if sf1 else "space"
        program = "STARFLT.COM" if sf1 else "STARFLT2 VGA"
        if flux == "direct" and not sf1:
            keys = "space " * 24
        if flux == "launch":
            keys = countdown_keys(game)
            program += " >TIME.BIN"
        elif countdown:
            keys = countdown_keys(game)
        elif audio:
            keys = ("5 enter , space , space , " if sf1 else ", , , , , , , , space , space , , , , , , , ") + "right " * (2 if idle else 16)
        else:
            program += " >TIME.BIN"
        interval = 1.0 if walk else 0.5
        if burst:
            interval = 0.04
            keys = "5 enter " + (", "*27+"space ")*3 + ", "*35 + "right "*4
        cmd = ["dosbox-staging", "--noprimaryconf", "--nolocalconf", "--set", "output=texture",
               "--set", f"cpu_cycles={cycles}", "--set", "core=normal",
               "-c", "mount c .", "-c", "c:", "-c", f"autotype -w 1 -p {interval} " + keys,
               "-c", program, "-c", "exit"]
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
                   SDL_RENDER_DRIVER="software", SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
        log = ROOT / f"build/dos-sf{game}-{cycles}{'-'+flux if flux else ''}.log"
        if audio:
            output = root / "sound.raw"
            env.update(SDL_AUDIODRIVER="disk", SDL_AUDIO_DRIVER="disk", SDL_DISKAUDIOFILE=str(output))
            log = ROOT / f"build/dos-sf{game}-audio.log"
            # End only this disposable capture.
            timeout = 77 if idle else (16 if sf1 else 24)
            if burst:
                timeout = 19
            if walk:
                timeout = 32 if sf1 else 55
            if countdown:
                timeout = 90 if sf1 else 68
            with log.open("w") as fp:
                try:
                    subprocess.run(cmd, cwd=root, env=env, stdout=fp, stderr=subprocess.STDOUT,
                                   check=True, timeout=timeout)
                except subprocess.TimeoutExpired:
                    pass
            if "format=F32LE channels=2 freq=48000" not in log.read_text() or identity(game) != before:
                raise ValueError(f"Check DOSBox format and files in {log}")
            impulses(output, game, idle, countdown)
            return
        with log.open("w") as fp:
            subprocess.run(cmd, cwd=root, env=env, stdout=fp, stderr=subprocess.STDOUT,
                           check=True, timeout=90 if flux == "launch" else 30)
        if flux:
            h2,l2,h1,l1 = struct.unpack("<4H",(root/"TIME.BIN").read_bytes())
            elapsed = ((h2<<16 | l2) - (h1<<16 | l1)) & 0xffffffff
            if not 0 < elapsed < 30000 or identity(game) != before:
                raise ValueError(f"Unexpected flux result {h1} {l1} {h2} {l2}")
            print(f"{game},{cycles},{elapsed},{elapsed/150:.3f}",flush=True)
            return
        h1, l1, h2, l2, numerator = struct.unpack("<5H", (root / "TIME.BIN").read_bytes())
        elapsed = (((h2 << 16) | l2) - ((h1 << 16) | l1)) & 0xffffffff
        if numerator != 7150 or not 0 < elapsed < 32768 or identity(game) != before:
            raise ValueError("Unexpected DOS benchmark result")
        print(f"{game},{cycles},{elapsed},{max(1, numerator // elapsed)}", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cycles", nargs="+", type=int, default=[3000], choices=[1500, 3000, 6000])
    parser.add_argument("--runs", type=int, default=1)
    parser.add_argument("--audio", action="store_true", help="Capture starport clicks at 3000 cycles")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--walk", action="store_true", help="Capture clicks with one-second input spacing")
    mode.add_argument("--idle", action="store_true", help="Measure idle taps using audio")
    mode.add_argument("--countdown", action="store_true", help="Measure launch pulses on disposable preflight disks")
    mode.add_argument("--burst", action="store_true", help="Capture four rapid SF1 Right taps after startup")
    mode.add_argument("--flux", choices=["direct","launch"], help="Time FLUX-EFFECT directly or during launch")
    parser.add_argument("--game",type=int,choices=[1,2],help="Only run the selected game")
    args = parser.parse_args()
    if args.burst and args.game == 2:
        parser.error("--burst requires SF1")
    if args.flux and (args.audio or (args.flux=="launch" and args.cycles != [3000])):
        parser.error("Flux launch requires 3000 cycles and flux probes exclude audio capture")
    if args.idle or args.walk or args.countdown or args.burst:
        args.audio = True
    if args.audio and args.cycles != [3000]:
        parser.error("The walking input script is timed for 3000 cycles")
    (ROOT / "build").mkdir(exist_ok=True)
    if args.flux:
        print("game,cycles,elapsed_ms,ms_per_frame",flush=True)
    elif not args.idle:
        print("game,onset_ms,width_ms,gap_ms" if args.audio else "game,cycles,elapsed_ms,derived_mps", flush=True)
    for cycles in args.cycles:
        for game in ((args.game,) if args.game else (1,) if args.burst else (1,2)):
            for _ in range(args.runs):
                measure(game, cycles, args.audio, args.idle, args.walk, args.countdown, args.flux, args.burst)
