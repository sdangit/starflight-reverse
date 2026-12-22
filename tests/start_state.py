"""Read-only DOS starting-state evidence for the archived Starflight trios."""
import csv
from hashlib import sha256
from pathlib import Path
import re
import sys

from write_inventory import ROOT
from write_paths import check, u16


def pointer(b, p):
    return int.from_bytes(b[p:p+3], "little")


def tree(b, first, end):
    """Walk circular instance lists, including inactive items, without following stale payload."""
    seen = {}
    shared = []
    pending = [(first + 6, ())]
    while pending:
        head, parent = pending.pop()
        if head in seen:
            check(seen[head][:-1] == parent, "Shared list under different classes")
            shared.append(head)
            continue
        p = head
        while True:
            check(first+6 <= p <= end-11 and p not in seen, f"Bad instance link {p:x} {first} {end} {seen.get(p)} {parent}")
            nxt, prev, child = (pointer(b, p+i) for i in (0, 3, 6))
            check(pointer(b, nxt+3) == p and pointer(b, prev) == p, f"Broken ring {p:x}")
            path = parent + (b[p+9],)
            seen[p] = path
            if child:
                pending.append((child, path))
            if nxt == head:
                break
            p = nxt
    return seen, shared


def inspect(game, a, b):
    # Resolve every layout separately. The TDC SF1 directory has three blocks.
    entries = {}
    for i in range(u16(a, 17)):
        pos = i // 48 * 1024 + i % 48 * 21
        name = a[pos:pos+12].decode("ascii").strip().lstrip("*")
        entries[name] = (16*u16(a, pos+13), 16*(u16(a, pos+15)+1))
    start, stop = entries["SAVE"]
    first, end = (p-len(a) for p in entries["INSTANCE"])
    check(first in (3072, 4096) and first < end <= len(b) and
          0 < start < stop <= len(a), "Unrecognized layout")
    save = a[start:stop]
    nodes, shared = tree(b, first, end)
    if shared:
        check(game == 2 and shared == [0x16d8e] and
              [pointer(b, p+6) for p in (0x1711c, 0x148a7)] == shared*2,
              "Unexpected shared instance list")
    player = (2, 7, 11, 23, 11, 32, 12)
    def one(*suffix):
        p, = (p for p, path in nodes.items() if path == player+suffix)
        return p

    bank = one(13)
    ship = one(18, 20)
    assign = one(17)
    crew = [p for p, path in nodes.items() if path == player+(15, 16)]
    check(sorted(b[p+34] for p in crew) == list(range(25)), "Unexpected crew slots")
    used = [p for p in crew if b[p+11:p+34] != b" "*21+bytes(2) or b[p+10]]
    roles = [pointer(b, assign+17+i*3) for i in range(6)]
    check(set(roles) <= set(crew), "Invalid assignment")
    def balance(p):
        return u16(b, p)*65536 + u16(b, p+2)

    headers = [u16(d, first-i) for d in (a,b) for i in (12, 10, 8)]
    boxes = [b[p+10] for p, path in nodes.items() if path[-1] == 11 and 4 not in path]
    box45 = entries["BOX"][0]-len(a)+45*16
    # Locate the 222-byte return stack copy by its LIT operand. Its variable
    # token immediately precedes LIT. Overlay load addresses vary by release.
    base, limit = entries["GAME-OV" if game == 1 else "MODGAME"]
    overlay = (a+b)[base:limit]
    match, = re.finditer(rb"\x5d\x17\xde\x00", overlay)
    dest = u16(overlay, match.start()-2)+2-u16(overlay, 4)
    check(2 <= dest <= len(overlay)-222, "Stack buffer outside overlay")
    stage = "ALLOT" if overlay[dest:dest+8] == b": \x05ALLOT" else "other"
    # PORTMENU's consecutive local X @ Y @ pair. Require both variable
    # definitions, since an isolated fetch opcode is common in arbitrary data.
    start_port, end_port = entries["PORTMENU-OV"]
    port = (a+b)[start_port:end_port]
    origin = u16(port, 4)
    pairs = []
    for i in range(0, len(port)-7):
        if port[i+2:i+4] != b"\xae\x0b" or port[i+6:i+8] != b"\xae\x0b":
            continue
        variables = [u16(port,i+j)-origin for j in (0,4)]
        if all(0 <= x <= len(port)-4 and u16(port,x) == 0x1d29 for x in variables):
            pairs.append([u16(port,x+2) for x in variables])
    (x, y), = pairs
    # SF2 CONFIG-OV WE80A counts occupied cargo bays plus both special
    # pod types. WEB07 reads the class from the second byte of each part.
    sf2 = {}
    if game == 2:
        mask = u16(b, ship + 0x1f)
        jumps, blastos = b[ship+0x56:ship+0x58]
        credit = b"Thanks to TSCS for testing"
        check(overlay.count(credit) == 1, "Unexpected MODGAME credit")
        sf2 = dict(sf2_ship=hex(ship), sf2_cargo_mask=hex(mask),
                   sf2_jump=jumps, sf2_blasto=blastos,
                   sf2_total_pods=bin(mask).count("1") + jumps + blastos,
                   sf2_classes="/".join(str(b[ship+i] & 7) for i in (0x14,0x1a,0x12,0x1c,0x1e)),
                   sf2_credit=hex(base + overlay.index(credit)))
    return dict(header_bytes=first, **dict(zip(
        ["time_A","checksum_A","flag_A","time_B","checksum_B","flag_B"],headers)),
        save_nonspace=len(save)-save.count(32), nodes=len(nodes), shared_lists=len(shared),
        crew_nonblank=len(used), roles_at_first=roles.count(crew[0]),
        ship_name_length=b[ship+52], master=balance(bank+11), balance=balance(bank+15),
        active_box44=boxes.count(44), active_box46=boxes.count(46),
        port_x=x, port_y=y, evaluations=int(b[box45:box45+11] == b"EVALUATIONS"), staging_prefix=stage,
        staging_sha256=sha256(overlay[dest:dest+222]).hexdigest(),
        instance_sha256=sha256(b[first:end]).hexdigest(), **sf2)


def sources(game):
    names = ("STARFLT.COM","STARA.COM","STARB.COM") if game == 1 else (
        "STARFLT2.COM","STAR2A.COM","STAR2B.COM")
    sets = {}
    for line in (ROOT / f"docs/media/starflight{game}.sha256").read_text().splitlines():
        digest, path = line.split(maxsplit=1)
        path = Path(path)
        name = path.name.upper()
        if name not in names and name != "STARB.CO_":
            continue
        data = (ROOT / path).read_bytes()
        check(sha256(data).hexdigest() == digest, f"Changed source {path}")
        sets.setdefault(path.parent, {})[name] = data
    for directory, files in sorted(sets.items()):
        exe, a, b = (files[n] for n in names)
        for suffix, image in [("", b), (" + STARB.CO_", files.get("STARB.CO_"))]:
            if image is None:
                continue
            yield dict(game=game, source=str(directory)+suffix,
                       executable_sha256=sha256(exe).hexdigest(), **inspect(game, a, image))


if __name__ == "__main__":
    rows = [row for game in (1,2) for row in sources(game)]
    out = csv.DictWriter(sys.stdout, fieldnames=list(dict.fromkeys(k for row in rows for k in row)), lineterminator="\n")
    out.writeheader()
    out.writerows(rows)
