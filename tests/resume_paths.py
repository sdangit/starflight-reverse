"""Binary-checked task map and isolated original stack primitive tests for both DOS builds."""
import argparse
import csv
import io
from pathlib import Path
import struct
import subprocess

from asset_bindings import starport
from write_paths import Index, ROOT, check, steps, u16


def tasks(idx):
    for (unit, pc), (kind, target) in sorted(idx.refs.items()):
        if kind != "C" or idx.words["base"].get(target) != "DOTASKS":
            continue
        owner = unit
        if unit == "base":
            owner = "HYPER-OV"
            caller = 0xcbbf if idx.game == 1 else 0xcaa2
            load = idx.refs[unit, caller][1]
            check(idx.cell(unit,load)*16 == idx.entries[0x6a][1], "Wrong maneuver overlay")
        button = action = ""
        if unit == "SHIPBUTTONS":
            steps(idx,unit,pc-18,"LIT LIT LIT")
            button = idx.name(unit,pc-6)
            check(button.isdigit(), "Button selector")
            action = idx.cell(unit,pc-8)
            offsets = (16,12,2)
        else:
            steps(idx,unit,pc-12,"LIT LIT LIT")
            offsets = (10,6,2)
        steps(idx,unit,pc-4,"LIT DOTASKS")
        cleanup, key, init = [idx.cell(unit,pc-n) for n in offsets]
        def label(p):
            if p == "":
                return ""
            return f"{idx.words[owner][p]}@{p:04x}"
        yield (idx.game, unit, idx.owner(unit,pc), f"{pc:04x}", owner,
               label(init),label(key),label(cleanup),button,label(action))


def simulation(idx):
    sf1 = idx.game == 1
    escape = 0xa949 if sf1 else 0xa41b
    steps(idx, "base", escape, "DROP 0 ESC-PFA @EXECUTE DUP LIT =")
    steps(idx, "base", escape + 42, "KEYTIME 2@ LKEYTIM " +
          ("2! TIME 2@ KEYTIME 2!" if sf1 else "2!_2 TIME 2@ KEYTIME 2!_2"))
    task = 0xb103 if sf1 else 0xafc7
    steps(idx,"base",task+26,"'KEY WB0F1 TIME 2@ KEYTIME D!" if sf1 else
          "'KEY WAFB5 TIME 2@ KEYTIME D!")
    steps(idx,"base",task+50,"TIME 2@ KEYTIME 2@ D- 2LIT D> " +
          ("FORCEPTASK" if sf1 else "FORCEPT") + " @ OR 0BRANCH")
    check(idx.cell("base",task+62)==(1000 if sf1 else 500) and idx.cell("base",task+64)==0, "task delay")
    steps(idx,"base",task+78,"PARALLE ?DUP 0= 0BRANCH")
    steps(idx,"base",task+88,"'CLEANU @EXECUTE")
    steps(idx,"base",0xb0bd if sf1 else 0xaf81, "TIME-PASSING @ 0BRANCH" if sf1 else
          "TIME-PA @ 0BRANCH")
    steps(idx,"base",0xb0c5 if sf1 else 0xaf89,"WB049 WB013 WAFED WAFCD" if sf1 else
          "WAF09 WAED3 WAEAD WAE8D")
    steps(idx,"base",0xb02b if sf1 else 0xaeeb,"TIME 2@ "+
          ("LAST-UPDATE" if sf1 else "LAST-UP")+" 2@ D- DABS REAL-MS 2@ D>")
    steps(idx,"base",0xafcd if sf1 else 0xae8d,
          "'EXTERNAL-EVENTS @EXECUTE" if sf1 else "'EXTERN @EXECUTE")
    unit = "COMBAT-OV"
    assign = 0xf314 if sf1 else 0xf366
    steps(idx,unit,assign,"LIT 'EXTERNAL-EVENTS !_3" if sf1 else "LIT 'EXTERN !_2")
    steps(idx,unit,idx.cell(unit,assign+2),"'CEX @EXECUTE COMBAT")
    steps(idx,unit,0xf348 if sf1 else 0xf39e,"ON_2 TIME-PASSING ON_2" if sf1 else "ON_1 TIME-PA ON_1")
    steps(idx,unit,0xf49b if sf1 else 0xf4d0, "FORCEPTASK ON_3" if sf1 else "FORCEPT ON_2")
    steps(idx, unit, 0xf408 if sf1 else 0xf49c,
          "WF3AE 0BRANCH" if sf1 else "WF3A8 0BRANCH")
    test = 0xf3ae if sf1 else 0xf3a8
    steps(idx,unit,test,"LKEY @ LIT =")
    check(idx.cell(unit,test+6)==13,"Return key")
    if not sf1:
        steps(idx,unit,0xf006,"TIME 2@ ATIME 2@ D> 0BRANCH")
        steps(idx,"HYPERMSG-OV",0xeb8e,"TIME 2@ 2DUP 2LIT D+ KEYTIME D! 2LIT D+ ATIME D!")
        for pos, delay in [(0xeb96,1000),(0xeba2,4000)]:
            check(idx.cell("HYPERMSG-OV",pos)==delay and idx.cell("HYPERMSG-OV",pos+2)==0,
                  "SF2 key/attack delay")


def execute(memory, start, stop, sp, bp, si=0x800, di=0x78c, pit=None):
    command = [ROOT / "build/guest-word", hex(start), hex(stop)]
    if pit is not None:
        command.append(hex(pit))
    raw = subprocess.check_output(command,
                                  input=struct.pack("<4H",sp,bp,si,di)+memory)
    check(len(raw)==65544,"Incomplete guest dump")
    memory[:] = raw[8:]
    return struct.unpack_from("<4H", raw)


def put(mem, addr, value):
    struct.pack_into("<H",mem,addr,value)


def clock(memory, sp, bp):
    # Independent expected high word, low word and remaining timer credit.
    for sample, credit, high, low, remaining in [
        (0x8000, 0, 0xffff, 0xfff0, 0),
        (0x8000, 7, 0xffff, 0xfff7, 0),
        (0x8000, 55, 0, 0x0010, 23),
        (0xfc00, 55, 0xffff, 0xfff1, 54),
    ]:
        put(memory, 0x188, 0xffff)
        put(memory, 0x18a, 0xfff0)
        put(memory, 0x193, credit)
        regs = execute(memory, 0x2a9a, 0x2ae5, sp, bp, pit=sample)
        check(regs[0] == sp-2 and u16(memory, sp-2) == 0x188, "TIME result pointer")
        actual = tuple(u16(memory, p) for p in (0x188, 0x18a, 0x193))
        check(actual == (high, low, remaining), f"TIME sample {sample:x}: {actual}")


def stacks(idx, captures):
    game = idx.game
    sf1 = game == 1
    menu = "GAME-OV" if sf1 else "MODGAME"
    m = bytearray(65536)
    for u in ("base",menu):
        p,data = idx.units[u]
        m[p:p+len(data)] = data
    sp0,r0 = struct.unpack_from("<HH",m,0x78c)
    check((sp0,r0)==(0xf6f4,0xf7d0),"Unexpected OPERATOR stack bases")
    clock(m, sp0, r0)
    # Stop before NEXT dispatch. Only the supplied stack primitive executes.
    ps,pl,rs,rj = (0xeb4a,0xeb72,0xebaa,0xebd2) if sf1 else (0xebcb,0xebf2,0xec29,0xec50)
    for begin,end in [(ps,ps+24),(pl,pl+40),(rs,rs+24),(rj,rj+35)]:
        check(m[end]==0xad,f"Expected LODSW at {end:x}")
    arg = 0x9000
    sp,bp = sp0-48,r0-36
    for i in range(sp0-1000,r0):
        m[i]=(i*37+13)&255
    for saver,limit,length,ptr in [(ps,sp0,1000,sp),(rs,r0,220,bp)]:
        put(m,sp-2,arg)
        regs = execute(m,saver,saver+24,sp-2,bp)
        check(regs==(sp,bp,0x800,0x78c),"Register preservation")
        check(u16(m,arg)==ptr and m[arg+2:arg+2+length]==m[limit-length:limit],"Stack save")
        if saver==ps:
            m[sp0-1000:sp0]=bytes(1000)
            put(m,0x9800,arg)
            regs=execute(m,pl,pl+40,0x9800,bp)
            check(regs==(sp,bp,0x800,0x78c) and m[sp0-1000:sp0]==m[arg+2:arg+1002],"PRMLOD")
        else:
            put(m,0x9800,arg)
            m[r0-220:r0]=bytes(220)
            regs=execute(m,rj,rj+35,0x9800,0x9808)
            check(regs==(0x9802,bp+6,u16(m,arg+2+220-36+4),0x78c) and
                  m[r0-220:r0]==m[arg+2:arg+222],"RETJMP")
    print(f"SF{game}: four TIME cases and four original stack primitives passed")
    if not captures:
        return
    for folder in (["move","again","next"] if sf1 else ["quit","resume"]):
        a=(captures/folder/("STARA.COM" if sf1 else "LASTSAVE.SVA")).read_bytes()
        offset = 131072 if sf1 else 178176
        dst = 0xde86 if sf1 else 0xdd32
        m[dst:dst+222]=a[offset:offset+222]
        put(m,0x9800,dst)
        _,bp,si,_=execute(m,rj,rj+35,0x9800,0x9808)
        if sf1:
            chain = [0x4a56, 0xf4f6, 0xf521, 0xd467, 0x84da, 0xd47c, 0xa951, 0xaa44, 0xf4ea]
            steps(idx, menu, 0xf4f6, "RESUME @ 0BRANCH")
        else:
            chain = [0xf360] + ([0xf378] if folder == "quit" else [])
            chain += [0x4b42, 0xf3f4, 0xf4b4, 0xd589, 0x84e5, 0xd59f, 0xa423, 0xa622, 0xf522]
            steps(idx, menu, 0xf360, "WDD2E @ NOT 0BRANCH")
        check(bp == u16(a, offset) + 6 and bp + 2*(len(chain)-1) <= r0, "Return bounds")
        actual = [si] + [u16(m, bp + 2*i) for i in range(len(chain)-1)]
        check(actual == chain, folder + " continuation")
        steps(idx, "base", chain[-5], "V>")
        steps(idx, "base", chain[-3], "DUP LIT =")
        steps(idx, "base", chain[-2], "(XYSCAN) EXIT" if sf1 else "(XYSCAN EXIT")
        steps(idx, "PORTMENU-OV", chain[-1], "2DUP XWALK")
        print(f"SF{game} {folder}: SI={si:04x} BP={bp:04x}, A[{offset+222+bp-2-r0}]")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--captures",type=Path,help="Existing DOS starport capture directory")
    parser.add_argument("--write-map",type=Path)
    parser.add_argument("--static-only", action="store_true", help="Skip Unicorn execution")
    args=parser.parse_args()
    if args.static_only and args.captures:
        parser.error("--captures needs guest execution")
    buf=io.StringIO()
    out=csv.writer(buf,lineterminator="\n")
    out.writerow("game caller_unit caller site overlay init key cleanup selector button_action".split())
    for game in (1,2):
        idx=Index(game)
        if not args.static_only:
            stacks(idx,args.captures)
        simulation(idx)
        starport(idx)
        rows=list(tasks(idx))
        check(len(rows)==11, "Review changed task sites")
        out.writerows(rows)
    if args.write_map:
        args.write_map.write_text(buf.getvalue())
    else:
        check(buf.getvalue()==(ROOT/"docs/task-callbacks.csv").read_text(),"Task map changed")
    print("22 direct task sites and both simulation paths checked")


if __name__ == "__main__":
    main()
