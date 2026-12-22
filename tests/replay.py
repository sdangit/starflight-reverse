"""Compare two fresh SDL runs and optionally a previously recorded trace."""
import argparse
from hashlib import sha256
from itertools import groupby, zip_longest
from pathlib import Path
from statistics import median
from tempfile import TemporaryDirectory
import shutil
import os
import subprocess

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build/replay"
ASSETS = "R2.OVL ANIM.RAW CPICS.VGA ENDPIC.VGA PORT.RAW SPLSH.VGA STARS.VGA STRPICS.RAW TRPICS.VGA"


def identity(game):
    """Match the actual SDL search order, allowing copies of the same assets."""
    directory = Path(f"starflt{game}-in")
    manifest = (ROOT / f"docs/media/starflight{game}.sha256").read_text().splitlines()
    known = {Path(path): digest for digest, path in (line.split("  ", 1) for line in manifest)}
    names = ["STARFLT.COM", "STARA.COM", "STARB.COM"] if game == 1 else [
        "STARFLT2.COM", "STAR2A.COM", "STAR2B.COM", *ASSETS.split()]
    rows = []
    for i, name in enumerate(names):
        dirs = [""] if i < 3 else ["", "gog", "exodos", "tdc"]
        path = next((directory / d / name for d in dirs if (ROOT / directory / d / name).is_file()), None)
        if path is None:
            raise SystemExit(f"Missing {name} under {directory}")
        digest = sha256((ROOT / path).read_bytes()).hexdigest()
        expected = known[directory / name if i < 3 else directory / "gog" / name]
        if digest != expected:
            raise SystemExit(f"Unexpected reference file {path}")
        rows.append(f"source {name} {digest}")
    return rows


def compare(left, right):
    for index, (a, b) in enumerate(zip_longest(left, right), 1):
        if a != b:
            raise SystemExit(f"First difference at event {index}\n  expected {a}\n  observed {b}")


def check_idle(game, times):
    if len(times) < 4:
        raise SystemExit(f"SF{game} insufficient idle taps")
    sample = [t for t in times if t < times[0] + 15000]
    # A new group can start immediately. These are short intervals, not
    # necessarily consecutive taps from the same group.
    gaps = [b-a for a, b in zip(sample, sample[1:]) if 175 <= b-a <= 250]
    if not gaps:
        raise SystemExit(f"SF{game} missing closely spaced taps")
    print(f"SF{game}: {len(sample)} taps in first 15s, {len(gaps)} short gaps, "
          f"median {median(gaps):.1f} ms")


def check_options(events, mode):
    # The EGA menu fingerprint was checked against the rendered image.
    menu = "frame=08488945"
    state = None
    before, selected = [], []
    for e in events:
        if e[0] == "state":
            state = e[-1]
        if e == ["consume", "27"]:
            before.append(state)
        if e[0] == "consume" and e[1] in ("49", "50", "57"):
            if state != menu:
                raise SystemExit(f"Expected Game Options before {e[1]}, got {state}")
            selected.append(e[1])
    compare([["stop", "exit"]], events[-1:])
    if mode in ("launch", "orbit", "edge"):
        compare(["57"], selected)
        frames = [e[1] for e in events if e[0] == "starfield"]
        # FLUX draws 150 frames then clears the view.
        if len(frames) != 151 or len(set(frames[:-1])) < 140 or frames[-1] in frames[:-1]:
            raise SystemExit("Missing or stationary launch starfield")
        launch_end = max(i for i, e in enumerate(events) if e[0] == "starfield")
        down = events.index(["consume", "336"], launch_end)
        controls = [e for e in events[:down] if e[0] == "state"][-1]
        if "ctx=1" not in controls or "ov=85c7" not in controls or controls[-1] == before[0]:
            raise SystemExit("Expected working ship controls after launch")
        # The six right arrows must advance XABS once each in SET-DESTINATION.
        positions = [tuple(int(v.split("=")[1]) for v in e[1:])
                     for e in events if e[0] == "maneuver"]
        steps = [pos for pos,_ in groupby(positions)]
        if mode == "edge":
            compare([(x % 65536,148) for x in range(-11,4)] +
                    [(3,y) for y in range(147,142,-1)] +
                    [(x % 65536,143) for x in range(2,-6,-1)], steps)
        elif mode == "orbit":
            contexts = [e[5] for e in events if e[0] == "state"]
            compare(["ctx=5","ctx=1","ctx=2","ctx=1","ctx=2"],
                    [v for v, _ in groupby(contexts)])
            compare([(65525,148), (65526,148), (65525,148), (65525,147),
                     (65525,140), (65525,139), (65525,138)], steps)
        elif len(steps) != 7 or any(y != steps[0][1] or x != (steps[0][0]+i) % 65536
                                  for i,(x,y) in enumerate(steps)):
            raise SystemExit(f"Unexpected system movement {steps}")
        esc = next(i for i,e in enumerate(events) if e == ["consume","27"])
        bridge = [e for e in events[:esc] if e[0] == "state"][-1]
        if not {"ctx=2", "key=ef68", "ov=85c7"}.issubset(bridge):
            raise SystemExit("Expected bridge controls after maneuver")
        return
    if mode not in ("dock", "options"):
        compare(["57"], selected)
        return
    compare(["50", "49" if mode == "options" else "57"], selected)
    resume = events.index(["consume", "50"])
    after = next(i for i in range(resume + 1, len(events)) if events[i][0] == "consume")
    restored = [e[-1] for e in events[resume:after] if e[0] == "state"]
    if not restored or restored[-1] != before[0] or before[0] == before[1]:
        raise SystemExit("Expected restored frame followed by movement")
    if mode == "dock":
        # Teleport dissolves the walker, then Down and Up select the two
        # verified cockpit frames on opposite sides of the menu round trip.
        compare(["frame=2ebc8d25", "frame=df6b7fa5"], before)
        enter = events.index(["consume", "32"], events.index(["consume", "336"]))
        frames = {e[-1] for e in events[enter:] if e[0] == "state" and "ov=7660" in e}
        if len(frames) < 4:
            raise SystemExit("Missing docking animation")
    else:
        saved = events[events.index(["consume", "49"]):]
        blocks = {e[2] for e in saved if e[:2] == ["write", "STARA.COM"]}
        if not {"131072", "132096"} <= blocks or not any(e[-1] == "frame=a1ca1cc5" for e in saved):
            raise SystemExit("Missing SF1 RAM stack writes or save acknowledgement")


def check_sf2_launch(events):
    # Port, launch, first departure, home orbit, immediate second departure.
    compare([["3","5"],["5","1"],["1","2"],["2","1"],["1","2"]],
            [e[1:] for e in events if e[0] == "context"])
    home = events.index(["context","2","1"])
    departure = events.index(["context","1","2"], home+1)
    faults = [e for e in events[home:departure] if e[0] == "divide"]
    compare([["divide","ip=11f0","si=1153",f"ax={ax:04x}","bx=0000","dx=0000"]
             for ax in (0,0,0,36)], faults)
    compare([["divide-return","ax=0000","dx=0000"]]*4,
            [e for e in events[home:departure] if e[0] == "divide-return"])
    coords = [e[1:] for e in events[departure:] if e[0] == "maneuver"]
    compare([["x=65403",f"y={y}"] for y in (65188,65187,65186)],
            [pos for pos,_ in groupby(coords)])
    compare([["stop","saved"]], events[-1:])


def launch_disk(game, source):
    """Make a private preflight fixture. The initial roles reference slot zero."""
    disk, crew, ship = (("STARB.COM",0x970f,0x9af0) if game == 1 else
                        ("STAR2B.COM",0x227ae,0x22b7c))
    b = bytearray((source/disk).read_bytes())
    b[crew+32] = 9
    b[crew+11:crew+14] = b"DEV"
    b[ship+52:ship+56] = b"\x03DEV"
    return disk, b


def check_countdown(game, lines):
    """Measure the speaker gate during the 10000 tone before launch FX."""
    audio = [line.split() for line in lines if line.startswith("replay ") and " audio " in line]
    tones = [i for i,e in enumerate(audio) if e[3:5] == ["tone","10000"]]
    if len(tones) != 1:
        raise SystemExit(f"Expected one SF{game} countdown tone, got {len(tones)}")
    begin = tones[0]
    end = next(i for i in range(begin+1,len(audio)) if audio[i][3] == "tone")
    gates = audio[begin+1:end]
    count = 5 if game == 1 else 3
    compare([["gate","1"],["gate","0"]] * count, [e[3:5] for e in gates])
    starts = [int(e[1]) for e in gates[::2]]
    widths = [int(e[1])-start for start,e in zip(starts,gates[1::2])]
    gaps = [b-a for a,b in zip(starts,starts[1:])]
    span = int(audio[end][1])-int(audio[begin][1])
    if (any(not 900 <= t <= 1100 for t in gaps) or
            any(not 150 <= t <= 350 for t in widths) or abs(span-1000*count)>350):
        raise SystemExit(f"SF{game} countdown drift {gaps}, {widths}, {span}")
    return gaps, widths, span


def validate(game, lines, keys, mode):
    events = [line.split()[2:] for line in lines if line.startswith("replay ")]
    expected = [row.split()[1] for row in keys.splitlines()]
    if mode == "hold":
        begin = expected.index("+333")
        expected[begin:begin+2] = ["333"]*13
    if mode == "burst":
        begin = expected.index("+333")
        expected[begin:begin+8] = ["333"]*(3 if game == 1 else 4)
    compare(expected,[e[1] for e in events if e[0] == "consume"])
    target, mps = (795, 8) if game == 1 else (788, 9)
    elapsed = [int(e[1]) for e in events if e[0] == "benchmark"]
    if len(elapsed) != 1 or abs(elapsed[0] - target) > 5:
        raise SystemExit(f"Unexpected SF{game} calibration {elapsed}, target {target} ms")
    states = [e for e in events if e[0] == "state"]
    if not states or f"mps={mps}" not in states[-1]:
        raise SystemExit(f"SF{game} did not retain the expected MPS {mps}")
    if mode in ("launch","orbit","edge"):
        if game == 1:
            frames = [int(line.split()[1]) for line in lines if " starfield " in line]
            gates = [int(line.split()[1]) for line in lines if " audio gate " in line]
            start = max(t for t in gates if t <= frames[0])
            stop = min(t for t in gates if t >= frames[-2])
            if not 750 <= stop-start <= 815 or abs(stop-frames[-1]) > 2:
                raise SystemExit(f"SF1 flux timing drift {stop-start} ms")
            print(f"SF1 FLUX-EFFECT speaker gate {stop-start} ms")
        else:
            # SF2 executes the original HYPER-FRAME. Each frame sets
            # ten tones between BEEPON and BEEPOFF. Exclude initial TONE 0.
            fx = next(i for i,line in enumerate(lines) if " overlay 88d6 FLUX-EFFECT" in line)
            audio = [line.split() for line in lines[fx:] if " audio " in line]
            first = next(i for i,e in enumerate(audio) if e[3] == "gate")
            last = next(i for i,e in enumerate(audio) if i > first and e[3] == "gate")
            compare(["1","0"], [audio[first][4],audio[last][4]])
            count = sum(e[3] == "tone" for e in audio[first+1:last])
            elapsed = int(audio[last][1]) - int(audio[first][1])
            # DOSBox normal core at 3000 cycles, allow 5% for CPU model differences.
            if count != 1500 or abs(elapsed - 2320) > 116:
                raise SystemExit(f"SF2 flux timing drift {elapsed} ms, {count} tones")
            print(f"SF2 FLUX-EFFECT speaker gate {elapsed} ms, {count} tones")
        gaps, widths, span = check_countdown(game, lines)
        print(f"SF{game} countdown {span} ms, onset intervals {gaps}, gate widths {widths}")
    if game == 2 and mode == "launch":
        check_sf2_launch(events)
        return
    if game == 1:
        compare(["0192:b40e", "f000:e987"] * (2 if mode == "options" else 1),
                [e[1] for e in events if e[0] == "keyboard-vector"])
        check_options(events, mode)
        # Walker masks alone still match when SCR-RES blanks the background.
        if mode == "edge":
            # Depart, skim the left edge at (-24,60), then approach again.
            frames = {int(line.split()[1]): line.split()[-1] for line in lines
                      if line.startswith("replay ") and " state " in line}
            compare(["frame=672302c5", "frame=c0323ba5", "frame=dade9be5", "frame=da511aa5"],
                    [frames[t] for t in (72000,74000,75000,76000)])
            return
        if mode == "personnel":
            frames = {int(line.split()[1]): line.split()[-1] for line in lines
                      if line.startswith("replay ") and " state " in line}
            compare(["frame=375f2015", "frame=05c70c95", "frame=fef669c5"],
                    [frames[t] for t in (12500, 14500, 27000)])
            return
        if mode in ("dock", "launch", "orbit", "edge"):
            return
    if mode == "burst":
        poses = [e[1:4] for e in events if e[0] == "walker"]
        compare(["34","99","slot=0"] if game == 1 else ["30","82","slot=0"],poses[-1])
        compare([["stop", "exit" if game == 1 else "saved"]], events[-1:])
        return
    if mode == "hold":
        release = next(int(line.split()[1]) for line in lines if " direction -333" in line)
        inputs = [int(line.split()[1]) for line in lines if line.endswith(" consume 333")]
        poses = [line.split() for line in lines if " walker " in line]
        finish = int(poses[-1][1])
        compare(["94","99","slot=0"] if game == 1 else ["84","82","slot=0"], poses[-1][3:6])
        delay = 500
        if not (inputs[-1] < release <= finish < release + 300 and
                delay <= inputs[1]-inputs[0] <= delay + 5):
            raise SystemExit(f"Unexpected repeat or key release {inputs}, {release}, {finish}")
        compare([["stop", "exit" if game == 1 else "saved"]], events[-1:])
        print(f"SF{game} held 3.5 seconds, {len(inputs)} strides, last pose {finish-release} ms after release")
        return
    if mode == "config":
        # The second purchase sets mask 3, which contributes two pods.
        readings = [e[1:] for e in events if e[0] == "config"]
        compare([["pods=0000", "mass=100"], ["pods=0001", "mass=110"],
                 ["pods=0003", "mass=120"]], [value for value, _ in groupby(readings)])
        last = max(i for i, e in enumerate(events) if e[0] == "config")
        rests = [e[1:3] for e in events[last:] if e[0] == "walker" and e[3] == "slot=0"]
        compare([["76", "46"], ["76", "52"]], rests)
        return
    # Sample the blitter at rest between walking commands.
    poses = iter(e[1:] for e in events if e[0] == "port-blt")
    x, y = (16, 99) if game == 1 else (6, 82)
    for dx in (0, 6, 12):
        if [str(x + dx), str(y)] not in poses:
            raise SystemExit(f"Missing SF{game} walker position {x+dx}, {y}")
    # Same relative movement and live masks across two different draw backends.
    masks = {0: "47c1b148", 3: "76e1033e", 4: "f22b7215", 5: "a54cbeb5"}
    stride = [(2, 0, 3), (3, 1, 4), (3, 1, 5), (4, 0, 4), (6, 0, 3), (6, 0, 0)]
    steps = sum(row.endswith(" 333") for row in keys.splitlines())
    walk = [(0, 0, 0)] + [(dx+6*i, dy, slot) for i in range(steps)
                         for dx, dy, slot in stride]
    draws = [e[1:] for e in events if e[0] == "walker"]
    if mode == "walk":
        # SF2 also plays this tone on Escape. Only count the walking poses.
        times = [int(line.split()[1]) for line in lines if " walker " in line]
        clicks = [int(line.split()[1]) for line in lines if " audio tone 1000 " in line
                  and times[1] <= int(line.split()[1]) < times[-1]]
        if len(clicks) != steps * 2:
            raise SystemExit(f"Expected two clicks per step, got {len(clicks)} clicks")
        for i, click in enumerate(clicks):
            pose = 1 + 3*i
            if not times[pose] <= click < times[pose+1]:
                raise SystemExit(f"Unexpected click at {click} ms for pose {pose}")
        gaps = [b-a for a, b in zip(clicks[::2], clicks[1::2])]
        target = 153 if game == 1 else 137
        if abs(median(gaps) - target) > 20:
            raise SystemExit(f"SF{game} walking cadence outside DOS reference tolerance: {gaps}")
        print(f"SF{game}: {steps} steps, click separation {min(gaps)}–{max(gaps)} ms, "
              f"median {median(gaps):.1f} ms")
    if mode == "idle":
        taps = draws[len(walk):]
        if not taps or len(taps) % 8:
            raise SystemExit("Incomplete four-tap idle animation")
        compare([[str(x+12), str(y), "slot=0", "mask=" + mask]
                 for mask in ["48611508", masks[0]] * (len(taps)//2)], taps)
        times = [int(line.split()[1]) for line in lines if " walker " in line]
        if times[len(walk)] - times[len(walk)-1] < 39000:
            raise SystemExit("Idle animation started before the guest deadline")
        check_idle(game, times[len(walk)+1::2])
        draws = draws[:len(walk)]
    compare([[str(x+dx), str(y+dy), f"slot={slot}", f"mask={masks[slot]}"]
             for dx, dy, slot in walk], draws)
    if len({e[1] for e in events if e[0] == "pcm"}) < 2 or not any(
            e[:3] == ["audio", "tone", "1000"] for e in events):
        raise SystemExit("Missing audio changes")
    if len({e[-1] for e in events if e[0] == "state"}) < 3:
        raise SystemExit("Missing frame changes")
    if game == 2:
        startup = [e[1:] for e in events if e[0] == "startup-row"]
        compare([["22", "FORTHOUGHT"], ["23", "Version"], ["24", "Thanks"]],
                [row[:2] for row in startup])
        compare("Thanks to TSCS for testing".split(), startup[-1][1:])
        for name, size in [("LASTSAVE.SVA", "256000"), ("LASTSAVE.SVB", "362496")]:
            if not any(e[:3] == ["archive", name, size] for e in events):
                raise SystemExit(f"Missing {name}")
    compare([["stop", "exit" if game == 1 else "saved"]], events[-1:])


def run(game, attempt, mode):
    program = ROOT / f"dist/sdl/sf{game}/emulatesdl"
    script = ROOT / f"tests/sf{game}.keys"
    if mode in ("config", "personnel", "dock", "options", "launch", "hold", "burst"):
        script = ROOT / f"tests/sf{game}-{mode}.keys"
    if mode in ("orbit", "edge"):
        rows = (ROOT / "tests/sf1-launch.keys").read_text().splitlines()
        start = rows.index("68000 333")
        script = OUT / f"sf1-{mode}.keys"
        rows[start:] = [f"{68000+i*1300} {key}" for i, key in
                        enumerate([333,331,336,336,336,336,32,27])] + ["85000 57"]
        if mode == "edge":
            keys = [333]*14 + [336]*5 + [331]*8
            rows[start:] = [f"{68000+i*320} {key}" for i,key in enumerate(keys)]
            rows.extend(["78000 32", "80000 27", "87000 57"])
        script.write_text("\n".join(rows) + "\n")
    if mode in ("idle", "walk"):
        rows = script.read_text().splitlines()
        script = OUT / f"sf{game}-{mode}.keys"
        # Insert fourteen more strides, or let the walker idle for a minute.
        if mode == "walk":
            last = next(int(row.split()[0]) for row in reversed(rows) if row.endswith(" 333"))
            index = rows.index(f"{last} 333") + 1
            rows[index:index] = [f"{last + i*1000} 333" for i in range(1, 15)]
        start = next(i for i, row in enumerate(rows) if row.endswith(" 27"))
        delay = 60000 if mode == "idle" else 14000
        for i in range(start, len(rows)):
            ms, key = rows[i].split()
            rows[i] = f"{int(ms)+delay} {key}"
        script.write_text("\n".join(rows) + "\n")
    if mode:
        attempt = f"{mode}-{attempt}"
    sources = identity(game)
    env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
               SDL_AUDIODRIVER="dummy")
    if game == 1:
        env["SF_TRACE"] = "1"
    with TemporaryDirectory(dir=OUT) as tmp:
        cwd = ROOT
        if mode in ("dock", "launch", "orbit", "edge"):
            # The six initial roles in both references point at crew slot zero.
            cwd = Path(tmp)
            directory = cwd / f"starflt{game}-in"
            directory.mkdir()
            source = ROOT / directory.name
            disk, b = launch_disk(game, source)
            names = (["STARA.COM","STARFLT.COM"] if game == 1 else
                     ["STAR2A.COM","STARFLT2.COM",*ASSETS.split()])
            for name in names:
                path = next(source/d/name for d in ("","gog","exodos","tdc") if (source/d/name).is_file())
                shutil.copyfile(path, directory/name)
            (directory/disk).write_bytes(b)
            fixture_hash = sha256(b).hexdigest()
        result = subprocess.run([program, "--replay", script], cwd=cwd, env=env,
                                capture_output=True, timeout=60)
    stderr = result.stderr.decode(errors="replace")
    if game == 1:
        (OUT / f"sf1-{attempt}.writes").write_text("".join(
            line + "\n" for line in stderr.splitlines() if line.startswith("disk-write ")))
    keys = script.read_bytes()
    lines = sources + ["script " + sha256(keys).hexdigest()]
    if mode in ("dock", "launch", "orbit", "edge"):
        lines.append(f"fixture {disk} {fixture_hash}")
    for line in stderr.splitlines():
        if line.startswith("replay "):
            # Paths can differ between installations of identical verified media.
            if line.startswith("replay 00000 file "):
                line = "replay 00000 file " + Path(line.split()[-1]).name
            lines.append(line)
    path = OUT / f"sf{game}-{attempt}.trace"
    path.write_text("\n".join(lines) + "\n")
    if result.returncode:
        raise SystemExit(f"SF{game} exited {result.returncode}, see {path}\n{stderr[-600:]}")
    compare(sources, identity(game))
    return lines, keys.decode()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=int, choices=[1, 2])
    parser.add_argument("--compare", type=Path, help="Previously saved trace")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--launch", dest="mode", action="store_const", const="launch",
                      help="Launch and maneuver from the temporary preflight fixture")
    mode.add_argument("--edge", dest="mode", action="store_const", const="edge",
                      help="Fly past the edge of a planet in SF1")
    mode.add_argument("--orbit", dest="mode", action="store_const", const="orbit",
                      help="Reenter orbit and maneuver again in SF1")
    mode.add_argument("--dock", dest="mode", action="store_const", const="dock",
                      help="Test the SF1 cockpit using a temporary preflight fixture")
    mode.add_argument("--options", dest="mode", action="store_const", const="options",
                      help="Resume, move and save to RAM in SF1")
    mode.add_argument("--personnel", dest="mode", action="store_const", const="personnel",
                      help="Check SF1 starport and Personnel backgrounds")
    mode.add_argument("--config", dest="mode", action="store_const", const="config",
                      help="Buy two cargo pods in SF1 and return to the starport")
    mode.add_argument("--burst", dest="mode", action="store_const", const="burst",
                      help="Four short Right taps at 80 ms intervals")
    mode.add_argument("--hold", dest="mode", action="store_const", const="hold",
                      help="Release a held arrow during a stride and check for queued repeats")
    mode.add_argument("--walk", dest="mode", action="store_const", const="walk", help="Measure sixteen starport strides")
    mode.add_argument("--idle", dest="mode", action="store_const", const="idle", help="Wait an extra minute before Escape")
    args = parser.parse_args()
    if args.mode in ("config", "personnel", "options", "dock", "orbit", "edge") and args.game != 1:
        parser.error(f"--{args.mode} requires SF1")
    baseline = args.compare.read_text().splitlines() if args.compare else None
    OUT.mkdir(parents=True, exist_ok=True)
    first, keys = run(args.game, 1, args.mode)
    second, _ = run(args.game, 2, args.mode)
    compare(first, second)
    if baseline is not None:
        compare(baseline, first)
    validate(args.game, first, keys, args.mode)
    print(f"SF{args.game}: two matching runs, {len(first)} records, {first[-1]}")


if __name__ == "__main__":
    main()
