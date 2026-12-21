"""Reconstruct initial DOS system membership independently of spreadsheet order."""
from collections import Counter
import csv
from start_state import pointer, tree
from write_paths import ROOT, check, images, references, u16


def children(b, parent):
    # tree() has already validated the circular lists and their backlinks.
    head = current = pointer(b, parent+6)
    while current:
        yield current
        current = pointer(b, current)
        if current == head:
            break


def systems(b, nodes):
    for p, path in sorted(nodes.items()):
        if path[-1] != 23:
            continue
        planets = []
        for item in children(b,p):
            if b[item+9] == 11:  # initialized systems may use one box per body
                item, = children(b,item)
            kind = b[item+9]
            check(kind in (24,32,61), f"Unexpected system child at {item:x}")
            if kind == 32:
                planets.append(item)
        slots = [n for n in range(1,9) if b[p+17] & (1 << (n-1))]
        check(len(slots) == len(planets), f"Orbit count at {p:x}")
        yield p, list(zip(slots,planets))


def main():
    for game in (1,2):
        a,b = references(game).values()
        units,entries,_ = images(game)
        nodes,_ = tree(b,entries[1][1]-len(a),entries[1][2]-len(a))
        counts = Counter(path[-1] for path in nodes.values())
        expected = (270,811,318,64,70) if game==1 else (165,542,286,65,27)
        check(tuple(counts[k] for k in (23,32,61,45,46))==expected, "Changed world counts")
        found = set()
        out = ROOT/f"build/audit/sf{game}-orbits.csv"
        out.parent.mkdir(exist_ok=True,parents=True)
        with out.open("w",newline="") as f:
            writer = csv.writer(f,lineterminator="\n")
            writer.writerow("system_offset x y class mask slot planet_offset species".split())
            for p, pairs in systems(b,nodes):
                star = [hex(p),u16(b,p+13)/8,u16(b,p+15)/8,chr(b[p+10]),hex(b[p+17])]
                if not pairs:
                    writer.writerow(star+['','',''])
                for slot,planet in pairs:
                    check(planet not in found,"Repeated planet")
                    found.add(planet)
                    writer.writerow(star+[slot,hex(planet),b[planet+10]])
        check(found=={p for p,path in nodes.items() if path[-1]==32}, "Unassigned planets")
        encounters = [p for p,path in nodes.items() if path[-1]==61]
        check(all(b[p+27]==1 for p in encounters),"Encounter enable flags")
        if game==2:
            check(Counter(b[p+28:p+30] for p in encounters)=={b'\0\1':223,b'\1\0':63},
                  "Past and present encounter flags")
        # Translate worksheet file addresses to loaded overlay parameter addresses.
        tables = ([(84,0x36161,0xeb81,50),(133,0x57554,0xed04,12),(133,0x57a7a,0xf22a,14)]
                  if game==1 else
                  [(84,0x37756,0xea76,50),(133,0x515de,0xe9ae,26),(133,0x51c05,0xefd5,26)])
        for index,offset,addr,size in tables:
            name,start,*_ = entries[index]
            origin,overlay = units[name]
            pos = addr-origin
            check(start-len(a)+pos==offset and u16(overlay,pos-2)==0x1d29 and
                  overlay[pos:pos+size]==b[offset:offset+size], f"{name} table {addr:x}")
        print(f"SF{game} {counts[23]} systems, {len(found)} planets, {len(encounters)} encounters, three overlay tables")


if __name__=='__main__':
    main()
