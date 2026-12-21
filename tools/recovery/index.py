"""Join original source locations to the verified SF1 code index without renaming it."""
from collections import Counter, defaultdict
import csv
import hashlib
import json
import re
import sys
from pathlib import Path

from extract import OUT, ROOT
from verify import reviewed
from triage import report
sys.path.insert(0,str(ROOT/"tests"))
from write_paths import Index, check, u16


def write(name, fields, rows):
    with (OUT/name).open('w',newline='',encoding='utf-8') as fp:
        writer = csv.DictWriter(fp,fields.split(),lineterminator='\n',extrasaction='ignore')
        writer.writeheader()
        writer.writerows(rows)


def pages(row):
    version = hashlib.sha256(Path(__file__).with_name('scan.swift').read_bytes()).hexdigest()
    files = sorted((OUT/'ocr'/(row['sha256']+'-'+version[:12])).glob('*.json'))
    check(files, 'OCR missing for '+row['path'])
    for page,path in enumerate(files,1):
        boxes = json.loads(path.read_text())
        lines = []
        for col in sorted({box[6] for box in boxes}):
            items = sorted((b for b in boxes if b[6]==col),key=lambda b:b[1]+b[3]/2)
            groups = []
            for x,y,w,h,conf,s,c in items:
                mid = y+h/2
                if not groups or mid-groups[-1][0] > .0058:
                    groups.append((mid,[]))
                groups[-1][1].append((x,s))
            lines.extend(' '.join(t for _,t in sorted(g)).strip() for _,g in groups)
        yield page,lines


def documents():
    docs = list(csv.DictReader((OUT/'inventory.csv').open()))
    scans = []
    for row in docs:
        dest = OUT/'text'/(row['path']+'.txt')
        if row['kind']=='scan':
            dest.parent.mkdir(parents=True,exist_ok=True)
            with dest.open('w') as out:
                for page,lines in pages(row):
                    print(f'--- PDF page {page} ---',file=out)
                    scans.append(dict(path=row['path'],page=page,lines=len(lines)))
                    print(*lines,sep='\n',file=out)
        row['lines'] = dest.read_text().splitlines()
    write('pages.csv','path page lines',scans)
    check(len(scans)==360, f'Expected 360 pages, got {len(scans)}')
    print('Documents:',Counter(d['kind'] for d in docs),'pages',len(scans),
          'empty pages',sum(not s['lines'] for s in scans))
    return docs


# Aliases reflect source titles. Don't infer an overlay from a reused file ID.
GROUP = {'ANALYSIS':'ANALYZE-OV','BUTTONS':'SHIPBUTTONS','COMMSPEC':'COMMSPEC-OV',
         'HYPERMSG':'HYPERMSG-OV','FLUXEFCT':'FLUX-EFFECT','LISTICON':'LISTICONS',
         'SBOOT':'base','DOSPARM':'base'}
KINDS = {'CREATE':None,':':0x224c,'HEAD:':0x224c,'CODE':None,'CODE:':None,'SUB:':None,
         'IFIELD:':0x744d,'TABLE':0x5275,'V:':0x1d29,'V=':0x1d29,
         '2V:':0x1d29,'2V=':0x1d29,'VARIABLE':0x1d29,'CONSTANT':0x2214,
         'C:':0x2214,'C=':0x2214,'CASE:':None,'IARRAYS':None,'2CONSTANT':None}
DECL = re.compile(r'(?<!\S)('+'|'.join(map(re.escape,KINDS))+r')\s+(\S+)',re.I)
ANON = re.compile(r'W[0-9A-F]{4}$')
NORMAL = str.maketrans({'›':'>','‹':'<','−':'-','’':"'",'“':'"','”':'"'})


def definitions(doc,idx):
    name = doc['path']
    kind = doc['kind']
    if kind not in ('kernel','scan','blocks') or 'Development/' in name:
        return
    title = re.split(r'[_.]',Path(name).name)[0].upper()
    unit = 'base' if kind=='kernel' else GROUP.get(title,title)
    if unit not in idx.words:
        unit += '-OV'
    if unit not in idx.words:
        unit = ''
    page = ''
    for n,raw in enumerate(doc['lines'],1):
        if raw.startswith('--- PDF page '):
            page = int(raw.split()[3])
            continue
        line = raw.strip().translate(NORMAL)
        if page:
            line = re.sub(r'^(?:[0-9]|1[0-5])\s+', '', line)
        # Remove Forth comments, but keep words like (PLANET) intact.
        code = re.sub(r'(?<!\S)\(\s.*?(?:\)|$)',lambda m:' '*len(m[0]),line)
        code = re.split(r'(?<!\S)\\|(?<!\S)\.?"\s',code)[0]
        for m in DECL.finditer(code):
            op,word = (v.upper() for v in m.groups())
            if word in ('(',')',';','--','T:','\\') or word.isdigit():
                continue
            prefix = code[:m.start()].strip()
            if op in ('CREATE',':','CODE','HEAD:','SUB:','CODE:') and prefix and not prefix.endswith((';','HEX','DECIMAL')):
                continue
            if word in ('OPEN-OVERLAY','IMMEDIATE') or len(word)>40:
                continue
            numbers = prefix.split()[-3:]
            key = ()
            if op=='IFIELD:' and len(numbers)==3 and all(v.isdecimal() and int(v)<256 for v in numbers):
                key = tuple(map(int,numbers))
            if op in ('C:', 'C=', 'CONSTANT') and re.fullmatch(r'-?[0-9]+',prefix):
                key = (int(prefix)&65535,)
            comment = re.search(r'\(\s+([^)]*--[^)]*)\)',line[m.end():])
            if not comment and op=='HEAD:' and n<len(doc['lines']):
                comment = re.match(r'\s*T:\s+\(\s+([^)]*--[^)]*)\)',doc['lines'][n],re.I)
            yield dict(path=name,line=n,page=page,block=(n-1)//16 if kind=='blocks' else '',
                       kind=op,name=word,scope=unit,signature=comment[1].split('\\')[0].strip() if comment else '',
                       source=raw.strip(),key=key,ocr=bool(page))


def headers(idx):
    # Traverse the four linked name chains directly, independently of renamewords.
    result = {}
    for unit in idx.words:
        start,data = idx.units[unit]
        heads = [0xd40f,0xd480,0xd449,0xd46d] if unit=='base' else [u16(data,i) for i in range(10,18,2)]
        for a in heads:
            while a:
                i = a-start
                check(2 <= i < len(data)-1, f'Invalid header {unit}:{a:x}')
                length = data[i]&31
                end = i+1
                while data[end]<128:
                    end+=1
                mask = 127 if unit=='base' and length>1 else 0
                raw = ''.join(chr((b^mask)&127) for b in data[i+1:end+1]) if length else ''
                p = start+end+3
                check((unit,p) not in result and (unit,p) in idx.codes, f'Bad chain {unit}:{p:x}')
                result[unit,p] = raw.upper()
                a = u16(data,i-2)
    return result


def join(idx,docs):
    verified = {(path,line,word):(unit,int(addr,16))
                for unit,addr,_,word,path,line,_,_ in reviewed(idx)}
    raw = headers(idx)
    named = defaultdict(set)
    fields = defaultdict(list)
    names = {}
    for k,op in idx.codes.items():
        u,p = k
        label = idx.words[u][p].upper()
        names[k] = {raw.get(k,''),label,re.sub(r'_\d+$','',label)} - {''}
        for name in names[k]:
            named[name].add(k)
        if op == 0x744d:
            start,data = idx.units[u]
            fields[u,tuple(data[p-start:p-start+3])].append(k)
    def evaluate(d,k):
        op = idx.codes[k]
        wanted = KINDS[d['kind']]
        if wanted and wanted!=op:
            return 'different-kind'
        key = d['key']
        if key and len(key)==3:
            return 'field-match' if k in fields[k[0],key] else 'different-field'
        if key:
            return 'value-match' if idx.cell(*k)==key[0] else 'different-value'
        return ''
    rows = []
    for doc in docs:
        group = list(definitions(doc,idx))
        for d in group:
            u,w = d['scope'],d['name']
            key = (d['path'],d['line'],w)
            if key in verified:
                k = verified.pop(key)
                d.update(target=k,method='reviewed',comparison=evaluate(d,k))
                continue
            keys = sorted(k for k in named[w] if not u or k[0]==u)
            method = 'name'
            if not keys and u and len(d['key'])==3 and not d['ocr']:
                keys = fields[u,d['key']]
                method = 'field-layout'
            d['method'] = 'ambiguous' if len(keys)>1 else 'unresolved'
            d['options'] = ' '.join(f'{v}:{p:04x}' for v,p in keys)
            if len(keys)==1:
                k = keys[0]
                if method=='name':
                    method = 'header' if raw.get(k)==w else 'index-name'
                if not u:
                    method = 'global-'+method
                d.update(target=k,method=method,comparison=evaluate(d,k))
        # Only suggest unnamed slots between two anchors in the same typed run.
        # Never propagate these suggestions as anchors.
        anchors = [i for i,d in enumerate(group) if d.get('target') and d['scope']
                   and not d['ocr'] and not d['comparison'].startswith('different')]
        for i,j in zip(anchors,anchors[1:]):
            if not 1 < j-i <= 14:
                continue
            unit,lo = group[i]['target']
            _,hi = group[j]['target']
            targets = [(unit,p) for p in idx.starts[unit] if lo<p<hi]
            gap = group[i+1:j]
            if len(targets)!=len(gap) or any(d['method']!='unresolved' or
                    not ANON.fullmatch(idx.words[k[0]][k[1]]) or not KINDS[d['kind']]
                    or evaluate(d,k).startswith('different') for d,k in zip(gap,targets)):
                continue
            for d,k in zip(gap,targets):
                d.update(target=k,method='order-candidate',comparison=evaluate(d,k))
        rows.extend(group)
    for d in rows:
        if 'target' in d:
            u,p = d['target']
            d.update(unit=u,address=f'{p:04x}',opcode=f'{idx.codes[u,p]:04x}',
                     label=idx.words[u][p],header=raw.get((u,p),''))
    check(not verified, f'Unindexed reviewed declarations {verified}')
    return rows,raw


def viewer(docs,rows):
    data = {d['path']:dict(kind=d['kind'],lines=d['lines'],refs={}) for d in docs}
    for row in rows:
        ref = '  '.join(str(row.get(k,'')) for k in (
            'name','method','unit','address','label','comparison','category','signature','options') if row.get(k))
        data[row['path']]['refs'].setdefault(row['line'],[]).append(ref)
    template = Path(__file__).with_name('viewer.html').read_text()
    payload = json.dumps(data,ensure_ascii=True).replace('<',r'\u003c')
    (OUT/'index.html').write_text(template.replace('/*ARCHIVE*/',payload))


def main():
    docs = documents()
    idx = Index(1)
    rows,raw = join(idx,docs)
    fields = 'name kind path line block page scope method unit address opcode label header comparison signature source options'
    write('definitions.csv',fields,rows)
    candidates = [d for d in rows if d.get('label') and ANON.fullmatch(d['label'])]
    write('candidates.csv',fields,candidates)
    differences = [d for d in rows if d.get('comparison','').startswith('different')]
    write('differences.csv',fields,differences)
    report(idx,differences,write)
    viewer(docs,rows)
    print('Declarations:',len(rows),Counter(d['method'] for d in rows))
    print('Candidates:',len(candidates), 'distinct',len({d['target'] for d in candidates}))
    print('Headers:',len(raw),'matched addresses:',len({d['target'] for d in rows if 'target' in d}))


if __name__=='__main__':
    main()
