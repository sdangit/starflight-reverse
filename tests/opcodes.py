"""Inventory SF1 threaded dispatch against the preprocessed SDL interpreter."""
from bisect import bisect_right
from collections import Counter, defaultdict
import csv
from pathlib import Path
import re
import sys

from write_paths import Index, check

# Explicitly reviewed limitations beyond syntactic case coverage.
REVIEW = {
    0x16d9: "partial BIOS/DOS services",
    0x01fa: "8086 vector and DIV results, no general interrupt dispatch",
    0x0d56: "Tandy and EGA register latches only",
    0x0d65: "video register reads only",
    0x92ef: "EGA register latch only",
    0x8e4f: "logical pixels on the SDL EGA page",
    0xec0c: "packed region via SDL palette indices",
    0xf050: "packed region via SDL palette indices",
    0x937b: "EGA color latch and logical pixel color",
}


def dispatch(path):
    # cc -E removes inactive branches and comments. Ignore labels in strings.
    text = re.sub(r'"(?:\\.|[^"\\])*"', '""', path.read_text())
    start, = re.finditer(r'\bswitch\s*\(\s*addr\s*\)\s*\{', text)
    default = re.search(r'\bdefault\s*:', text[start.end():])
    check(default is not None, "Missing default case")
    body = text[start.end():start.end()+default.start()]
    parts = re.split(r'\bcase\s+(0x[\da-fA-F]+)\s*:', body)
    check(len(parts)//2 == len(re.findall(r'\bcase\b', body)) and 'switch' not in body,
          "Unrecognized dispatch syntax")
    handlers = {}
    pending = []
    for label, code in zip(parts[1::2], parts[2::2]):
        pending.append(int(label, 16))
        if code.strip():
            for address in pending:
                handlers[address] = code.strip()
            pending.clear()
    check(not pending and 0x224c in handlers and 0x1692 in handlers, "Incomplete Call switch")
    return handlers


def inventory(idx):
    # Step reads a code-field address, two bytes before the word's parameter field.
    codes = idx.codes
    segments = {idx.cell(u, idx.units[u][0]): u for u in idx.words if u != "base"}
    check(len(segments) == len(idx.words)-1, "Duplicate overlay segment")
    for (u, p), op in codes.items():
        check(idx.cell(u, p-2) == op, f"Bad code field {u}:{p:04x}")
    for (u, p), (kind, target) in sorted(idx.refs.items()):
        dest = u if (u, target) in codes else "base"
        if (dest, target) not in codes:
            # Infer a target only when there is one loader in this base
            # wrapper before the call and its segment matches a known unit.
            if u == "base":
                first = idx.starts[u][bisect_right(idx.starts[u], p)-1]
                loaders = {a for site in range(first, p)
                           for k, a in [idx.refs.get((u, site), ("", 0))]
                           if k == "C" and codes.get(("base", a)) == 0x83f8}
                if len(loaders) == 1:
                    dest = segments.get(idx.cell("base", loaders.pop()))
            if (dest, target) not in codes:
                yield u, p, "unresolved", "", target
                continue
        yield u, p, "direct" if kind == "C" else "reference", dest, target
        if kind != "C":
            continue
        if codes[dest, target] == 0x17b7:
            slot = 0x78c + idx.cell(dest, target)
            initial = idx.cell("base", slot)
            check(("base", initial) in codes, f"Unknown initial vector {slot:04x}")
            yield u, p, "initial", "base", initial
        if target in (0x1675, 0x1684, 0x84d0) and idx.refs.get((u, p-4)) == ("C", 0x175f):
            # LIT followed by CFAEXEC, EXECUTE or MODULE. CFAEXEC takes a CFA.
            literal = idx.cell(u, p-2) + (2 if target == 0x1675 else 0)
            dest = u if (u, literal) in codes else "base"
            if (dest, literal) in codes:
                yield u, p, "literal", dest, literal
            else:
                yield u, p, "unresolved-literal", "", literal


def classify(idx, op, unit, handlers):
    if op not in handlers:
        # E8 rel16 to the shared DOES> runtime used by ParameterCall.
        data = "base" if op < idx.units[unit][0] else unit
        if (idx.cell(data, op) & 255 == 0xe8 and
                (op + 3 + idx.cell(data, op+1)) & 65535 == 0x1649):
            return "missing", "CALL 1649"
        return "missing", ""
    code = handlers[op]
    if op in REVIEW:
        return "review", REVIEW[op]
    if code == "break;":
        return "review", "empty case"
    if re.search(r'\bexit\s*\(|\breturn\s+ERROR\b', code):
        return "guard", "contains an error exit"
    return "present", ""


def check_indirect_paths(idx):
    # Scan at every byte boundary, even in data and across adjacent cells.
    # Counts are tripwires for re-review, not confidence scores.
    for address, expected in [(0x1536, (2,1)), (0x1772, (2,1)), (0x4a0c, (0,4)),
                              (0xb40e, (6,61)), (0x84fa, (0,0)), (0xe10c, (0,0))]:
        units = ("base", "LP-OV") if address == 0xe10c else idx.words
        for value, total in zip((address-2, address), expected):
            pattern = value.to_bytes(2, "little")
            hits = sum(idx.units[u][1].count(pattern) for u in units)
            check(hits == total, f"Recheck raw references to {value:04x}: {hits}")
    check(idx.cell("base", 0xa29) == 0xb46f and
          idx.refs["base", 0xb471] == ("C", 0xb439) and
          idx.refs["base", 0xb453] == ("C", 0x175f) and
          idx.cell("base", 0xb455) == 0xb40e, "Keyboard installation changed")
    check(sum(u == "LP-OV" and op == 0xe114 for (u, _), op in idx.codes.items()) == 4,
          "LP-OV defining word changed")
    for target in (0xd875, 0xd5fa, 0xd603):
        check(all(not (origin <= target-2 < origin+len(data)) for origin, data in
                  (idx.units[u] for u in idx.words)), f"Recheck unmapped {target:04x}")


def main():
    path = Path(sys.argv[1])
    handlers = dispatch(path)
    idx = Index(1)
    check_indirect_paths(idx)
    words = defaultdict(list)
    for (u, p), op in idx.codes.items():
        words[op].append((u, p))
    flags = {}
    examples = {op: min(defs, key=lambda pair: (pair[0] != "base", pair))
                for op, defs in words.items()}
    for op, (unit, _) in examples.items():
        flags[op] = classify(idx, op, unit, handlers)
    counts = defaultdict(Counter)
    callers = defaultdict(set)
    addresses = {}
    unresolved = 0
    with (path.parent / "sf1-sites.csv").open("w", newline="") as fp, \
            (path.parent / "sf1-gaps.csv").open("w", newline="") as gaps:
        sites = csv.writer(fp, lineterminator="\n")
        missing_sites = csv.writer(gaps, lineterminator="\n")
        header = "caller_unit,site,caller,kind,word_unit,word_addr,word,opcode,status".split(",")
        sites.writerow(header)
        missing_sites.writerow(header)
        for u, p, kind, dest, target in inventory(idx):
            op = idx.codes.get((dest, target))
            if op is None:
                unresolved += 1
            else:
                counts[op][kind] += 1
                callers[op].add(u)
                if kind == "direct":
                    addresses[u, p] = op
            row = [u, f"{p:04x}", idx.owner(u, p), kind, dest, f"{target:04x}",
                   idx.words[dest][target] if dest else "", f"{op:04x}" if op is not None else "",
                   flags[op][0] if op is not None else "unresolved"]
            sites.writerow(row)
            if op not in handlers:
                missing_sites.writerow(row)
    # Reproduce the reported failures using the original call cells.
    for unit, site, op in [("SHIPGRPH-OV", 0xee87, 0x4af3), ("GAME-OV", 0xe17e, 0x6cd6),
                           ("base", 0xa5e7, 0x90ad), ("base", 0x9b88, 0x9aba),
                           ("base", 0x4929, 0x4910)]:
        check(addresses.get((unit, site)) == op, f"Regression {unit}:{site:04x}")
    out = csv.writer(sys.stdout, lineterminator="\n")
    out.writerow("opcode,status,example_unit,example_word,definitions,direct,reference,literal,initial,callers,note".split(","))
    missing = set(words) - handlers.keys()
    for op, defs in sorted(words.items()):
        u, p = examples[op]
        status, note = flags[op]
        out.writerow([f"{op:04x}", status, u, idx.words[u][p], len(defs),
                      *(counts[op][k] for k in ("direct", "reference", "literal", "initial")),
                      " ".join(sorted(callers[op])), note])
    direct = [op for op in missing if counts[op]["direct"]]
    print(f"SF1: {len(idx.codes)} definitions, {len(words)} code addresses, {len(missing)} missing, "
          f"{len(direct)} with {sum(counts[op]['direct'] for op in direct)} direct sites, "
          f"{unresolved} unresolved targets", file=sys.stderr)


if __name__ == "__main__":
    main()
