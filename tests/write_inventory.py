"""Partition reference images and attribute optional SF_TRACE events and snapshots."""

import argparse
import csv
from collections import defaultdict
from hashlib import sha256
from pathlib import Path
import re
from struct import unpack_from
import sys

ROOT = Path(__file__).resolve().parents[1]


def references(game):
    manifest = (ROOT / f"docs/media/starflight{game}.sha256").read_text().splitlines()
    hashes = {name: digest for digest, name in (line.split(maxsplit=1) for line in manifest)}
    images = {}
    for suffix in ("A", "B"):
        name = f"STAR{'2' if game == 2 else ''}{suffix}.COM"
        path = f"starflt{game}-in/{name}"
        data = (ROOT / path).read_bytes()
        if sha256(data).hexdigest() != hashes[path]:
            raise ValueError(f"Wrong baseline: {path}")
        images[name] = data
    return images


def candidates(game, overlays):
    """Conservative leads. Adjacency alone cannot prove reachability."""
    base = ROOT / f"starflt{game}-out"
    stores = defaultdict(list)
    saves = defaultdict(list)
    for path in [base / "starflt.c", *sorted((base / "overlays").glob("*.c"))]:
        lines = path.read_text(errors="replace").splitlines()
        last = None
        for i, line in enumerate(lines, 1):
            if line.startswith("void "):
                last = None
            if "// Overlay " in line:
                last = line.split("// Overlay ")[1].strip()
            if re.match(r"\s+SAVE_dash_OV(?:ERLAY)?\(\);", line):
                target = last or path.stem
                if target in overlays:
                    saves[target].append(f"{path.stem}:{i}")
            field = re.match(r"\s+LoadData\(.*\); // from '([^']+)'", line)
            if field and re.match(r"\s+(?:Store_[23]|C_ex_|C_ex__2|_1_dot_5_ex_|_plus__ex__2|_2_ex_|StoreD)\(\);", lines[i]):
                stores[field[1].replace("_", "-")].append(f"{path.stem}:{i}")
    return stores, saves


def partition(game, images):
    a, b = images.values()
    joined = a + b
    overlays = {p.stem for p in (ROOT / f"starflt{game}-out/overlays").glob("*.c")}
    stores, saves = candidates(game, overlays)
    ranges = []
    seen = set()
    for i in range(unpack_from("<H", a, 17)[0]):
        pos = i // 48 * 1024 + i % 48 * 21
        name = a[pos:pos+12].decode("ascii").strip()
        first, last = unpack_from("<HH", a, pos+13)
        if (first == last == 0) or first == last + 1:
            continue  # Logical records with no physical allocation.
        start, end = first * 16, (last + 1) * 16
        if not (4096 <= start < end <= len(joined)) or start < len(a) < end:
            raise ValueError(f"Invalid allocation at {i}")
        label = name.lstrip("*")
        evidence = []
        if label in overlays:
            if unpack_from("<HH", joined, start) != (first, last-first+1):
                raise ValueError(f"Overlay header disagrees with directory: {name}")
            seen.add(label)
            kind = "overlay"
            evidence = saves[label]
        elif name in ("SAVE", "INSTANCE"):
            kind = name.lower()
        elif game == 2 and name in ("ARTIFACT", "BUTTONS"):
            kind = "explicit record store"
            evidence = ["COMMSPEC-OV:1289" if name == "ARTIFACT" else "COMMSPEC-OV:1280"]
        elif name in stores:
            kind = "field store candidate"
            evidence = stores[name]
        else:
            kind = "unclassified"
        ranges.append((start, end, f"{i:02X} {name}", kind, " ".join(evidence)))
    if seen != overlays:
        raise ValueError(f"Missing overlays: {overlays-seen}")

    # Split at every endpoint. Retain aliases and nested ranges without
    # counting their bytes twice, including names with different directory IDs.
    for filename, base, length in ((list(images)[0], 0, len(a)), (list(images)[1], len(a), len(b))):
        bounds = {0, 4080, 4084, 4086, 4088, 4090, 4092, 4096, length}
        bounds.update(x-base for span in ranges for x in span[:2] if base < x < base+length)
        keys = sorted(bounds)
        for lo, hi in zip(keys, keys[1:]):
            if lo < 4096:
                field = {0: "directory", 4080: "signature", 4084: "timestamp", 4086: "checksum",
                         4088: "save flag", 4090: "version", 4092: "reserved"}[lo]
                yield filename, lo, hi, field, "header", ""
                continue
            matches = [r for r in ranges if r[0] <= base+lo < r[1]]
            if matches:
                yield filename, lo, hi, *(" | ".join(dict.fromkeys(r[k] for r in matches)) for k in (2,3,4))
            else:
                yield filename, lo, hi, "(gap)", "unallocated by directory", ""


def trace_file(path, images, written, changed):
    events = 0
    for line in path.read_text(errors="replace").splitlines():
        if not line.startswith("disk-write "):
            continue
        _, name, start, length, *diffs = line.split()
        if name in ("LASTSAVE.SVA", "LASTSAVE.SVB"):
            continue  # Separate destinations, outside the two image address spaces.
        start, length = int(start), int(length)
        if name not in images or not 0 <= start < start+length <= len(images[name]):
            raise ValueError(line)
        written[name][start:start+length] = bytes([1])*length
        for span in diffs:
            lo, hi = map(int, span.split("-"))
            if not start <= lo < hi <= start+length:
                raise ValueError(line)
            changed[name][lo:hi] = bytes([1])*(hi-lo)
        events += 1
    if not events:
        raise ValueError(f"No source disk writes in {path}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=int, choices=(1, 2))
    parser.add_argument("--trace", type=Path, action="append", default=[])
    parser.add_argument("--pair", nargs=2, type=Path, action="append", default=[], metavar=("A", "B"))
    args = parser.parse_args()
    images = references(args.game)
    written, changed, final = [{k: bytearray(len(v)) for k,v in images.items()} for _ in range(3)]
    for path in args.trace:
        trace_file(path, images, written, changed)
    for pair in args.pair:
        for (name, original), path in zip(images.items(), pair):
            other = path.read_bytes()
            if len(other) != len(original):
                raise ValueError(f"Unexpected size: {path}")
            for i, (old, new) in enumerate(zip(original, other)):
                if old != new:
                    final[name][i] = 1
    out = csv.writer(sys.stdout, lineterminator="\n")
    out.writerow(["file","start","end_exclusive","length","directory_id_and_name","classification",
                  "source_sites"] + (["written_bytes","changed_during_trace"] if args.trace else [])
                 + (["different_from_baseline"] if args.pair else []))
    for name, lo, hi, label, kind, sites in partition(args.game, images):
        row = [name,lo,hi,hi-lo,label,kind,sites]
        if args.trace:
            row.extend([written[name].count(1,lo,hi),changed[name].count(1,lo,hi)])
        if args.pair:
            row.append(final[name].count(1,lo,hi))
        out.writerow(row)


if __name__ == "__main__":
    main()
