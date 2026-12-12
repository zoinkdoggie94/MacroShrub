import importlib.util
import json
import struct
import tempfile
import unittest
import zipfile
from pathlib import Path
spec=importlib.util.spec_from_file_location('validator',Path(__file__).with_name('validate_package.py'))
v=importlib.util.module_from_spec(spec)
spec.loader.exec_module(v)

def macho(cpu):
    header=struct.pack('<IIIIIIII',0xfeedfacf,cpu,0,6,1,72,0,0)
    segment=bytearray(72);struct.pack_into('<II',segment,0,0x19,72);struct.pack_into('<I',segment,60,5)
    return header+segment+b'[GEODE_MODIFY_NAME][GEODE_MODIFY_ADDRESS]'

def payload():
    win=bytearray(128);win[:2]=b'MZ';struct.pack_into('<I',win,0x3c,64);win[64:68]=b'PE\0\0';struct.pack_into('<H',win,68,0x8664)
    arm32=bytearray(52);arm32[:6]=b'\x7fELF\x01\x01';struct.pack_into('<H',arm32,18,40)
    arm64=bytearray(64);arm64[:6]=b'\x7fELF\x02\x01';struct.pack_into('<H',arm64,18,183)
    intel,arm=macho(0x1000007),macho(0x100000c)
    mac=struct.pack('>II',0xcafebabe,2)+struct.pack('>IIIII',0x1000007,0,48,len(intel),0)+struct.pack('>IIIII',0x100000c,0,48+len(intel),len(arm),0)+intel+arm
    return {'mod.json':json.dumps({'id':v.MOD,'geode':'6.1.0','gd':dict.fromkeys(('win','mac','android','ios'),'2.2091')}),v.MOD+'.dll':win,v.MOD+'.android32.so':arm32,v.MOD+'.android64.so':arm64,v.MOD+'.ios.dylib':macho(0x100000c),v.MOD+'.dylib':mac}

class PackageTests(unittest.TestCase):
    def archive(self,files,compression=zipfile.ZIP_DEFLATED):
        path=Path(self.tmp.name)/'test.geode'
        with zipfile.ZipFile(path,'w',compression=compression) as z:
            for name,data in files.items():z.writestr(name,data)
        return path
    def setUp(self):self.tmp=tempfile.TemporaryDirectory()
    def tearDown(self):self.tmp.cleanup()
    def test_expected_structure(self):v.validate(self.archive(payload()))
    def test_missing_ios(self):
        p=payload();del p[v.MOD+'.ios.dylib']
        with self.assertRaises(KeyError):v.validate(self.archive(p))
    def test_wrong_ios_cpu(self):
        p=payload();p[v.MOD+'.ios.dylib']=macho(0x1000007)
        with self.assertRaises(ValueError):v.validate(self.archive(p))
    def test_writable_executable_ios(self):
        p=payload();data=bytearray(p[v.MOD+'.ios.dylib']);struct.pack_into('<I',data,32+60,7);p[v.MOD+'.ios.dylib']=data
        with self.assertRaises(ValueError):v.validate(self.archive(p))
    def test_missing_enterprise_markers(self):
        p=payload();p[v.MOD+'.ios.dylib']=p[v.MOD+'.ios.dylib'].replace(b'[GEODE_MODIFY_NAME]',b'no-marker')
        with self.assertRaises(ValueError):v.validate(self.archive(p))
    def test_compression(self):
        with self.assertRaises(ValueError):v.validate(self.archive(payload(),zipfile.ZIP_BZIP2))
    def test_traversal(self):
        p=payload();p['../unsafe']='x'
        with self.assertRaises(ValueError):v.validate(self.archive(p))

if __name__=='__main__':unittest.main()
