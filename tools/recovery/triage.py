"""Separate source differences by release mechanism and evidence strength."""
from collections import Counter


def stores(idx):
    """Direct LIT address followed by a known store. Exclude indirect uses."""
    for (unit, site), ref in sorted(idx.refs.items()):
        if ref != ("C", 0x175f):
            continue
        target = idx.cell(unit, site+2)
        scope = "base" if target in idx.words["base"] else unit
        if idx.codes.get((scope, target)) != 0x2214:
            continue
        op = idx.name(unit, site+4)
        if op not in ("!", "!_3", "ON", "ON_3", "OFF", "+!", "C!", "C!_2"):
            continue
        if idx.refs[unit, site+4][0] != "C":
            continue
        yield dict(unit=unit, caller=idx.owner(unit, site), site=f"{site+4:04x}",
                   operation=op, scope=scope, address=f"{target:04x}",
                   name=idx.words[scope][target], initial=idx.cell(scope, target))


COLUMNS = "unit caller site operation scope address name initial"


def classify(idx, row, written):
    unit, p = row['target']
    opcode = idx.codes[unit,p]
    kind = row['comparison']
    if kind == 'different-field':
        origin, data = idx.units[unit]
        key = tuple(data[p-origin:p-origin+3])
        row['release'] = '/'.join(map(str,key))
        row['historical'] = '/'.join(map(str,row['key']))
        if key[1] != row['key'][1]:
            return 'field-offset'
        return 'field-metadata'
    if kind == 'different-value':
        row['release'] = idx.cell(unit,p)
        row['historical'] = row['key'][0]
        if row['target'] in written:
            return 'direct-store'
        if 'patch later' in row['source'].lower():
            return 'placeholder'
        return 'value-review'
    if opcode == 0x4ef5:
        return 'palette-lookup'
    if row['method'].startswith('global-'):
        return 'scope-review'
    if opcode == p:
        return 'machine-code'
    return 'kind-review'


def report(idx, differences, write):
    sites = list(stores(idx))
    write('constant-stores.csv', COLUMNS, sites)
    written = {(r['scope'],int(r['address'],16)) for r in sites}
    for d in differences:
        d['category'] = classify(idx,d,written)
    write('triage.csv', 'category name unit address label opcode historical release kind method path line page', differences)
    print('Constant stores:',len(sites),'targets:',len(written))
    print('Discrepancies:',Counter(d['category'] for d in differences))
