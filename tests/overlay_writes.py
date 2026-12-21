"""Compare replayed SF1 writes with the original decoded overlay bytes."""
import csv
import sys
from replay import OUT
from write_paths import Index, check, disassemble


def main():
    idx = Index(1)
    offsets = set()
    out = csv.writer(sys.stdout, lineterminator="\n")
    out.writerow(["route","overlay","transferred","changed","header","code_field",
                  "reference","x86","variable","unclassified","changed_guest_ranges_inclusive"])
    for mode in ("", "config-", "options-", "dock-", "launch-", "orbit-"):
        first, second = [(OUT / f"sf1-{mode}{n}.writes").read_text() for n in (1,2)]
        check(first and first == second, f"Unstable disk writes in {mode}")
        changed, written = set(), set()
        for row in first.splitlines():
            _, name, start, size, *runs = row.split()
            base = {"STARA.COM":0, "STARB.COM":256000}[name]
            start, size = int(start), int(size)
            written.update(range(base+start, base+start+size))
            for run in runs:
                a, b = map(int, run.split("-"))
                check(start <= a < b <= start+size, "Invalid write trace")
                changed.update(range(base+a, base+b))
        for unit in sorted(set(idx.words) - {"base"}):
            origin, data = idx.units[unit]
            disk = idx.cell(unit, origin)*16
            transferred = written.intersection(range(disk, disk+len(data)))
            if not transferred:
                continue
            hits = {p-disk+origin for p in transferred & changed}
            offsets.update(p-256000 for p in transferred & changed)
            variables = {p+i for (u,p),n in idx.variables.items() if u == unit for i in range(n)}
            header = set(range(origin, origin+18))
            codes = {p-i for p in idx.words[unit] for i in (1,2)}
            refs = {p+i for u,p in idx.refs if u == unit for i in (0,1)}
            asm = {p+i for (u,p),n in idx.asm.items() if u == unit for i in range(n)}
            runs = []
            for p in sorted(hits):
                if not runs or p != runs[-1][1]+1:
                    runs.append([p,p])
                runs[-1][1] = p
            out.writerow([mode.rstrip("-") or "port", unit, len(transferred), len(hits),
                          *(len(hits & mask) for mask in (header,codes,refs,asm,variables)),
                          len(hits - header - codes - refs - asm - variables),
                          " ".join(f"{a:04x}-{b:04x}" for a,b in runs)])

    check(offsets and disassemble(1, offsets) == idx.index,
          "Decoded index changed when inverting observed overlay mutations")
    print(f"SF1: inverted {len(offsets)} distinct overlay bytes in a disposable copy, "
          "same decoded index", file=sys.stderr)


if __name__ == "__main__":
    main()
