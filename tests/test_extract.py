import unittest, tempfile, pathlib, json, sys, zipfile
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from extract_registry import parse,collect
class RegistryTests(unittest.TestCase):
    def test_comments(self):
        self.assertEqual(parse(b'{"url":"https://x",/* comment */"value":1// line\n}'),{'url':'https://x','value':1})
        with self.assertRaises(ValueError): parse(b'{bad')
    def test_pack_and_duplicate(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=pathlib.Path(tmp)/'pack.zip'
            data={'gunpack.meta.json':{},'data/test/index/ammo/a.json':{'stack_size':60},'data/test/index/guns/g.json':{'type':'pistol','data':'test:g_data'},'data/test/data/guns/g_data.json':{'ammo':'test:a','fire_mode':['semi']}}
            with zipfile.ZipFile(p,'w') as z:
                for n,x in data.items():z.writestr(n,json.dumps(x))
            r=collect([p]);self.assertEqual(r['guns'][0]['mode'],'SEMI');self.assertEqual(r['ammo'][0]['limit'],60)
            with self.assertRaises(ValueError):collect([p,p])
    def test_reference_starters(self):
        r=json.loads((pathlib.Path(__file__).resolve().parents[1]/'docs/default-registry.json').read_text())
        guns={g['id']:g['ammo'] for g in r['guns']};ammo={a['id']:a['limit'] for a in r['ammo']}
        for g,a in {'glock_17':'9mm','m1911':'45acp','cz75':'9mm','p320':'45acp','m9a4':'9mm'}.items():
            self.assertEqual(guns['tacz:'+g],'tacz:'+a);self.assertEqual(ammo['tacz:'+a],60)
