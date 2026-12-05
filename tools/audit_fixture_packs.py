#!/usr/bin/env python3
"""Run the C++ scanner against private local fixtures without bundling their assets."""
import pathlib, subprocess, sys, tempfile, zipfile, shutil, os
from extract_registry import collect

def main():
    if len(sys.argv)<5:raise SystemExit('Usage: audit_fixture_packs.py DRIVER TACZ-client.zip ADDITIONAL.zip ADDITIONAL.zip [...]')
    driver=pathlib.Path(sys.argv[1]).resolve();packs=[pathlib.Path(x).resolve() for x in sys.argv[2:]]
    expected=collect(packs)
    with tempfile.TemporaryDirectory() as tmp:
        root=pathlib.Path(tmp)
        with zipfile.ZipFile(packs[0]) as z:
            prefix='gunpacks/tacz_default_gun/'
            for n in z.namelist():
                if not n.startswith(prefix) or not n.endswith('.json'):continue
                rel=n[len(prefix):]
                if rel!='gunpack.meta.json' and not(rel.startswith('data/') and any('/'+d+'/' in rel for d in ('index/guns','data/guns','index/ammo','index/attachments','data/attachments'))):continue
                path=root/'tacz_default_gun'/rel;path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(z.read(n))
        for i,p in enumerate(packs[1:]):
            dest=root/f'additional-{i}.zip'
            try:os.link(p,dest)
            except OSError:shutil.copyfile(p,dest)
        result=subprocess.run([str(driver),str(root),'all'],check=True,capture_output=True,text=True)
        print(result.stderr,file=sys.stderr,end='');print(result.stdout,end='')
        actual={v[1]:int(v[2]) for line in result.stdout.splitlines() if (v:=line.split('\t'))[0]=='ammo'}
        assert actual=={v['id']:v['limit'] for v in expected['ammo']},'Ammo candidate mismatch'
        print('PASS actual-pack ammo candidate audit (not a game test)')
if __name__=='__main__':main()
