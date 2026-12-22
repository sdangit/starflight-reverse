"""Read the two optional BIFF workbooks. Compare raw cells with verified DOS inputs."""
from collections import Counter
from bisect import bisect_left
import csv
from hashlib import sha256
from pathlib import Path
import re
import sys
import xlrd
from start_state import tree
from world_layout import systems
from write_paths import ROOT, images, references, u16, check

OUT = ROOT/'build/workbooks'
CLASSES = {'Stars':23,'Planets':32,'Encounters':61,'Fluxes':45,'Nebulae':46}
WIDTH = {'Artifacts':30,'Elements':23,'Encounters':(28,30),'Fluxes':19,
         'Nebulae':(17,18),'Races':20,'Ship Config':10,'Vessels':(73,36),
         'Weapon Damage':2,'Lifeforms':34,'Specialty Goods & Artifacts':32,
         'Standard Goods':27,'Trade Data':50,'Trade Routes':20}


def number(x):
    return str(int(x)) if isinstance(x,float) and x.is_integer() else str(x).strip()


def blocks(g, sheet, row):
    if sheet=='Star Systems':
        if row>=3:
            yield 'Stars',0,18+g
            yield 'Planets',21,11 if g==1 else 21
    elif row>=2 and (sheet!='Trade Routes' or row>=17):
        n = WIDTH[sheet]
        yield sheet,0,n[g-1] if isinstance(n,tuple) else n


def checks(g, label, data):
    # Worksheet columns are zero based. Keep byte reproduction and interpretation separate.
    if label in ('Stars','Nebulae','Encounters','Fluxes'):
        x = {'Stars':(38,44),'Nebulae':(20,21),'Encounters':(32,33),'Fluxes':(22,21)}[label][g-1]
        if label=='Fluxes':
            for i,p in enumerate((5,11,7,9)):
                yield x+2*i,u16(data,p)/8
        else:
            yield x,u16(data,7)/8
            yield x+(2 if label=='Nebulae' else 1),u16(data,9)/8
            if label=='Stars':
                yield x+2,chr(data[4])
                for bit in range(8):
                    yield (47 if g==1 else 49)+bit,'O' if data[11] & (1<<bit) else '.'
                if g==1:
                    yield 41,u16(data,5)
            if label=='Nebulae':
                yield x+3,data[4]
    if label=='Trade Data':
        for i in range(3):
            yield 83+i,data[46+i]
    if label=='Elements':
        yield 42,u16(data,16)*(10 if g==1 else 1)
    if label=='Standard Goods':
        yield 54,u16(data,24)
    if label in ('Artifacts','Specialty Goods & Artifacts'):
        yield 58 if g==1 else 60,u16(data,25)/10
        yield 59 if g==1 else 61,u16(data,27)
    if label=='Lifeforms':
        yield 57,u16(data,20)
        yield 58,data[28]/10
        yield 61,data[26]
        yield 63,u16(data,29)
    if label=='Vessels':
        for k,p in ([(79,9),(81,11),(83,14),(84,16)] if g==1 else [(42,7),(45,9),(48,12),(50,14)]):
            yield k,u16(data,p)
        yield (82 if g==1 else 47),data[13 if g==1 else 11]
    if label=='Encounters':
        for col in range(35,40):
            yield col,data[col-20]
        if g==1:
            yield 34,data[13]
            yield 41,'On' if data[21] else 'Off'
    if label=='Races':
        for i in range(12):
            yield (25 if g==1 else 24)+i,data[i+8]
    if label=='Ship Config' and len(data)==10:
        for i in range(5):
            yield 13+i,100*u16(data,8-2*i)
    if label=='Weapon Damage':
        yield 5,u16(data,0)


def audit(g, path, summary, issues, maps):
    raw = path.read_bytes()
    book = xlrd.open_workbook(file_contents=raw)
    digest=sha256(raw).hexdigest()
    print(g,digest,len(book.sheets()),'sheets',file=sys.stderr)
    check(digest in (ROOT/'docs/research/workbooks.sha256').read_text().split(),
          f'Unknown workbook revision for SF{g}. Review the sheet layout first.')
    _,entries,b = images(g)
    a = next(iter(references(g).values()))
    nodes,_=tree(b,entries[1][1]-len(a),entries[1][2]-len(a))
    ranks={planet:rank for _,pairs in systems(b,nodes)
           for rank,(_,planet) in enumerate(pairs,1)}
    offsets=sorted(nodes)
    wrong_orbits=0
    for sheet in book.sheets():
        for r,row in enumerate(sheet.get_rows()):
            for k,cell in enumerate(row):
                if cell.ctype==xlrd.XL_CELL_ERROR:
                    issues.writerow([g,sheet.name,xlrd.cellname(r,k),'','','excel-error',
                                     xlrd.error_text_from_code[cell.value],'','',''])
    covered={k:set() for k in CLASSES}
    directory = {name:(start,end) for name,start,end,*_ in entries.values() if end>start}
    for s in book.sheets()[1:3]:
        shift = 0 if 'A.COM' in s.name else len(a)
        for r in range(1,s.nrows):
            start,end,size,_,_,name,desc = s.row_values(r)
            if not str(start).startswith('0x'):
                continue
            lo,hi=int(start,16),int(end,16)
            pair=directory.get(str(name).strip()) if name else None
            delta = [lo+shift-pair[0],hi+1+shift-pair[1]] if pair else ['','']
            maps.writerow([g,s.name,r+1,start,end,size,hi-lo+1,name,*delta])
    for s in book.sheets()[3:]:
        counts = {}
        routes=bytearray()
        for r in range(s.nrows):
            v=s.row_values(r)
            for label,col,width in blocks(g,s.name,r):
                address=number(v[col])
                if not re.fullmatch('[a-fA-F0-9]{4,5}',address):
                    continue
                pos=int(address,16)
                c=counts.setdefault(label,Counter())
                c['rows']+=1
                end=width
                while end and v[col+end]=='':
                    end-=1
                if not end:
                    c['empty']+=1
                    continue
                # A sheet's first byte is often six bytes into an instance.
                # The last six then belong to the NEXT record. Test this
                # interpretation separately from the literal offset comparison.
                base=pos
                if g==2 and label=='Races':
                    base=entries[16][1]-len(a)+20*(r-2)
                if label in CLASSES:
                    # Align to the next independently traversed instance header.
                    # Never choose by matching the bytes under test.
                    header=offsets[bisect_left(offsets,pos-6)]
                    check(0<=header-(pos-6)<=10, f"Missing header {s.name} {r+1}")
                    base=header+6
                    if nodes[header][-1]==CLASSES[label]:
                        covered[label].add(header)
                indices=list(range(base,base+end))
                if label in CLASSES and end==width:
                    following=base+end-6
                    space=(-following)%1024
                    if 0<space<11:
                        indices[-6:]=[x+space for x in indices[-6:]]
                data=bytes(b[x] for x in indices)
                contiguous=b[pos:pos+end]
                clean=direct=True
                for j in range(end):
                    k=col+1+j
                    byte=number(v[k])
                    observed=contiguous[j]
                    value=int(byte,16) if re.fullmatch(r'[a-fA-F0-9]{1,2}',byte) else None
                    if value==observed:
                        c['equal']+=1
                    else:
                        direct=False
                    if value==data[j] and value==observed:
                        continue
                    reason='relocated' if value==data[j] else 'mismatch'
                    if value is None:
                        reason='unreadable'
                    c[reason]+=1
                    if reason!='relocated':
                        clean=False
                    issues.writerow([g,s.name,xlrd.cellname(r,k),label,hex(pos+j),reason,byte,f'{observed:02X}',hex(indices[j]),f'{data[j]:02X}'])
                # Rank depends on sibling order, independent of the copied
                # trailing bytes belonging to the next record.
                if label=='Planets' and header in ranks:
                    k=55 if g==1 else 58
                    if v[k]==ranks[header]:
                        c['verified']+=1
                    else:
                        c['review']+=1
                        issues.writerow([g,s.name,xlrd.cellname(r,k),label,hex(pos),'rank',v[k],ranks[header],'',''])
                if label=='Stars' and header in covered['Stars']:
                    k=47 if g==1 else 49
                    bits=''.join(v[k:k+8]).replace('O','1').replace('.','0')
                    if bits != format(data[11],'08b')[::-1]:
                        wrong_orbits+=1
                        check(bits==format(data[11],'b')[::-1].zfill(8),'Unexpected mask decode')
                if direct:
                    c['exact']+=1
                if clean:
                    c['aligned']+=1
                    if label=='Trade Routes':
                        if not routes:
                            first=r
                            origin=base
                        check(base==origin+len(routes),'Discontinuous route')
                        routes.extend(data)
                        if len(routes)<116:
                            continue
                        check(len(routes)==116,'Unexpected route length')
                        for i in range(5):
                            for j,k in enumerate((25,28,31,34)):
                                value=u16(routes,20+i*8+j*2)/8
                                target=first+1+i
                                if s.cell_value(target,k)==value:
                                    c['verified']+=1
                                else:
                                    c['review']+=1
                                    issues.writerow([g,s.name,xlrd.cellname(target,k),label,hex(origin),'decode',s.cell_value(target,k),value,'',''])
                        routes.clear()
                    if end==width or label=='Ship Config':
                        if label=='Encounters' and g==2 and header in covered[label]:
                            expected='Past' if data[22] else 'Present'
                            check(v[43]==expected and data[23]==1-data[22], 'Unexpected period')
                            c['verified']+=1
                        for k,expected in checks(g,label,data):
                            if v[k]=='':
                                continue
                            if expected==v[k]:
                                c['verified']+=1
                            else:
                                c['review']+=1
                                issues.writerow([g,s.name,xlrd.cellname(r,k),label,hex(pos),'decode',v[k],expected,'',''])
        check(not routes,'Truncated trade route')
        for label,c in counts.items():
            summary.writerow([g,label]+[c[k] for k in 'rows empty exact equal relocated mismatch unreadable aligned verified review'.split()])

    print(f'SF{g} incorrect orbit rows {wrong_orbits}',file=sys.stderr)
    for label,cl in CLASSES.items():
        all_nodes={addr for addr,path in nodes.items() if path[-1]==cl}
        check(covered[label]==all_nodes, f"SF{g} uncovered {label} {all_nodes-covered[label]}")
        print(f"SF{g} {label} {len(all_nodes)}",file=sys.stderr)


def main():
    folder=Path(sys.argv[1]) if len(sys.argv)>1 else Path.home()/'Downloads/starflight'
    OUT.mkdir(parents=True,exist_ok=True)
    with (OUT/'issues.csv').open('w',newline='') as f,(OUT/'maps.csv').open('w',newline='') as m:
        summary,issues,maps=[csv.writer(x,lineterminator='\n') for x in (sys.stdout,f,m)]
        summary.writerow('game table rows empty exact equal relocated mismatch unreadable aligned verified review'.split())
        issues.writerow('game sheet cell table offset reason sheet_value reference candidate_offset candidate_value'.split())
        maps.writerow('game sheet row start end size inclusive_size label start_delta end_delta'.split())
        for game in (1,2):
            audit(game,folder/f'sf{game}data.xls',summary,issues,maps)


if __name__=='__main__':
    main()
