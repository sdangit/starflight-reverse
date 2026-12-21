"""FORTHOUGHT 2.52 probes on disposable copies of the two shipped kernels."""
from write_paths import check, u16


def compare_kernels(sf1, sf2):
    a, b = [idx.units["base"][1] for idx in (sf1,sf2)]
    # Guest addresses, end exclusive. Bound the comparison explicitly,
    # as the rest of the two executables has different layouts.
    diff = {p for p in range(0x100,0x2b83) if a[p-256] != b[p-256]}
    expected = {0x16b4,0x16b8,0x16b9,0x16ba,0x16bb,0x16c2,0x16c3,0x16c4,
                0x16c5,0x16c6,0x16c7,0x2420,0x2421,0x25fe,0x260d,0x260e}
    check({p for p in diff if p >= 0xa78} == expected, "Recheck kernel differences")
    for idx, hook, bye in [(sf1,0xd489,0x8fd9),(sf2,0xd5cc,0x9041)]:
        check(idx.cell("base",0xa53) == hook and idx.refs["base",0x2420] == ("C",bye),
              "Recheck BOOT-HOOK and QUIT")
        for p in (0x14bd,0x155e,0x1593,0x15d2,0x1675,0x1684,0x1692,0x175f):
            check(idx.codes["base",p] == p, f"Dispatch changed at {p:04x}")
    print(f"FORTHOUGHT: {len(diff)} differing bytes in 0100..2b82, "
          f"{len(expected)} in 0a78..2b82")


def runtime(idx, execute, put):
    origin, data = idx.units["base"]
    base = bytearray(65536)
    base[origin:origin+len(data)] = data
    # Use the original NEXT on both binaries. Compare with the C interpreter
    # only for SF1. The second game's SDL runtime already executes x86.
    def thread(m, cells, sp=0xf6f4):
        for i, cell in enumerate([*cells,0xf804]):
            put(m,0xfa00+2*i,cell)
        put(m,0xf804,0xf900)
        regs = execute(m,0x1697,0xf900,sp,0xf7d0,0xfa00,
                       compare=0xf804 if idx.game == 1 else None)
        check(regs[1:] == (0xf7d0,0xfa02+2*len(cells),0x78c), "Unbalanced Forth thread")
        return regs[0]

    # Execute all eight one-based orbit selectors in the original kernels.
    bit = 0x4927 if idx.game == 1 else 0x4a15
    check(idx.words["base"][bit] == "BIT", "Unexpected BIT address")
    for orbit in range(1,9):
        m = base.copy()
        sp = thread(m,[0x175d,orbit,bit-2])
        check(sp == 0xf6f2 and u16(m,sp) == 1 << (orbit-1), f"Orbit {orbit}")
    print(f"SF{idx.game}: BIT selects orbits 1 through 8 from low to high")
    if idx.game == 1:
        overlay_links(idx,base.copy(),execute,put)

    # Supply the colon code field. LITERAL and COMPILE emit the body,
    # including the terminating EXIT. No source text parser is involved.
    m = base.copy()
    put(m,0x7c6,1)  # STATE
    put(m,0x790,0xd802)  # DP in unused memory above either resident image
    put(m,0xd800,0x224c)
    check(thread(m,[0x175d,42,0x2365,0x21ef,0x1690]) == 0xf6f4, "Compiler stack")
    check([u16(m,p) for p in (0xd802,0xd804,0xd806,0x790)] ==
          [0x175d,42,0x1690,0xd808], "Unexpected emitted cells")
    put(m,0x7c6,0)
    # Direct call, EXECUTE, CFAEXEC and an existing user vector (CR)
    # rebound to a target that cannot be in the static name table.
    put(m,0x78c+u16(m,0x644),0xd802)
    for cells in ([0xd800], [0x175d,0xd802,0x1682], [0x175d,0xd800,0x1673], [0x642]):
        check(thread(m,cells) == 0xf6f2 and u16(m,0xf6f2) == 42, "Dynamic dispatch")
    # Shadow a known name. Respect IMMEDIATE (bit 6), hidden entries
    # (bit 5), and the live vocabulary chain even if the static name exists.
    m[0xd7fc:0xd800] = b"\xc3DU\xd0"
    m[0xd700:0xd704] = b"\x03DUP"
    put(m,0xd7fa,0)
    find = [0x175d,0xd700,0x175d,0xd7fc,0x1816]
    check(thread(m,find) == 0xf6ee and [u16(m,p) for p in (0xf6ee,0xf6f0,0xf6f2)] ==
          [1,0xc3,0xd802], "Live immediate word was shadowed")
    m[0xd7fc] |= 0x20
    check(thread(m,find) == 0xf6f2 and u16(m,0xf6f2) == 0, "Hidden word was visible")
    print(f"SF{idx.game}: generated and executed a literal via four dispatch paths")


def overlay_links(idx, m, execute, put):
    """Run the shipped link transfers between the actual disk service calls."""
    origin, data = idx.units["PORTMENU-OV"]
    m[origin:origin+len(data)] = data
    put(m,0x3bf8,origin)  # OVA
    put(m,0x55a5,u16(data,0))
    vocabulary = u16(data,8)
    heads = vocabulary+4
    put(m,0xf804,0xf900)
    # LOAD-OVERLAY, immediately after MEM<DSK through the two vector stores.
    put(m,0x839c,0xf804)
    m[heads:heads+8] = bytes(8)
    regs = execute(m,0x1697,0xf900,0xf6f4,0xf7d0,0x8374,compare=0xf804)
    check(regs[:2] == (0xf6f4,0xf7d0) and m[heads:heads+8] == data[10:18]
          and u16(m,0x7c8) == u16(m,0x7cc) == vocabulary-2, "Overlay links not restored")
    # Swap two live heads to distinguish a fresh copy from stale header bytes.
    new = data[12:14] + data[10:12] + data[14:18]
    check(new != data[10:18], "Need distinct link heads")
    m[heads:heads+8] = new
    put(m,0x83cc,0xf804)
    regs = execute(m,0x1697,0xf900,0xf6f4,0xf7d0,0x83aa,compare=0xf804)
    check(regs[:2] == (0xf6f4,0xf7ce) and u16(m,0xf7ce) == origin and
          m[origin:origin+18] == data[:10]+new, "Overlay header not refreshed")
    print("SF1: PORTMENU vocabulary heads restored and saved in overlay header")
