import json,sys,pathlib
lines=pathlib.Path(sys.argv[1]).read_text(encoding="utf-8-sig").splitlines()
assert len(lines)==75 and '10000/10000 passed, failed 0' in lines[-1], lines[-1:]
for mask,line in enumerate(lines[:64]):
    d=json.loads(line)
    assert d['faultMask']==mask and not d['relay'] and d['seq']==mask+1
    for i,k in enumerate(['temperature','current','voltage','smoke','flame','oilLevel']):
        assert (d[k] is None)==bool(mask & (1<<i)), (mask,k)
    assert (d['pct']['smoke'] is None)==bool(mask&8)
    assert (d['pct']['flame'] is None)==bool(mask&16)
print("64/64 JSON fault masks and null values verified")
