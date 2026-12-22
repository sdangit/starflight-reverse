"""Read-only comparison for the DOSBox captures described in docs/saves/save-compatibility.md."""

import argparse
from hashlib import sha256
from pathlib import Path
from struct import unpack_from


ROOT = Path(__file__).resolve().parents[1]
# Measured memory layouts, exclusive ends. Other builds or machines may differ.
RANGES = {
    1: ((62464, 104440), (114688, 131072), (133120, 176784)),
    2: ((76800, 118440), (129024, 161892), (180224, 244256)),
}


def report_timing(game, a):
    # Restrict the stack interpretation to the observed starport frames.
    stack, expected_sp, key, interval = {
        1: (132096, 0xf6c4, 72490, 72617),
        2: (179200, 0xf6c2, 87402, 87482),
    }[game]
    if unpack_from("<H", a, stack)[0] != expected_sp:
        print("Timing skipped (unrecognized parameter stack)")
        return
    # The vector table pushes high then low. The stack grows downwards.
    clock = stack + 1002 - (0xf6f4 - expected_sp) + 6
    print(f"Assuming starport frame, menu clock={unpack_from('<I', a, clock)[0]} ms")
    for name, pos in (("KEYTIME", key), ("LKEYTIM", key + 16),
                      ("REAL-MS", interval), ("LAST-UPDATE", interval + 16)):
        high, low = unpack_from("<HH", a, pos)
        print(f"{name}={(high << 16) | low} ms")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=int, choices=RANGES)
    parser.add_argument("a", type=Path)
    parser.add_argument("b", type=Path)
    args = parser.parse_args()
    game = args.game
    manifest = (ROOT / f"docs/media/starflight{game}.sha256").read_text().splitlines()
    refs = {name: digest for digest, name in (line.split(maxsplit=1) for line in manifest)}
    baseline = []
    pair = []
    for disk, path in zip("AB", (args.a, args.b)):
        name = f"starflt{game}-in/STAR{'2' if game == 2 else ''}{disk}.COM"
        original = (ROOT / name).read_bytes()
        if sha256(original).hexdigest() != refs[name]:
            parser.error(f"Reference hash mismatch for {name}")
        if path.stat().st_size != len(original):
            parser.error(f"Unexpected size for {path}")
        data = path.read_bytes()
        if data[:4084] != original[:4084] or data[4090:4096] != original[4090:4096]:
            parser.error(f"Unrecognized reference directory or signature in {path}")
        baseline.append(original)
        pair.append(data)

    print("Observed DOSBox layout only. This does not certify a loadable save.")
    for i, (original, data) in enumerate(zip(baseline, pair)):
        stamp, checksum, flag = unpack_from("<HHH", data, 4084)
        print(f"{'AB'[i]}  stamp={stamp:04x} checksum={checksum:04x} flag={flag}")
        changes = {j for j, (v, w) in enumerate(zip(original, data)) if v != w}
        print(f"  {len(changes)} changed bytes, {len(changes & set(range(4096)))} in header")
        changes.difference_update(range(4096))
        # Both games address A and B in a single paragraph address space.
        for block in range(4):
            for record in range(48):
                pos = block * 1024 + record * 21
                first, last = unpack_from("<HH", baseline[0], pos + 13)
                start = first * 16 - i * len(baseline[0])
                end = (last + 1) * 16 - i * len(baseline[0])
                if start < 4096 or end > len(data) or end <= start:
                    continue
                changed = changes.intersection(range(start, end))
                if changed:
                    name = baseline[0][pos:pos+12].decode("ascii", "replace").strip()
                    print(f"  {name}  {len(changed)} changed, first {min(changed)}, last {max(changed)}")
                    changes -= changed
        if changes:
            print(f"  {len(changes)} unassigned, first {min(changes)}, last {max(changes)}")

    a = pair[0]
    total = sum(sum(a[start:end]) for start, end in RANGES[game]) & 0xffff
    stored = unpack_from("<H", a, 4086)[0]
    print(f"A computed={total:04x} stored={stored:04x} match={total == stored}")
    ret = 131072 if game == 1 else 178176
    for label, start, length in (("BP", ret, 222), ("SP", ret + 1024, 1002)):
        value = unpack_from("<H", a, start)[0]
        blank = a[start:start+length] == b" " * length
        print(f"{label}={value:04x} stack block blank={blank}")
    report_timing(game, a)


if __name__ == "__main__":
    main()
