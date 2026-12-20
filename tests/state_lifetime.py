"""Check selected startup, cache, combat and resume paths against the two DOS trios."""
import argparse
import csv
from pathlib import Path
import sys

from write_paths import Index, check, u16


def analyze(game):
    idx = Index(game)
    sf1 = game == 1
    menu = "GAME-OV" if sf1 else "MODGAME"
    port = "PORTMENU-OV"
    combat = "COMBAT-OV"
    entries = {item[0]:item[1:] for item in idx.entries.values()}

    def addr(unit, name):
        p, = [a for a, w in idx.words[unit].items() if w == name]
        return p

    def steps(unit, pc, names):
        if isinstance(pc, str):
            pc = addr(unit, pc)
        for name in names.split():
            actual = idx.name(unit, pc)
            check(actual == name and idx.refs[unit, pc][0] == "C",
                  f"SF{game} {unit} {pc:04x}: {actual} != {name}")
            pc += {"LIT":4, "2LIT":6}.get(name, 2)

    def overlay(unit, address, length, role):
        start = entries[unit][0] + address - idx.units[unit][0]
        check(entries[unit][0] <= start < start+length <= entries[unit][1], unit)
        disk = "A" if start < 256000 else "B"
        p = start if disk == "A" else start-256000
        return game, unit, f"{address:04x}", disk, p, p+length, role

    # Startup checks timestamp before choosing the new game or continuation.
    steps(menu, 0xf54c if sf1 else 0xf52d,
          "?GAME.IN.PROGRESS 0BRANCH" if sf1 else "WF3E2 0BRANCH")
    steps(menu, 0xf527 if sf1 else 0xf3e2, ":TIMESTAMP @" if sf1 else ":TIMEST @")
    steps(menu, 0xf558 if sf1 else 0xf539, "NEW.GA" if sf1 else "NEW.G")
    steps(menu, 0xf48f if sf1 else 0xf253, "PORTM")
    steps("base", "PORTM", "PM-OV")
    check(idx.refs["base", addr("base","PORTM")+2][1] == addr(port, "WALKIES"), "PORTM")
    steps(port, "WALKIES", "WED4E PORT-PIC" if sf1 else "5 CONTEXT_3 !_2 WF091 WEF23 WF486")
    timer = 0xed4e if sf1 else 0xef23
    steps(port, timer, "TIME 2@ 2LIT D+ " + ("WED3A" if sf1 else "WEF0F") + " D!")
    check([idx.cell(port, timer+i) for i in (6,8)] == [40000,0], "deadline")
    yield overlay(port, idx.refs[port, timer+12][1], 4, "entry replaces with TIME + 40000")
    draw = 0xf1e9 if sf1 else 0xf308
    if sf1:
        steps(port, 0xf442, "WF1E9")
        steps(port, 0xf456, "WF1E9")
        steps(port, 0xf448, "WEE29")
    else:
        steps(port, "WF486", "WF0B7 WF308 WEFB6 2DROP WEFFE")
    steps(port, draw+28, "WEA6B @ WEA6F @" if sf1 else "MANX @ MANY @")
    for i, axis in enumerate("XY"):
        yield overlay(port, idx.refs[port, draw+28+i*4][1], 2, f"first drawing reads {axis}")
    door = 0xee29 if sf1 else 0xeffe
    steps(port, door, "@CRS " + ("WECED" if sf1 else "WEED0") + " @ (.DOOR)")
    yield overlay(port, idx.refs[port, door+2][1], 2, "first drawing reads door")
    steps(port, draw+(56 if sf1 else 44), "WF09F OFF WF1A9" if sf1 else "WF1BE 099 WF2C8")
    steps(port, 0xf1ad if sf1 else 0xf2cc, "WF09F @" if sf1 else "WF1BE @")
    yield overlay(port, 0xf09f if sf1 else 0xf1be, 2, "drawing clears index before lookup")

    # Validate field cache identity, context changes and the two dirty stages.
    steps("base", "IOPEN", "@INST-OFF 2DUP W6162 <1.5!> >C+S" if sf1 else
          "W7512 2DUP W63A2 <1.5!> >C+S")
    steps("base", ">C+S", ">C SET-CURRENT" if sf1 else ">C SET-CUR")
    current = 0x798c if sf1 else 0x79a2
    steps("base", current+38, "@INST-CLASS FILE# <!> @INST-SPECIES RECORD# <!>" if sf1 else
          "@INST-C FILE# <!> @INST-S RECORD# <!>")
    steps("base", "ICLOSE", "?UPDATE>CACHE CDROP COVER" if sf1 else "W77BA CDROP COVER")
    steps("base", current+8, "?UPDATE>CACHE ?-NULL" if sf1 else "W77BA ?-NULL")
    steps("base", 0x77ae if sf1 else 0x77c4, "IBFR>ICACHE 0 IBFR 2+ <C!>" if sf1 else
          "W765C 0 IBFR 2+ <C!>")
    steps("base", 0x77e0 if sf1 else 0x77f6, "BVA>BUF ?UPDATE LENINST @ 3 - LCMOVE" if sf1 else
          "W7688 ?UPDATE W56F8 @ 3 - LCMOVE")
    file, rec = ("LFILE#", "LRECORD#") if sf1 else ("W55FF", "W5603")
    steps("base", 0x7379 if sf1 else 0x7323, f"OVER {file} @ = OVER {rec} @ = AND NOT")
    clear = "W6E0D" if sf1 else "W6DAD"
    steps("base", clear, f"{file} OFF_2 {rec} OFF_2")
    for w in ("BLOCK", "LBLOCK"):
        steps("base", w+"_2", f"{clear} {w}_1")

    # Native ?UPDATE compares the destination address, not the copy length.
    update = addr("base", "?UPDATE")
    lo, hi, dirty = [idx.cell("base", update+i) for i in (61,67,72)]
    check((lo,hi,dirty) == ((0x63ef,0x64fd,0x63ee) if sf1 else (0x65e1,0x66ef,0x65e0)),
          "Instance dirty window")
    steps("base", addr("base", "ICLOSE")+28, "SET-CURRENT" if sf1 else "SET-CUR")
    # Resume protects host words and restores menu vectors from the parameter stack.
    load = 0xeddc if sf1 else 0xee82
    steps(menu, load+8, "WEDA2 WECFA WEDB8 WECE0 WECC2 WED3E WED22 CKSUM @ :CKSUM @ =" if sf1
          else "WEE50 WEDA8 WEE66 WED5E WED3A WEE12 WEDF6 WDE16 @ :CKSUM @ =")
    steps(menu, 0xeda2+8 if sf1 else 0xee58, "HOST @")
    steps(menu, 0xedc2 if sf1 else 0xee70, "HOST !_3" if sf1 else "HOST !_2")
    stage = 0xed22 if sf1 else 0xedf6
    steps(menu, stage, "WDE62 BLOCK_2 WDE86 LIT CMOVE" if sf1 else "WDD12 BLOCK_2 WDD32 LIT CMOVE_2")
    check(idx.cell(menu, stage+8) == 222, "stack length")
    steps(menu, 0xee31 if sf1 else 0xeeda, "WDE86 RETJMP" if sf1 else "WDD32 RETJM")
    yield overlay(menu, idx.refs[menu, stage+4][1], 222, "load overwrites from A before return jump")
    ds = idx.cell(menu, 0xde7e if sf1 else 0xdd2a)
    save = entries["SAVE"][0]
    def ds_row(address, role):
        name = idx.words["base"].get(address, "inside "+idx.owner("base", address))
        if ds <= address < idx.units[menu][0]:
            p = save+address-ds
            return game, name, f"{address:04x}", "A", p, p+2, role
        return game, name, f"{address:04x}", "", "", "", role+" outside DS slice"

    vectors = "VECTORERRORS" if sf1 else "VECTORS"
    steps(menu, 0xea45 if sf1 else 0xeacb, vectors+" @")
    steps(menu, 0xea5b if sf1 else 0xeae1, vectors+(" !_3" if sf1 else " !_2"))
    protected = set()
    for table, count, action in [
        ("HOST", 0xdfaa if sf1 else 0xdefa, "restore current host word"),
        (vectors, 0xdfae if sf1 else 0xdf25, "restore pre-menu word from stack")]:
        for i in range(idx.cell(menu, count)):
            p = idx.cell(menu, addr(menu, table)+2*i)
            protected.update((p,p+1))
            yield ds_row(p, action)

    # Follow the original three literals, not the repeated argument in generated C.
    war = addr(combat, "WAR")
    call = war+(12 if sf1 else 6)
    steps(combat, call, "LIT LIT LIT DOTASKS")
    callbacks = [idx.cell(combat,call+i) for i in (2,6,10)]
    check(callbacks == ([0xf352,0xf3bc,0xf414] if sf1 else [0xf3b6,0xf43a,0xf4a8]), "WAR")
    tasks = addr("base", "DOTASKS")
    steps("base", tasks+2, "EXECUTE 'KEY-CA !_3 'CLEANU !_3" if sf1 else
          "EXECUTE 'KEY-CA !_2 'CLEANU !_2")
    steps("base", tasks+26, "'KEY WB0F1" if sf1 else "'KEY WAFB5")
    steps("base", tasks+88, "'CLEANU @EXECUTE")
    key = addr("base", "'KEY")
    check(idx.cell("base", key+26) == 27, "escape key")
    steps("base", key+28, "= ESC-EN @ AND")
    steps("base", key+(44 if sf1 else 64), "ESC-PFA @EXECUTE")
    gate = idx.cell("base", addr("base", "ESC-PFA"))
    steps("base", gate, "LIT MODULE")
    wrapper = idx.cell("base", gate+2)
    check(idx.refs["base",wrapper+2][1] == addr(menu,"GAMEOPS" if sf1 else "GAMEO_1"), "menu")
    steps(combat, 0xf497 if sf1 else 0xf4cc, "WF2F4" if sf1 else "WF34E")
    steps(combat, 0xf346 if sf1 else 0xf39c, "?COMBAT ON_2" if sf1 else "?COMBAT ON_1")
    steps(combat, 0xf3a4 if sf1 else 0xf424, "?COMBAT OFF_2")
    steps("base", "MODULE", "OV# @ >V SAVE-OVERLAY EXECUTE V> LOAD-OVERLAY" if sf1 else
          "OV# @ >V SAVE-OV EXECUTE V> W8317")
    steps(menu, 0xf51d if sf1 else 0xf4b0, ">GAMEOPTIONS GAMEOPTIONS <GAMEOPTIONS" if sf1 else
          "WF3D2 WF3EA WF429")
    steps(menu, 0xf504 if sf1 else 0xf437, "RESTOREDISPLAY ONCACHE POPVECT ESCENABLE GDE SET-CURRENT"
          if sf1 else "WEAD7 WEA1F FLUSH_2 MOUNTA")
    steps("base", "VCLR", "END-V VSP <!>" if sf1 else "W50FE W5638 <!>")
    vsp = idx.cell("base", addr("base", ">V")+2)
    check(vsp == idx.cell("base", addr("base","V>")+2), "V stack pointer")
    yield ds_row(vsp, "overlay and task stack pointer")
    for word in ("?COMBAT", "'KEY-CA", "'CLEANU", "CONTEXT-ID#" if sf1 else "CONTEXT_3"):
        p = addr("base", word)
        check(not protected.intersection((p,p+1)), word)
        check(not any(u == menu and t == p for (u,_),(_,t) in idx.refs.items())
              or word.startswith("CONTEXT"), word+" direct menu access")
        yield ds_row(p, "combat DS candidate outside HOST and vectors")


def compare_frame(rows, game, path):
    """Compare two saved versions of each vector for the measured DOS starport frames only."""
    a = path.read_bytes()
    stack, expected = (132096, 0xf6c4) if game == 1 else (179200, 0xf6c2)
    check(len(a) == 256000 and u16(a, stack) == expected, f"Unexpected stack in {path}")
    top = stack+1002-(0xf6f4-expected)
    vrow, = [r for r in rows if r[0] == game and r[-1] == "overlay and task stack pointer"]
    pointer = u16(a, vrow[4])
    pos = pointer+2+vrow[4]-int(vrow[2],16)
    # Entry 57h holds PORTMENU-OV in both measured DOS builds.
    paragraph = u16(a, (0x57//48)*1024 + (0x57%48)*21 + 13)
    check(u16(a,pos) == paragraph, "Unexpected caller overlay")
    print(f"SF{game} VSP={pointer:04x}, A[{pos}]={paragraph:04x} PORTMENU-OV", file=sys.stderr)
    vectors = [r for r in rows if r[0] == game and r[-1].startswith("restore pre-menu")]
    check(len(vectors) == 18 and vectors[14][2] == "018a", "Unexpected vector order")
    for i, (_, name, _, disk, p, _, _) in enumerate(vectors):
        q = top+2*(17-i)
        if disk and u16(a,p) != u16(a,q):
            print(f"SF{game} {name}: DS A[{p}]={u16(a,p):04x}, "
                  f"stack A[{q}]={u16(a,q):04x}", file=sys.stderr)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sf1-frame", type=Path, help="SF1 DOS move fixture A")
    parser.add_argument("--sf2-frame", type=Path, help="SF2 DOS quit fixture LASTSAVE.SVA")
    args = parser.parse_args()
    rows = [row for game in (1,2) for row in analyze(game)]
    for game, path in enumerate((args.sf1_frame, args.sf2_frame), 1):
        if path:
            compare_frame(rows, game, path)
    out = csv.writer(sys.stdout, lineterminator="\n")
    out.writerow(["game","unit_or_word","guest_hex","disk","start","end_exclusive","path_effect"])
    out.writerows(rows)
