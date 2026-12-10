"""Fail closed on missing platforms, wrong binary architecture or nonstandard ZIP."""
import json
import struct
import sys
import zipfile
from pathlib import Path

MOD = 'zoinkdoggie94.macroshrub'

def require(test, message):
    if not test:
        raise ValueError(message)

def macho_arches(data):
    magic = data[:4]
    if magic == b'\xcf\xfa\xed\xfe':
        return {struct.unpack_from('<I', data, 4)[0]}
    if magic in (b'\xca\xfe\xba\xbe', b'\xca\xfe\xba\xbf'):
        count = struct.unpack_from('>I', data, 4)[0]
        stride = 20 if magic[-1] == 0xbe else 32
        require(0 < count <= 8, 'Invalid Mach-O architecture count')
        arches = set()
        for n in range(count):
            at = 8 + n * stride
            cpu = struct.unpack_from('>I', data, at)[0]
            offset, size = struct.unpack_from('>II' if stride == 20 else '>QQ', data, at + 8)
            require(offset + size <= len(data), 'Mach-O slice out of bounds')
            require(cpu in macho_arches(data[offset:offset+size]), 'Mach-O slice architecture mismatch')
            arches.add(cpu)
        return arches
    raise ValueError('Invalid Mach-O magic')

def validate(path):
    with zipfile.ZipFile(path) as z:
        names=z.namelist()
        require(len(names)==len(set(names)), 'Duplicate ZIP entries')
        require(z.testzip() is None, 'CRC integrity failure')
        for i in z.infolist():
            require(i.compress_type in (zipfile.ZIP_STORED,zipfile.ZIP_DEFLATED), 'Unsupported compression')
            require(not i.flag_bits & 1, 'Encrypted ZIP entry')
            require(not i.filename.startswith('/') and '..' not in Path(i.filename).parts, 'Unsafe archive path')
        meta=json.loads(z.read('mod.json'))
        require(meta['id']==MOD, 'Wrong mod ID')
        require(meta['geode']=='6.1.0', 'Wrong SDK version')
        require(meta['gd']==dict.fromkeys(('win','mac','android','ios'),'2.2091'), 'Wrong platform declarations')
        win=z.read(MOD+'.dll')
        require(win[:2]==b'MZ','Invalid Windows binary')
        offset=struct.unpack_from('<I',win,0x3c)[0]
        require(win[offset:offset+4]==b'PE\0\0','Missing PE signature')
        require(struct.unpack_from('<H',win,offset+4)[0]==0x8664,'Windows must be x64')
        for suffix,cls,cpu in [('android32.so',1,40),('android64.so',2,183)]:
            data=z.read(MOD+'.'+suffix)
            require(data[:4]==b'\x7fELF' and data[4]==cls and data[5]==1,'Invalid Android ELF')
            require(struct.unpack_from('<H',data,18)[0]==cpu,'Wrong Android architecture')
        require(macho_arches(z.read(MOD+'.ios.dylib'))=={0x100000c},'iOS must contain ARM64')
        require(macho_arches(z.read(MOD+'.dylib'))=={0x1000007,0x100000c},'macOS must be universal')
    print(f'Validated all platform binaries and ZIP integrity: {path}')

if __name__=='__main__':
    for path in sys.argv[1:]:
        validate(path)
    require(len(sys.argv)>1,'Pass a .geode path')
