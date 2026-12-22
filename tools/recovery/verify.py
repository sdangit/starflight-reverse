"""Check reviewed SF1 source correspondences independently of OCR."""
from bisect import bisect_right
import csv
import io
import re
import sys

from extract import OUT, ROOT, extract
from triage import COLUMNS, stores
sys.path.insert(0, str(ROOT / "tests"))
from write_paths import Index, check, images

DISK = "sage/src/Disk-DEHEAD.BLK/"
GAME = DISK + "GAME-OV.CMP"
UNIT = "GAME-OV"


def source(path):
    return (OUT / "text" / (path + ".txt")).read_text().splitlines()


def compare(units, unit, address, expected):
    origin, data = units[unit]
    offset = address - origin
    check(data[offset:offset + len(expected)] == expected, f"Mismatch at {unit}:{address:04x}")


def divide(idx):
    for name in ("ATZERO", "ATZEROA"):
        lines = source(DISK + name + ".CMP")
        check("0 POP 0 INC 0 PUSH" in lines[19], name)
        body = bytes.fromhex("58 40 50 " + " ".join(re.findall(r"([0-9A-F]{2}) C,", lines[20])))
        check(len(body) == 8, name)
        compare(idx.units, "base", 0x1c4, body)
        compare(images(2)[0], "base", 0x1c4, body)


# Reviewed direct calls in release order. Keep release additions visible here.
CALLS = [
    (829, 0xecc2, "DISK>ARR", "ARB 0 WDE6A ARRAYSPACE <DISK LOAD-CO EXIT"),
    (835, 0xecd2, "DSP>DISK", "OUTERSPACE 0 WDE5E WDE76 >DISK EXIT"),
    (840, 0xece0, "DISK>DSP", "OUTERSPACE 0 WDE5E WDE76 <DISK EXIT"),
    (851, 0xecee, "KERNSAVESIZE", "OVA @ WDE7E - EXIT"),
    (854, 0xecfa, "DISK>KRN", "@DS WDE7E WDE5A WECEE <DISK EXIT"),
    (857, 0xed08, "KRN>DISK", "@DS WDE7E WDE5A WECEE >DISK EXIT"),
    (867, 0xed16, "RTN>DISK", "WDE62 BLOCK_2 RETSAV UPDATE EXIT"),
    (870, 0xed22, "DISK>RTN", "WDE62 BLOCK_2 WDE86 LIT CMOVE EXIT"),
    (875, 0xed32, "PRM>DISK", "WDE66 BLOCK_2 PRMSAV UPDATE EXIT"),
    (878, 0xed3e, "DISK>PRM", "WDE66 BLOCK_2 PRMLOD EXIT"),
    (883, 0xed48, "DATASAVE", "WEAEE CKSUM OFF (RESTORE) WED08 WECD2 ARR>DISK WED32 WED16 CKSUM @ :CKSUM !_3 (SETUP) SAVE-BUFFERS EXIT"),
    (898, 0xed6a, "!:SAVE", ":SAVE !_3 EXIT"),
    (904, 0xed92, "CLRSAVE", "0 WED6A MOUNTB 0 WED6A SAVE-BUFFERS EXIT"),
    (906, 0xeda2, "@HOST", "WDFAA 0 (DO) I HOST @ (LOOP) (RESTORE) EXIT"),
    (909, 0xedb8, "!HOST", "0 WDFAA 1- (DO) I HOST !_3 -1 (+LOOP) CFIGARRAYS (SETUP) WE0B6 BLD-DIS BLD-MV SETDBUF EXIT"),
]


def reviewed(idx):
    lines = source(GAME)
    rows = []

    def record(n, addr, word, evidence):
        check(word in lines[n-1].split(), f"Missing {word} line {n}")
        rows.append((UNIT, f"{addr:04x}", idx.words[UNIT][addr], word, GAME, n, (n-1)//16, evidence))

    base = idx.entries[136][1] // 1024
    check(idx.entries[136][:2] == ("SAVE", 61*1024), "SAVE placement")
    values = [base + n for n in (0, 0, 51, 67, 68, 69)] + [4, 0, 16384, 1024, 0x3a48]
    for i, value in enumerate(values):
        addr = 0xde56 + 4*i
        word = lines[18+i].split("C:")[1].split()[0]
        check(idx.codes[UNIT, addr] == 0x2214 and idx.cell(UNIT, addr) == value, word)
        record(19+i, addr, word, f"constant run and value {value}")

    check(idx.codes[UNIT, 0xde86] == 0x1d29 and idx.cell(UNIT, 0xed2a) == 222, "RTNTEMP")
    record(36, 0xde86, "RTNTEMP", "variable used by 222-byte return image copy")

    # Expand C, bytes and the four relocations in the hand-assembled CREATE bodies.
    symbols = {"SP0": 0x78c, "R0": 0x78e, "RDROP": 0xde6e, "SDROP": 0xde72}
    for n, end, addr, word in [(738,744,0xeb4a,"PRMSAV"), (745,752,0xeb72,"PRMLOD"),
                                (755,760,0xebaa,"RETSAV"), (761,767,0xebd2,"RETJMP")]:
        body = bytearray()
        for byte, symbol in re.findall(r"\b([A-F0-9]{2}) C,|\b(SP0|R0|SDROP|RDROP) ,",
                                       " ".join(lines[n-1:end])):
            if byte:
                body.append(int(byte, 16))
            else:
                body.extend(symbols[symbol].to_bytes(2, "little"))
        check(body.endswith(bytes.fromhex("ad8bd8ff27")) and idx.codes[UNIT, addr] == addr, word)
        compare(idx.units, UNIT, addr, body)
        record(n, addr, word, f"{len(body)} identical bytes after relocation")

    for n, addr, word, expected in CALLS:
        starts = idx.starts[UNIT]
        end = starts[bisect_right(starts, addr)] - 2
        calls = [idx.name(UNIT, s) for s in range(addr, end, 2)
                 if idx.refs.get((UNIT, s), ("",))[0] == "C"]
        check(calls == expected.split(), f"{word} calls {calls}")
        record(n, addr, word, "reviewed role and release call sequence")
    return rows


def check_fields(idx):
    # Same symbol in C would make these two disjoint addresses indistinguishable.
    unit = "DPART-OV"
    check(idx.refs[unit,0xf026] == ("C",0xbc82) and
          idx.refs[unit,0xf3c7] == ("C",0xef6e) and
          idx.cell(unit,0xf3b5) == 61, "DPART field references changed")
    compare(idx.units, "base", 0xbc82, bytes([48,11,0]))
    compare(idx.units, unit, 0xef6e, bytes([61,27,1]))
    check(idx.name(unit,0xf026) == "PHRASE$" and
          idx.name(unit,0xf3c7) == "?ENCOUNTER-ON", "DPART names")
    hyper = source("sage/src/Disk-HYPER-OV.CMP/HYPER-OV.CMP")
    check("61 27 1 IFIELD: ?ENCOUNTER-ON" in hyper[75], "Encounter field source")
    # Flag future overlay names hiding a different resident class or offset.
    resident = {name.upper():p for p,name in idx.words["base"].items()
                if idx.codes["base",p] == 0x744d}
    for (u,p),op in idx.codes.items():
        name = idx.words[u][p].upper()
        if op == 0x744d and name in resident:
            check(idx.cell(u,p) == idx.cell("base",resident[name]), f"Field collision {u}:{name}")


def main():
    extract()
    idx = Index(1)
    divide(idx)
    check_fields(idx)
    inventory = io.StringIO()
    writer = csv.DictWriter(inventory, COLUMNS.split(), lineterminator="\n")
    writer.writeheader()
    writer.writerows(stores(idx))
    check(inventory.getvalue() == (ROOT/"docs/research/sf1-constant-stores.csv").read_text(),
          "Changed SF1 constant stores. Inspect build/recovery/constant-stores.csv after make recover-sources")
    rows = reviewed(idx)
    for unit, p, value in [("COMM-OV",0xdd6f,20000), ("COMM-OV",0xdd51,55),
                           ("HYPER-OV",0xd9c0,22), ("HYPER-OV",0xd9d8,12)]:
        check(idx.cell(unit, p) == value, f"{unit}:{p:04x}")
    check(idx.name("HYPER-OV", 0xe933) == "CSPEED"
          and idx.name("HYPER-OV", 0xe935) == "LIT"
          and idx.cell("HYPER-OV", 0xe937) == 0xd9d8
          and idx.name("HYPER-OV", 0xe939) == "!_3", "MAXSPEED write")
    buf = io.StringIO()
    writer = csv.writer(buf, lineterminator="\n")
    writer.writerow("unit address index_name source_name path line block evidence".split())
    writer.writerows(rows)
    if sys.argv[1:] == ["--csv"]:
        print(buf.getvalue(), end="")
    else:
        check(buf.getvalue() == (ROOT/"docs/research/sf1-source-map.csv").read_text(), "Source map drift")
        print(f"{len(rows)} SF1 mappings, 4 release literals, MAXSPEED write and both AT divide handlers checked")


if __name__ == "__main__":
    main()
