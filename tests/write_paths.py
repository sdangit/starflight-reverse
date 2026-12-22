"""Index disk-related Forth references from verified originals, before C generation."""

import argparse
from bisect import bisect_right
from collections import Counter, defaultdict
import csv
from hashlib import sha256
import os
import re
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

from write_inventory import ROOT, references

GATES = {"INTERRUPT", "DOSCALL", "FCBCALL"}
FOLLOW = {"SEC-I/O", "[R/W]", "[DIRECT]", "[FILE]", "<MOUNT>", "R/W'S",
          "DR0", "DR1", "DR2", "DR3", "MAKE", "WRITE-R", "WRITE-RANDOM",
          "WRITENE", "WRITENEXT", "MAKE<NA", "MAKE<NAME>", "R/W", "W3753", "W3783", "W37D3"}
LOCAL = {"MODGAME": {"WF194", "WF259", "WDE7E", "WF13C", "WF168", "WF1C5"},
         "COMMSPEC-OV": {"WEA63"}}
SERVICES = {0x13: "delete", 0x15: "sequential write", 0x16: "create/truncate",
            0x22: "random write", 0x0d: "disk reset", 0x4b: "load/exec"}


def check(condition, message):
    if not condition:
        raise ValueError(message)


def steps(idx, unit, pc, names):
    for name in names.split():
        check(idx.name(unit, pc) == name and idx.refs[unit, pc][0] == "C",
              f"{unit} {pc:04x}: expected {name}, found {idx.name(unit,pc)}")
        pc += {"LIT":4, "2LIT":6}.get(name, 2)


def u16(data, offset):
    return int.from_bytes(data[offset:offset+2], "little")


def images(game):
    a, b = references(game).values()
    exe = f"starflt{game}-in/STARFLT{'2' if game == 2 else ''}.COM"
    code = (ROOT / exe).read_bytes()
    manifest = (ROOT / f"docs/media/starflight{game}.sha256").read_text().splitlines()
    check(f"{sha256(code).hexdigest()}  {exe}" in manifest, f"Wrong baseline: {exe}")
    units = {"base": (256, code)}
    joined = a + b
    entries = {}
    for i in range(u16(a, 17)):
        p = i // 48 * 1024 + i % 48 * 21
        name = a[p:p+12].decode("ascii").strip().lstrip("*")
        start, end = u16(a, p+13)*16, (u16(a, p+15)+1)*16
        entries[i] = (name, start, end, u16(a, p+17), a[p+19])
        data = joined[start:end]
        if len(data) >= 18 and u16(data, 0)*16 == start and u16(data, 2)*16 == len(data):
            units[name] = (u16(data, 4), data)
    return units, entries, b


def disassemble(game, flip=()):
    # The regular disassembler also emits C. Isolate all of its outputs.
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        inp = f"starflt{game}-in"
        if flip:
            check(game == 1, "Only SF1 supports the overlay mutation probe")
            (root / inp).mkdir()
            for name in ("STARFLT.COM", "STARA.COM", "STARB.COM"):
                data = bytearray((ROOT / inp / name).read_bytes())
                if name == "STARB.COM":
                    for offset in flip:
                        check(0 <= offset < len(data), "Invalid STARB mutation offset")
                        data[offset] ^= 0xff
                (root / inp / name).write_bytes(data)
        else:
            (root / inp).symlink_to(ROOT / inp)
        for part in ("data", "common", "overlays"):
            (root / f"starflt{game}-out" / part).mkdir(parents=True)
        tool = ROOT / f"dist/tools/sf{game}/disasOV{game}"
        subprocess.run([tool], cwd=root, env=dict(os.environ, SF_CODE_INDEX="code.tsv"),
                       stdout=subprocess.DEVNULL, check=True)
        return (root / "code.tsv").read_text(encoding="latin1").split("\n")


class Index:
    def __init__(self, game):
        self.game = game
        self.units, self.entries, self.b = images(game)
        self.words = defaultdict(dict)
        self.codes = {}
        self.fields = {}
        self.refs = {}
        self.ints = {}
        self.asm = {}
        self.variables = {}
        self.index = disassemble(game)
        for line in self.index:
            if not line:
                continue
            unit, kind, site, value, *label = line.split("\t", 4)
            site, value = int(site, 16), int(value, 16)
            if kind == "W":
                self.codes[unit, site] = value
                self.words[unit][site] = label[0] or f"W{site:04X}"
                if value == (0x73ea if game == 1 else 0x7394):
                    origin, data = self.units[unit]
                    self.fields[unit, site] = data[site-origin:site-origin+6]
            elif kind == "V":
                self.variables[unit, site] = value
            elif kind == "A":
                self.asm[unit, site] = value
            elif kind == "I":
                self.ints[unit, site] = value
            else:
                check(self.cell(unit, site) == value - (2 if kind == "C" else 0),
                      f"Reference mismatch {unit} {site:x}")
                self.refs[unit, site] = (kind, value)
        self.starts = {u: sorted(w) for u, w in self.words.items()}
        check(len(self.starts) == (53 if game == 1 else 66), "Missing units")

    def cell(self, unit, site):
        origin, data = self.units[unit]
        check(0 <= site-origin <= len(data)-2, f"Outside {unit} at {site:x}")
        return u16(data, site-origin)

    def name(self, unit, site):
        ref = self.refs.get((unit, site))
        if not ref:
            return None
        address = ref[1]
        return self.words["base"].get(address) or self.words[unit].get(address)

    def owner(self, unit, site):
        starts = self.starts[unit]
        n = bisect_right(starts, site)
        if not n:
            return "?"
        addr = starts[n-1]
        return f"{self.words[unit][addr]}@{addr:04x}"

    def rows(self):
        for (unit, site), (kind, addr) in self.refs.items():
            name = self.name(unit, site)
            detail = ""
            arg = ""
            if name in GATES:
                if self.name(unit, site-4) == "LIT":
                    number = self.cell(unit, site-2)
                    arg = f"{number:02x}"
                    if name != "INTERRUPT":
                        detail = SERVICES.get(number, "other DOS")
                    elif number == 0x13:
                        detail = "BIOS sector I/O"
                else:
                    detail = "dynamic argument"
            elif name == "LIT":
                addr = self.cell(unit, site+2)
                name = self.words["base"].get(addr)
                if name not in ("[DIRECT]", "[FILE]"):
                    continue
                kind = "L"
            elif name == "R/W":
                arg = self.name(unit, site-2)
                detail = {"0": "write", "1": "read"}.get(arg, "unknown flag")
            elif name not in FOLLOW and not (self.game == 2 and name in LOCAL.get(unit, ())):
                continue
            yield unit, site, kind, name, f"{addr:04x}", arg, detail
        slot = 0x78c + self.cell("base", 0x6dd)
        target = self.cell("base", slot)
        check(target == 0x36d7, "Unexpected initial R/W handler")
        yield "base", slot, "V", self.words["base"][target], f"{target:04x}", "", "initial R/W"
        for number in range(4):
            site = 0x2d87 + 2*number
            value = self.cell("base", site)
            name = self.words["base"].get(value, "?")
            yield "base", site, "V", name, f"{value:04x}", "", f"initial R/W'S slot {number}"
        # A raw signature is only a candidate. In BLT-OV one is a Forth operand.
        for unit in self.starts:
            origin, data = self.units[unit]
            for match in re.finditer(rb"\xcd[\x13\x21\x26]", data):
                site = origin + match.start()
                if (unit, site) not in self.ints:
                    note = "LIT operand" if self.name(unit, site-2) == "LIT" else "unresolved"
                    yield unit, site, "B", "byte pattern", "", f"{data[match.start()+1]:02x}", note
        for (unit, site), number in self.ints.items():
            check(self.cell(unit, site) == (number << 8 | 0xcd), "INT mismatch")
            yield unit, site, "I", "INT", "", f"{number:02x}", "initial vector"


WIDTHS = {"C!": 1, "C!_2": 1, "!_3": 2, "!_2": 2, "+!_2": 2, "1.5!": 3, "2!": 4}


def field_rows(index):
    for (unit, pc), (kind, target) in index.refs.items():
        if kind != "C":
            continue
        key = ("base", target) if ("base", target) in index.fields else (unit, target)
        if key not in index.fields:
            continue
        desc = index.fields[key]
        table, offset, size, stride = desc[:4]
        start = u16(desc, 4)*16
        name, first, end, count, width = index.entries[table]
        op = index.name(unit, pc+2)
        flags = []
        if start != first or width != stride:
            flags.append("layout mismatch")
        if op in WIDTHS:
            if size != WIDTHS[op]:
                flags.append("store width mismatch")
            if offset + WIDTHS[op] > stride:
                flags.append("past record")
        elif op in ("C@", "@", "1.5@", "2@"):
            continue
        else:
            flags.append("follow address")
        note = f"{name}+{offset} size {size} then {op or '?'}"
        yield unit, pc, "F", index.name(unit, pc), f"{target:04x}", "", ", ".join([note]+flags)


def record(entries, table, number, offset, length):
    """The record locator packs only complete records into each 1 KiB block."""
    name, start, end, count, width = entries[table]
    check(0 <= number < count and 0 <= offset <= offset+length <= width, name)
    initial = (1024 - start % 1024) // width
    if number < initial:
        pos = start + number * width
    else:
        blocks, index = divmod(number - initial, 1024 // width)
        pos = (start // 1024 + 1 + blocks)*1024 + index*width
    check(256000 <= pos and pos+width <= end, name)
    return pos - 256000 + offset


def box_store(index):
    """Conditional on successful creation, insertion and selection of the new child."""
    unit = "VITA-OV"
    pc = 0xf488 if index.game == 1 else 0xf4b4
    for delta, word in [(-38, "LIT"), (-34, "LIT"), (-30, "ICREATE"),
                        (-26, "IINSERT"), (-10, "IOPEN"), (-2, "0")]:
        check(index.name(unit, pc+delta) == word, f"Unexpected BOX path at {pc+delta:x}")
    table, child = (index.cell(unit, pc+d) for d in (-36, -32))
    desc = index.fields[unit, index.refs[unit, pc][1]]
    width = WIDTHS[index.name(unit, pc+2)]
    check((table, child, desc[:4], width) == (11, 44, bytes([11, 17, 2, 16]), 2),
          "Unexpected BOX layout")
    start = record(index.entries, table, child, 0, 1) + desc[1]
    check(start == record(index.entries, table, child+1, 1, width), "BOX boundary")
    check(index.b[start-1:start+10] == b"EVALUATIONS", "Unexpected BOX 45")
    file = "STARB.COM" if index.game == 1 else "STAR2B.COM"
    yield unit, pc+2, "S", file, "", "", "if BOX 44 selected, zero BOX 45 +1", start, start+width, 2


def sf2_stores(index):
    """Check two specific straight-line fragments, including inline operands."""
    unit = "COMMSPEC-OV"
    def decode(pc, expected):
        args = []
        for word in expected.split():
            check(index.name(unit, pc) == word, f"{unit} {pc:x}: expected {word}")
            pc += 2
            if word in ("LIT", "2LIT"):
                value = index.cell(unit, pc)
                pc += 2
                if word == "2LIT":
                    value += index.cell(unit, pc) << 16
                    pc += 2
                args.append(value)
        return args

    decode(0xe5e2, ">C+S PHRASE$ LSCAN $! LSCAN COUNT ICLOSE EXIT")
    table, offset, source, artifact, number = decode(
        0xea63, "6 LIT 1 @RECORD LIT + C!_2 UPDATE SAVE-BU 2LIT WE5E2 "
                "LIT LIT @RECORD SWAP CMOVE_2 UPDATE SET-CUR EXIT")
    check(index.cell("base", 0x3b99) == 6, "BUTTONS value")
    # PHRASE$ descriptor stores the class and byte offset in adjacent bytes.
    count_address = source + (index.cell("base", 0xbbcd) >> 8)
    length = index.b[count_address]
    button = record(index.entries, table, 1, offset, 1)
    dest = record(index.entries, artifact, number, 0, length)
    check((button, dest, count_address, length) == (196097, 187296, 154916, 24),
          "Unexpected SF2 record layout")
    for pc, start, data, note in [
        (0xea73, button, bytes([6]), "BUTTONS, explicit SAVE-BU follows"),
        (0xea8d, dest, index.b[count_address+1:count_address+1+length],
         "ARTIFACT, reference phrase, UPDATE follows")]:
        changed = sum(a != b for a, b in zip(data, index.b[start:start+len(data)]))
        yield unit, pc, "S", "STAR2B.COM", "", "", note, start, start+len(data), changed


def lastsave(index):
    unit = "MODGAME"
    origin, data = index.units[unit]
    for site, name in [(0xf276, "WF194"), (0xf278, "WF1C5"), (0xf27a, "OR"),
                       (0xf27c, "0BRANCH"), (0xf280, "WF13C"), (0xf282, "WF168"),
                       (0xf1bb, "FCBCALL"), (0xf1bd, "DROP"), (0xdee8, "WRITENE")]:
        check(index.name(unit, site) == name, f"Unexpected MODGAME word at {site:x}")
    check(index.cell(unit, 0xf1b9) == 0x13 and
          data[0xf19a-origin:0xf1a7-origin].lower() == b"\x0clastsave.svb", "Delete target")
    yield unit, 0xf1bb, "D", "LASTSAVE.SVB", "", "", "delete attempted before space test"
    for site, letter in [(0xf13c, "A"), (0xf168, "B")]:
        count = index.cell(unit, site+4)
        size = index.cell(unit, site+8)
        target = "LASTSAVE.SV" + letter
        pair = f"STAR2{letter}.COM {target}".encode()
        pos = site+12-origin
        check(data[pos] == len(pair) and data[pos+1:pos+1+len(pair)].upper() == pair,
              f"Copy pair at {site:x}")
        check(index.name(unit, site+2) == index.name(unit, site+6) == "LIT"
              and index.name(unit, site+38) == "WDE7E", "Copy operands")
        length = (ROOT / f"starflt2-in/STAR2{letter}.COM").stat().st_size
        check(length % size == 0, "Partial final record")
        yield unit, site, "T", target, "", "", f"{count} x {size} cap, full reference copy", 0, min(count*size, length), ""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=int, choices=(1, 2))
    game = parser.parse_args().game
    index = Index(game)
    rows = sorted(index.rows())
    rows.extend(sorted(field_rows(index)))
    rows.extend(box_store(index))
    if game == 2:
        rows.extend(sf2_stores(index))
        rows.extend(lastsave(index))
    out = csv.writer(sys.stdout, lineterminator="\n")
    out.writerow(["unit", "site", "nearest_word", "kind", "target", "wordp", "literal_hex", "note",
                  "start", "end_exclusive", "baseline_changes"])
    for unit, site, kind, name, addr, arg, detail, *bounds in rows:
        out.writerow([unit, f"{site:04x}", index.owner(unit, site), kind, name, addr, arg, detail,
                      *(bounds or ["", "", ""])])
    print(f"SF{game}: {len(index.starts)} units, {Counter(k for k, v in index.refs.values())}, "
          f"{len(index.ints)} decoded interrupts", file=sys.stderr)


if __name__ == "__main__":
    main()
