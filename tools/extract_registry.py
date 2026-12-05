#!/usr/bin/env python3
"""Offline development metadata inspector; not an authoritative runtime registry."""
import argparse, io, json, re, zipfile, pathlib
MAX_JSON=2_000_000
# Remove comments without touching strings, as permitted by TACZ's parser.
TOK=re.compile(r'"(?:\\.|[^"\\])*"|//[^\r\n]*|/\*[\s\S]*?\*/')
def parse(data):
    if len(data)>MAX_JSON: raise ValueError('JSON too large')
    return json.loads(TOK.sub(lambda m:m.group() if m.group().startswith('"') else ' ',data.decode('utf-8-sig')))
PAT=re.compile(r'^data/([a-z0-9_.-]+)/(index/guns|index/ammo|data/guns)/([a-z0-9_./-]+)\.json$')
def pack_members(path):
    if path.is_dir():
        if not (path/'gunpack.meta.json').is_file(): raise ValueError('Missing pack metadata: '+str(path))
        parse((path/'gunpack.meta.json').read_bytes())
        for p in (path/'data').rglob('*.json'):
            name=p.relative_to(path).as_posix()
            if PAT.fullmatch(name): yield name,parse(p.read_bytes())
    else:
        with zipfile.ZipFile(path) as z:
            names=z.namelist()
            roots=[n[:-len('gunpack.meta.json')] for n in names if n.endswith('gunpack.meta.json')]
            if len(roots)!=1: raise ValueError('Expected exactly one pack root (client ZIP or individual gun pack)')
            root=roots[0];parse(z.read(root+'gunpack.meta.json'))
            for n in names:
                if n.startswith(root) and PAT.fullmatch(n[len(root):]):
                    if z.getinfo(n).file_size>MAX_JSON: raise ValueError('JSON too large: '+n)
                    yield n[len(root):],parse(z.read(n))
def collect(paths):
    tables={k:{} for k in ('index/guns','index/ammo','data/guns')}
    for p in paths:
        for name,j in pack_members(p):
            ns,kind,key=PAT.fullmatch(name).groups();rid=ns+':'+key
            if rid in tables[kind]: raise ValueError('Duplicate definition (runtime precedence unresolved): '+kind+' '+rid)
            tables[kind][rid]=j
    ammo=[];guns=[]
    for rid,j in sorted(tables['index/ammo'].items()):
        n=j.get('stack_size',64)
        if type(n)!=int: raise ValueError('Invalid stack size '+rid)
        ammo.append({'id':rid,'limit':64 if n<=0 else min(64,n)})
    ammo_ids={a['id'] for a in ammo}
    for rid,j in sorted(tables['index/guns'].items()):
        d=tables['data/guns'].get(j.get('data'))
        if not isinstance(d,dict) or not j.get('type'): continue
        modes=d.get('fire_mode',[])
        if not modes or any(m not in ('auto','semi','burst') for m in modes) or d.get('ammo') not in ammo_ids: continue
        guns.append({'id':rid,'ammo':d['ammo'],'mode':modes[0].upper(),'heat':bool(d.get('heat'))})
    return {'guns':guns,'ammo':ammo}
def main():
    ap=argparse.ArgumentParser();ap.add_argument('packs',nargs='+',type=pathlib.Path);ap.add_argument('-o','--output',type=pathlib.Path,required=True);a=ap.parse_args();r=collect(a.packs);a.output.write_text(json.dumps(r,indent=2)+'\n');print(f"{len(r['guns'])} guns, {len(r['ammo'])} ammo definitions (metadata candidates only)")
if __name__=='__main__':main()
