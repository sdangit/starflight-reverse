"""Binary-checked task map and isolated original stack primitive tests for both DOS builds."""
import argparse
import csv
import io
from math import isqrt
from pathlib import Path
import struct
import subprocess

from asset_bindings import starport
from forth_runtime import compare_kernels, runtime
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


def execute(memory, start, stop, sp, bp, si=0x800, di=0x78c, pit=None, compare=None):
    command = [ROOT / "build/guest-word", hex(start), hex(stop)]
    if compare is not None:
        command.extend(["--compare",hex(compare)])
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
        (0xfe01, 55, 0xffff, 0xfff0, 55),
        (0xfe00, 55, 0xffff, 0xfff1, 54),
        (0x0001, 55, 0, 0x0027, 0),
    ]:
        put(memory, 0x188, 0xffff)
        put(memory, 0x18a, 0xfff0)
        put(memory, 0x193, credit)
        regs = execute(memory, 0x2a9a, 0x2ae5, sp, bp, pit=sample)
        check(regs[0] == sp-2 and u16(memory, sp-2) == 0x188, "TIME result pointer")
        actual = tuple(u16(memory, p) for p in (0x188, 0x18a, 0x193))
        check(actual == (high, low, remaining), f"TIME sample {sample:x}: {actual}")


    # Stop at IRET. The interrupt frame itself belongs to the CPU.
    for counter, expected in [(2, (1, 55)), (1, (15, 54))]:
        put(memory, 0x18c, counter)
        put(memory, 0x193, 17)
        execute(memory, 0x18e, 0x1b7, sp, bp)
        check((u16(memory, 0x18c), u16(memory, 0x193)) == expected, "Clock interrupt")


def planet_scans():
    """Compare ARC scan bytes against the original EGA driver before RETF."""
    driver = (ROOT/"starflt1-in/STARA.COM").read_bytes()[0x36560:0x37370]
    for x, y, left in [(-24,60,0), (95,60,0), (-16,30,8), (32,90,0)]:
        m = bytearray(65536)
        m[:len(driver)] = driver
        # Jump from the resident handler address past EGA port setup.
        m[0x90f9:0x90fc] = b'\xe9' + struct.pack("<h",0xc72-0x90fc+65536)
        for addr, value in [(0xc5a,0xbe7), (0x90ec,0xbe7), (0x5aa0,0xbe7),
                            (0x5a65,x), (0x5a6e,y), (0x5a79,48), (0x5a86,9),
                            (0x5a93,15), (0x5738,left), (0x5745,71), (0x575f,119),
                            (0x57d9,0x1000)]:
            put(m,addr,value & 0xffff)
        execute(m,0x90f9,0xcc7,0xf6c0,0xf7d0,compare=0x90f7)
    print("SF1 planet scans match the EGA driver across all four viewport edges")


def icons(idx):
    origin, code = idx.units["base"]
    m = bytearray(65536)
    m[origin:origin+len(code)] = code
    for i, field in enumerate((0x59be, 0x59c2, 0x59c6, 0x59ca, 0x59ce, 0x59da)):
        addr = 0xd800 + i*256
        put(m, field, addr >> 4)
        m[addr:addr+256] = bytes((j + 11*i) & 255 for j in range(256))
    for i, (x, y) in enumerate([(0, 0), (10, 20), (7, 23), (10, 24), (13, 17)]):
        put(m, 0xd800+2*i, x)
        put(m, 0xd900+2*i, y)
    for addr, value in [(0x5a02, 3), (0x6211, 3), (0x6213, 2), (0x6221, 4),
                        (0x6223, 3), (0x5b31, 20), (0x5b3c, 40), (0x5a4e, 4)]:
        put(m, addr, value)
    # Arguments in Forth order, with the top of stack last.
    cases = [(0x9a6c, 0x9a7b, [0xd80]), (0x9a82, 0x9a91, [0xda0]),
             (0x9a9e, 0x9aad, [0xbeef, 0xd80]), (0x9aba, 0x9ac7, [0xbeef, 0xda0]),
             (0x9e14, 0x9e4c, [1, 4]), (0x9d18, 0x9d71, [10, 20, 3, 1, 4]),
             (0x9eb1, 0x9eed, [23, 26, 1, 6]), (0x9970, 0x99a3, [35, 27]),
             (0x99b4, 0x99c3, [2, 17])]
    for start, stop, args in cases:
        check(m[stop] == 0xad, f"Missing NEXT at {stop:x}")
        sp = 0xf6f4 - 2*len(args)
        struct.pack_into(f"<{len(args)}H", m, sp, *reversed(args))
        execute(m.copy(), start, stop, sp, 0xf7d0, compare=start-2)
    print("SF1: nine icon and coordinate handlers match the guest test cases")



def gameplay(idx):
    """Compare complete threaded words or bounded subexpressions with DOS x86."""
    count = 0

    def run(unit, entry, expected, setup=(), args=(), end=None, updates=()):
        nonlocal count
        m = bytearray(65536)
        for u in ("base", unit):
            origin, data = idx.units[u]
            m[origin:origin+len(data)] = data
        put(m, 0x55a5, u16(data, 0))
        for a, v in setup:
            put(m, a, v)
        # Freeze TIME at the guest (TIME) cell. The PIT is tested separately.
        site = {("COMM-OV",0xdd69):0xdd69, ("COMM-OV",0xe946):0xe94a,
                ("COMMSPEC-OV",0xed12):0xed12, ("COMMSPEC-OV",0xed24):0xed28}.get((unit,entry))
        if site is not None:
            check(idx.refs[unit,site] == ("C",0x2a9a), "TIME moved")
            put(m, site, 0x186)
        if end is None:
            check(idx.codes[unit, entry] in (0x224c,0x744d,0x4ef5), "Unexpected word type")
            put(m, 0xf800, entry-2)
            entry, end = 0xf800, 0xf802
        put(m, end, 0xf804)
        put(m, 0xf804, 0xf900)
        sp = 0xf6f4 - 2*len(args)
        for i, value in enumerate(reversed(args)):
            put(m, sp+2*i, value)
        sp, bp, si, di = execute(m, 0x1697, 0xf900, sp, 0xf7d0, entry, compare=0xf804)
        check((sp,bp,si,di) == (0xf6f4-2*len(expected),0xf7d0,end+2,0x78c),
              f"{unit} unbalanced stacks or registers at {end:04x}")
        for i, value in enumerate(reversed(expected)):
            check(u16(m,sp+2*i) == value, f"{unit} got {u16(m,sp+2*i)}, expected {value}")
        for a, v in updates:
            check(u16(m,a) == v, f"{unit} expected {v} at {a:04x}")
        count += 1

    # VPROBE# computes a new 15-second deadline for each question.
    # Test polling at both word and full clock rollover. ?TRIG is read
    # after this OR and decides whether the response or timeout is scored.
    def cells(addr, value):
        return [(addr,(value >> 16) & 65535),(addr+2,value & 65535)]
    for start in (60000,0xfffff000):
        deadline = (start+15000) & 0xffffffff
        run("COMMSPEC-OV",0xed12,[],cells(0x188,start),end=0xed22,
            updates=cells(0x608b,deadline))
        for delta in (-1,0,1):
            for trigger in (0,1):
                run("COMMSPEC-OV",0xed24,[int(trigger or delta>0)],
                    cells(0x188,deadline+delta)+cells(0x608b,deadline)+[(0x5c7e,trigger)],
                    end=0xed34)
    # VPROBE# scores six timed prompts. Button 0 is YES, 1 is NO,
    # 2 is the timeout path. The running success flag is multiplied in.
    for value in (1, 6, 12, 95, 96, 99):
        for button in (0, 1, 2):
            correct = int(button == int(value % 6 != 0))
            run("COMMSPEC-OV",0xed4e,[correct],args=[1,value,button],end=0xed5a)
    run("COMMSPEC-OV",0xed4e,[0],args=[0,6,0],end=0xed5a)

    # ?ATNEXUS after opening the bomb instance, before ICLOSE.
    for dx, dy in [(0,0), (9,0), (-9,0), (0,10), (0,-10), (5,-4), (-5,5), (8,8)]:
        run("DPART-OV",0xf2ba,[int(abs(dx)+abs(dy)<10)],
            [(0x63fc,1440+dx),(0x63fe,730+dy)],end=0xf2da)
    # Check the double-cell award, win date and pending evaluation separately.
    steps(idx,"DPART-OV",0xf4ba,"?DELETEPLANET WF09C WMSG ON_3")
    steps(idx,"DPART-OV",0xf0b2,"2LIT LIT MODULE 3 LIT MODULE")
    run("DPART-OV",0xf0b2,[0xa120,7,0xc5ca],end=0xf0bc)
    run("DPART-OV",0xf0ca,[],[(0x5e74,42)],end=0xf0d2,updates=[(0x567c,42)])
    run("DPART-OV",0xf4be,[],[(0x5c53,0)],end=0xf4c2,updates=[(0x5c53,1)])
    run("OP-OV",0xf446,[],[(0x5c53,1),(0x567c,42)],end=0xf44a,
        updates=[(0x5c53,0),(0x567c,42)])

    # Bound the LAND calculations between record lookups.
    for value, result in [(799,799),(800,800),(801,810),(900,900),(1200,1000)]:
        run("LAND-OV",0xf14f,[result],args=[value],end=0xf171)
    for fuel in (0,319,320,321):
        run("LAND-OV",0xf32e,[min(fuel,320)*40],args=[fuel],end=0xf33a)
    for unit, entry in [("MOVE-OV",0xf082), ("BEHAV-OV",0xf1fc)]:
        for old, now in [(11,11),(11,12),(23,0)]:
            run(unit,entry,[(old-now)&65535],[(0x546b,old),(0x5e66,now)],updates=[(0x546b,now)])
    for hits in (0,1,255):
        run("BEHAV-OV",0xe488,[int(hits==0)],[(0x6400,hits)])
    for field in (0,1,0x7f,0x81,0x8001):
        run("COMBAT-OV",0xea63,[int(field in (1,0x7f))],[(0x6402,field)])
    # >EXPERT rebinds six addresses before reading the newly installed limits.
    for rules, conditions in [(0,0),(3,5),(255,254)]:
        a = 0xd600
        run("base",0xb73c,[],[(a,rules+256*conditions)],args=[a],updates=[
            (0xb6c0,a),(0xb6ce,a+1),(0xb6dc,a+2),(0xb6ea,a+3),
            (0xb6f8,a+3+2*rules),(0xb706,a+3+2*(rules+conditions))])
    # Color words use an index byte and the live color table.
    colors = [p for p in idx.starts["base"] if idx.codes["base",p] == 0x4ef5]
    check(len(colors)==16, "Unexpected color dictionary")
    for slot,p in enumerate(colors):
        run("base",p,[0x80+slot],[(0x4edd+slot,0x80+slot)])
    # Only the middle byte of each IFIELD descriptor selects the instance address.
    for unit,p in [("ITEMS-OV",0xe011),("ITEMS-OV",0xe016),("ITEMS-OV",0xe01b),
                   ("HYPER-OV",0xdbe1),("DPART-OV",0xef6e)]:
        offset = idx.cell(unit,p+1) & 255
        run(unit,p,[0x63ef+offset])
        run(unit,p,[0x63ef+offset],[(p,offset*256+255),(p+1,offset)])
    # The DPART cleanup path clears the encounter byte, leaving phrase data alone.
    run("DPART-OV",0xf3c5,[],[(0x640a,0xab01),(0x63fa,0x3456)],end=0xf3cb,
        updates=[(0x640a,0xab00),(0x63fa,0x3456),(0x63ee,0x00ff)])
    # CSPEED dispatches through CASE and !MAXSPEED updates a "constant".
    for context, vessels, speed in [(0,0,12),(3,2,1),(4,0,6),(4,1,6),(4,2,3),(4,7,2),(5,1,12)]:
        run("HYPER-OV",0xe929,[],[(0x5a5c,context),(0x579c,vessels),
            (0xe925,9),(0xe921,4),(0xd9d8,77)],updates=[(0xe925,0),(0xe921,0),(0xd9d8,speed)])
    # Both EASY-BITS passes and final threaded corrections in SQRT.
    for n in (0,1,2,3,4,15,16,17,65535,65536,65537,0x7fffffff,0x80000000,0xfffe0001,0xffffffff):
        run("base",0x4ba7,[isqrt(n)],args=[n & 65535,n >> 16])
    # Cross a low-word rollover and test the strict response deadline.
    run("COMM-OV",0xdd69,[],[(0x188,1),(0x18a,60000)],updates=[(0xda4f,2),(0xda51,14464)])
    for now in (14463,14464,14465):
        run("COMM-OV",0xe946,[int(now>14464)],
            [(0x188,2),(0x18a,now),(0xda4f,2),(0xda51,14464)])
    print(f"SF1: {count} threaded gameplay comparisons passed")


def primitives(idx):
    """Run the original word up to NEXT and compare with Call on the same input."""
    count = 0
    def case(op, args=(), unit="base", setup=(), cfa=None):
        nonlocal count
        m = bytearray(65536)
        for u in dict.fromkeys(("base",unit)):
            origin, data = idx.units[u]
            m[origin:origin+len(data)] = data
        for a,v in setup:
            put(m,a,v & 65535)
        sp = 0xf6c0 - 2*len(args)
        struct.pack_into(f"<{len(args)}H",m,sp,*(x & 65535 for x in reversed(args)))
        stop = 0x1652 if cfa is not None else m.index(b"\xad\x8b\xd8\xff\x27",op+1)
        check(stop == 0x1652 or stop-op < 512, f"NEXT at {stop:x} for {op:x}")
        execute(m,op,stop,sp,0xf7d0,compare=op-2 if cfa is None else cfa)
        count += 1

    for ch, radix in [('A',16),('F',16),('G',16),('2',2),('1',2),('9',10),
                      ('0',0),(':',16),('@',16),('a',16),('Z',36),('0',0x102)]:
        case(0x14bd,[ord(ch),radix])
    case(0x14bd,[0x1241,16])
    # The original has two NEXT sites for each loop. Assert the branch
    # destination in the x86 run and compare SI, BP and loop cells to C.
    for op, index, limit, step, stop in [
        (0x1593,1,0x8000,1,0x15a1), (0x1593,0x8000,1,1,0x15ac),
        (0x1593,0xffff,1,1,0x15a1), (0x1593,3,4,1,0x15ac),
        (0x15d2,1,0x8000,None,0x15eb), (0x15d2,0x7fff,1,None,0x15e0),
        (0x155e,3,2,-1,0x1572), (0x155e,2,2,-1,0x1582),
        (0x155e,1,2,1,0x1582), (0x155e,0,2,0,0x1572)]:
        m = bytearray(65536)
        origin, data = idx.units["base"]
        m[origin:origin+len(data)] = data
        put(m,0xf7d0,index)
        put(m,0xf7d2,limit)
        put(m,0x800,0xfff0)
        if step is not None:
            put(m,0xf6be,step & 65535)
        execute(m,op,stop,0xf6c0 if step is None else 0xf6be,0xf7d0,compare=op-2)
        count += 1

    # Use actual divide exceptions, including overflow of the destination.
    for op,args in [
        (0xf4e,[21,0]),(0xf4e,[-32768,-1]),(0xf4e,[-21,4]),
        (0xf62,[31,0]),(0xf62,[-31,5]),(0xf62,[-32768,-1]),
        (0x11ed,[36,0,0]),(0x11ed,[2,7,7]),(0x11ed,[65535,6,7]),
        (0x718d,[20,15,900,7]),(0x718d,[9,1025,0,7]),(0x718d,[65535,9,20,3]),
        (0x36bb,[4]),(0x36bb,[1]),(0x21c9,[])
    ]:
        case(op,args,setup=[(0x2d27,6),(0x790,0x8000)])
    for offset in [3,4,270,768]:
        case(0x75d7,setup=[(0x54b0,0x6398-offset)])
    case(0x9970,[5,8],setup=[(0x6223,0),(0x6213,1),(0x6211,1)])
    case(0xdf13,[32,4,1],"ORBIT-OV")
    case(0xdf13,[12,-7,0],"ORBIT-OV")
    for op in (0x1ab5,0xb869,0xe211,0xe2db,0xe312,0xe90b,0xe963,0xee6d):
        unit, word = next(key for key,v in idx.codes.items() if v == op)
        case(op,unit=unit,cfa=word-2)

    for op,args in [
        (0xed8,[]),(0x1047,[0xcafe]),(0x4910,[0]),(0x4910,[15]),(0x4910,[-1]),
        (0x95be,[3,5]),(0x8d66,[0x4321]),(0x9841,[8,15,2,3]),
        (0xbbf,[0x700,0]),(0xbf1,[0xabcd,0x700,0]),(0xc71,[0xcafe,0x701,0]),
        (0xca7,[0x700,0]),(0x4bd9,[0,0x700]),(0xce4,[0x700,0x702,7]),
        (0x48dc,[0,0x700,0,0x702,7]),(0x29e1,[0x700]),(0x2a18,[0x710,4,0xabcd]),
        (0x2a36,[0x700,0x710,4]),(0x39ee,[0x700,6,0x710,2]),(0x39ee,[0x700,2,0x710,2])
    ]:
        case(op,args,setup=[(0x7a4,0),(0x700,0x1234),(0x702,0x5678),(0x710,0x5678),
                            (0x4e49,10),(0x4e53,11),(0x595d,8),(0x596b,5)])
    for op,args in [
        (0xead1,[]),(0xeadc,range(7)),(0xeaea,[4]),(0xeaf8,[1234,4]),
        (0xed34,[4]),(0xed44,[2]),(0xed50,[2]),(0xed62,[0x1234,2]),
        (0xee65,[0x700]),(0xee96,[33,44,55]),(0xeec2,[1,2,3]),
        (0xeecc,[15]),(0xeecc,[10]),(0xeee5,[])
    ]:
        case(op,args,"FRACT-OV",[(0xeacd,0x6fc),(0xed30,0x704),(0xed81,15),
            (0xed7d,0x700),(0x700,0x1234),(0x702,0x5678),(0x704,0xabcd),
            (0x5144,0),(0x52b3,0),(0x55d8,0)])
    for op,args in [(0xdf02,[]),(0xdf13,[0xf4,0x103,5]),(0xdf13,[10,-3,-2]),
                    (0xe48c,range(8)),(0xe4aa,range(8))]:
        case(op,args,"ORBIT-OV")
    for u in range(5):
        for v in range(5):
            case(0xdd2c,[u,v],"ORBIT-OV",[(0xdc20,0x700)] +
                 [(0x700+2*i,x) for i,x in enumerate([-11,9,20,-16,31,0,1,2])])
    for op in (0xe16b,0xe1b6,0xe228):
        case(op,unit="ORBIT-OV",setup=[
            (0x5686,2),(0x5dd3,0),(0x569b,0x700),(0x5dde,0x710),(0x56a6,0x720),
            (0x700,0x0102),(0x702,0x807f),(0x704,0x4567),
            (0x710,0x03fa),(0x712,0x7f80),(0x714,0x0506),
            (0x720,-30),(0x722,11),(0x724,9),(0x726,17),(0x728,-22),(0x72a,15),
            (0xdc14,8),(0xdc10,-3),(0x5dec,13),(0x5dfa,17)])
    for op,unit in [(0xe8f3,"MOVE-OV"),(0xefd9,"MAPS-OV")]:
        case(op,[4,9],unit)
    for points,opened in [([(1,2),(10,12)],1),([(-10,4),(-5,40)],1),
            ([(-10,2),(11,12),(50,210),(170,70)],0),([(-10,8),(180,16)],1)]:
        data = [(0x569b,0x6000),(0x56a6,0x6100),(0x56b0,0x6200),(0x56bb,0x6300),
                (0x5738,0),(0x5745,159),(0x5752,0),(0x575f,199),
                (0x5686,len(points)),(0x56f4,opened)]
        for i,(x,y) in enumerate(points):
            data.extend([(0x6000+4*i,y),(0x6002+4*i,x)])
        case(0x8783,setup=data)
        case(0x9390,[1,2,160,201],setup=data)
    for n in (0,1,0x7fffffff,0x80000000,0xffffffff):
        for op in (0x4b08,0x10b9):
            case(op,[n & 65535,n >> 16])
    case(0x0fb5,[65535,65535])
    # Dirty byte on either end of each block and the instance buffer.
    buffers = [(0x54a1,0xf7d0),(0x54a5,0xfbe0),(0xf7d2,0),(0xfbe2,0),(0x63ee,0)]
    for first,size in [(0xf7d8,1024),(0xfbe8,1024),(0x63ef,270)]:
        for a in (first-1,first,first+size-1,first+size):
            case(0x6d12,[a],setup=buffers)
    # Lower bounds use JS after a 16-bit subtraction, upper bounds use JLE.
    for lo,hi in [(0,10),(-5,5),(0x7ff0,0x7fff),(-32768,-32760)]:
        for x in (lo-1,lo,hi,hi+1,lo+32768):
            for coords in ([x,lo],[lo,x]):
                case(0x992d,coords,setup=[(0x5b31,lo),(0x5b3c,lo),(0x5b22,hi),(0x5b26,hi)])
    print(f"SF1: {count} additional guest comparisons passed")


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
    print(f"SF{game}: seven TIME cases, two clock interrupts and four original stack primitives passed")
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
    sf1 = Index(1)
    for game in (1,2):
        idx = sf1 if game == 1 else Index(2)
        if game == 2:
            compare_kernels(sf1,idx)
        if not args.static_only:
            runtime(idx,execute,put)
            stacks(idx,args.captures)
            if game == 1:
                planet_scans()
                icons(idx)
                primitives(idx)
                gameplay(idx)
        simulation(idx)
        starport(idx)
        rows=list(tasks(idx))
        check(len(rows)==11, "Review changed task sites")
        out.writerows(rows)
    if args.write_map:
        args.write_map.write_text(buf.getvalue())
    else:
        check(buf.getvalue()==(ROOT/"docs/saves/task-callbacks.csv").read_text(),"Task map changed")
    print("22 direct task sites and both simulation paths checked")


if __name__ == "__main__":
    main()
