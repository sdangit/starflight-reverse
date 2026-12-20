"""Check proposed starport presentation bindings against the two pristine builds."""
from hashlib import sha256

from write_paths import check, steps


def starport(idx):
    unit = "PORTMENU-OV"
    sf1 = idx.game == 1
    base, data = idx.units[unit]
    sprite = 0xf0b5 if sf1 else 0xf1d4
    setup = 0xf1e9 if sf1 else 0xf308
    select = 0xf2b3 if sf1 else 0xf382
    toggle = 0xf18b if sf1 else 0xf2aa
    store = "!_3" if sf1 else "!_2"
    name = f"W{sprite:04X}"

    def cell(address):
        return idx.cell(unit, address)

    steps(idx, unit, setup + 6, f"9 WBLT {store} LIT LBLT {store} CTINIT {name} ABLT {store}")
    check(cell(setup + 14) == 12, "Walker height")
    steps(idx, unit, select, f"LIT * {name} + ABLT {store}")
    stride = cell(select + 2)
    check(stride == 14, "Walker stride")
    steps(idx, unit, toggle, f"{name} LIT + @ LIT XOR {name} LIT + {store}")
    check(cell(toggle+4) == cell(toggle+20) == 12 and cell(toggle+12) == 0x8040,
          "Idle mask operation")
    steps(idx, unit, 0xf3d1 if sf1 else 0xf452,
          "WF18B DISPLAY-WAIT WF293 WF2A1" if sf1 else "WF2AA DISPLAY WF33E WF346")

    # The next dictionary word starts with its two-byte code pointer.
    end = min(p for p in idx.words[unit] if p > sprite) - 2
    strip = data[sprite-base:end-base]
    check(len(strip) == 11 * stride, "Walker table extent")
    check(sha256(strip).hexdigest() ==
          "a6785336b28e0692bc8da8f534799a62392ebc71f5432fcc3a4b6c9f49ac0552",
          "Unexpected pristine walker data")

    if sf1:
        for site, entry, y, label in [(0xf416, 0x2c, 199, "TPORT-PIC"),
                                      (0xf428, 0x31, 99, "BPORT-PIC")]:
            steps(idx, unit, site, "LIT POS. LIT LIT MODULE")
            check((cell(site+2), cell(site+8), cell(site+12)) == (y, entry, 0xbe9d)
                  and idx.entries[entry][0] == label, "SF1 background")
    else:
        steps(idx, unit, 0xf091, "SAVE-BU STPORT PIC^ @ (LDS) MOUNTB")
        steps(idx, unit, 0xf0dc, "LIT LCMOVE")
        check(cell(0xf0de) == 15853, "SF2 background transfer")
        steps(idx, unit, 0xf100, ".RAW WF0A1")
    print(f"SF{idx.game}: starport background, walker strip and idle mutation checked")
