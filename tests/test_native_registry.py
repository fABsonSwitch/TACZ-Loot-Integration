"""Exercises the actual game-independent C++ scanner executable, not a Python replacement."""
import json, os, pathlib, subprocess, tempfile, unittest, zipfile
DRIVER=os.environ.get('TLI_REGISTRY_DRIVER')

def pack(root, name, files, zipped=False):
    files={'gunpack.meta.json': {'namespace':'metadata_only'}, **files}
    if zipped:
        with zipfile.ZipFile(root/name,'w',zipfile.ZIP_DEFLATED) as z:
            for k,v in files.items():z.writestr(k,v if isinstance(v,str) else json.dumps(v))
    else:
        for k,v in files.items():
            p=root/name/k;p.parent.mkdir(parents=True,exist_ok=True);p.write_text(v if isinstance(v,str) else json.dumps(v))

@unittest.skipUnless(DRIVER,'C++ scanner driver not built; CI builds it')
class ScannerTests(unittest.TestCase):
    def run_driver(self,p,mode='all'):
        r=subprocess.run([DRIVER,str(p),mode],check=True,text=True,capture_output=True)
        return [x.split('\t') for x in r.stdout.splitlines()]
    def test_zip_folder_cross_reference_and_builtin(self):
        with tempfile.TemporaryDirectory() as td:
            p=pathlib.Path(td)
            pack(p,'tacz_default_gun',{'data/example/index/ammo/a.json':'{/* comment */"stack_size":16}','data/example/index/ammo/z.json':{'stack_size':0}})
            pack(p,'other.zip',{'data/other/index/guns/nested/g.json':{'type':'pistol','data':'other:nested/d'},'data/other/data/guns/nested/d.json':{'ammo':'example:a','fire_mode':['semi'],'builtin_attachments':{'stock':{'default':'other:stock'}}},'data/other/index/attachments/stock.json':{'type':'stock','data':'other:stock'},'data/other/data/attachments/stock.json':{},'data/other/index/ammo/single.json':{'stack_size':1},'data/other/index/ammo/max.json':{'stack_size':99},'data/other/index/ammo/bad.json':{'stack_size':'oops'},'data/other/index/guns/bad.json':{'type':'pistol','data':'other:missing'}},True)
            lines=self.run_driver(p);self.assertIn(['ammo','example:a','16'],lines);self.assertIn(['ammo','other:single','1'],lines);self.assertIn(['ammo','other:max','64'],lines);self.assertIn(['ammo','example:z','64'],lines)
            self.assertIn(['gun','other:nested/g','example:a','SEMI','1','AttachmentSTOCK=other:stock'],lines)
            self.assertFalse(any(x[1]=='other:bad' for x in lines[1:]))
            self.assertEqual(self.run_driver(p,'default')[0][1:4],['2','0','2'])
    def test_precedence_and_invalid_shadow(self):
        with tempfile.TemporaryDirectory() as td:
            p=pathlib.Path(td);k='data/a/index/ammo/x.json'
            pack(p,'first',{k:{'stack_size':1}});pack(p,'second',{k:{'stack_size':6}})
            last=list(p.iterdir())[-1].name;want='1' if last=='first' else '6';self.assertIn(['ammo','a:x',want],self.run_driver(p))
            (p/last/k).write_text('{broken');self.assertFalse(any(x[0]=='ammo' for x in self.run_driver(p)))
    def test_many_packs_and_malformed_zip(self):
        with tempfile.TemporaryDirectory() as td:
            p=pathlib.Path(td)
            for i in range(140):pack(p,f'p{i}.zip',{f'data/p{i}/index/ammo/a.json':{'stack_size':6}},True)
            (p/'broken.zip').write_text('not ZIP');self.assertEqual(self.run_driver(p)[0][1:4],['140','0','140'])
    def test_config_clamp_and_restore(self):
        with tempfile.TemporaryDirectory() as td:
            p=pathlib.Path(td);self.assertEqual(self.run_driver(p,'config')[0],['1 100 1 1']);f=p/'config/config.json'
            f.write_text(json.dumps({'gun_spawn_chance':-4,'ammo_spawn_chance':900,'guaranteed_starter_pistol':False,'include_additional_gunpacks':False}));self.assertEqual(self.run_driver(p,'config')[0],['0 100 0 0'])
            f.write_text(json.dumps({'restore_defaults_on_restart':True,'gun_spawn_chance':100}));self.assertEqual(self.run_driver(p,'config')[0],['1 100 1 1']);self.assertFalse(json.loads(f.read_text())['restore_defaults_on_restart'])
