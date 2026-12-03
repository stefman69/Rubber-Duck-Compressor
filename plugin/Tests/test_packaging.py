"""Portable staging and resource verification contract; Windows APIs mocked here."""
import ctypes as C
import tempfile
import unittest
import sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from Tools.Package import stage_bundle
from Tools.NativeResources import register_and_verify, WinResourceAPI
from Tools.WindowsResources import NAMES

class FakeAPI:
    def __init__(self, corrupt=False): self.corrupt=corrupt
    def write(self,binary,assets): self.assets=assets
    def read(self,binary,assets):
        result=[a[2] for a in self.assets]
        if self.corrupt: result[0]=b'invalid'
        return result

class Tests(unittest.TestCase):
    def test_staging_and_registration(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d); raw=root/'raw'; p=raw/'Contents'/'x86_64-win'/'RubberDuck.vst3';p.parent.mkdir(parents=True)
            # Minimal PE signature sufficient for staging contract; deliberately no artwork bytes.
            pe=bytearray(128);pe[:2]=b'MZ';pe[60:64]=(64).to_bytes(4,'little');pe[64:70]=b'PE\0\0\x64\x86';p.write_bytes(pe)
            font=root/'Roboto-Regular.ttf';font.write_bytes(b'font test fixture')
            binary=stage_bundle(raw,root/'Rubber Duck.vst3',ROOT/'Assets',font,root)
            self.assertEqual(binary.name,'Rubber Duck.vst3')
            self.assertEqual(binary.read_bytes(),bytes(pe))
            api=FakeAPI();register_and_verify(binary,note=lambda x:None,api=api)
            self.assertEqual([(a[0],a[1]) for a in api.assets],[(n,k) for n,k,_ in NAMES])
            self.assertEqual(api.assets[0][2],(ROOT/'Assets/duck.png').read_bytes())
            with self.assertRaisesRegex(RuntimeError,'DUCK.PNG'):
                register_and_verify(binary,note=lambda x:None,api=FakeAPI(True))
    def test_native_write_contract(self):
        # Run actual ctypes call wiring with substitutes for Win32 entry points.
        api=WinResourceAPI.__new__(WinResourceAPI); calls=[]
        api.begin=lambda path,delete: calls.append(('begin',delete)) or 7
        api.update=lambda h,kind,name,lang,ptr,size: calls.append((kind,name,lang,C.string_at(ptr,size))) or True
        api.end=lambda h,discard: calls.append(('end',discard)) or True
        api.write(Path('test.vst3'),[('DUCK.PNG','PNG',b'test bytes')])
        self.assertEqual(calls,[('begin',False),('PNG','DUCK.PNG',0,b'test bytes'),('PNG','DUCK.PNG',0x409,b'test bytes'),('end',False)])
        calls.clear();api.update=lambda *a:False
        def fail(stage): raise OSError(stage)
        api.fail=fail
        with self.assertRaises(OSError):api.write(Path('test.vst3'),[('DUCK.PNG','PNG',b'test')])
        self.assertEqual(calls,[('begin',False),('end',True)])
    def test_no_old_revision_lookup(self):
        text=(ROOT/'BUILD.py').read_text()
        self.assertNotIn('ROOT.parent',text)
        self.assertNotIn('args.iplug2',text)
        self.assertIn("framework=ROOT/'deps'/'iPlug2'",text)
        self.assertLess(text.index('register_and_verify(binary'),text.index('run(checks[0],binary'))
        self.assertLess(text.index('run(checks[0],binary'),text.index('installed,backups=install_bundle'))
if __name__=='__main__':unittest.main(verbosity=2)
