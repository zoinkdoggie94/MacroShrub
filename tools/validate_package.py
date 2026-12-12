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

def audit_ios(data):
    require(data[:4]==b'\xcf\xfa\xed\xfe','iOS must be a thin Mach-O 64 dylib')
    require(struct.unpack_from('<I',data,12)[0]==6,'iOS Mach-O is not a dylib')
    count,size=struct.unpack_from('<II',data,16)
    require(count>0 and 32+size<=len(data),'Invalid Mach-O load commands')
    cursor=32
    forbidden={b'_mprotect',b'_vm_protect',b'_mach_vm_protect',b'_vm_write',b'_mach_vm_write',b'_syscall'}
    for _ in range(count):
        require(cursor+8<=32+size,'Truncated Mach-O load command')
        command,length=struct.unpack_from('<II',data,cursor)
        require(length>=8 and cursor+length<=32+size,'Invalid Mach-O load command length')
        if command==0x19:
            require(length>=72,'Truncated segment command')
            protection=struct.unpack_from('<I',data,cursor+60)[0]
            require(protection&6!=6,'Writable executable iOS segment')
        if command==2:
            require(length>=24,'Truncated symbol table command')
            offset,entries,strings,strings_size=struct.unpack_from('<IIII',data,cursor+8)
            require(offset+entries*16<=len(data) and strings+strings_size<=len(data),'Invalid Mach-O symbol table')
            table=data[strings:strings+strings_size]
            for n in range(entries):
                string_index,kind=struct.unpack_from('<IB',data,offset+n*16)
                require(string_index<len(table),'Invalid symbol name offset')
                if kind&0xe==0 and kind&1:
                    name=table[string_index:].split(b'\0',1)[0]
                    require(name not in forbidden,'Direct iOS memory-patching import: '+name.decode(errors='replace'))
        cursor+=length
    require(cursor==32+size,'Unexpected load command padding')
    require(b'[GEODE_MODIFY_NAME]' in data and b'[GEODE_MODIFY_ADDRESS]' in data,'Missing Enterprise static hook markers')
    print('iOS static audit passed: dylib, segment protections, imports, hook markers')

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
        ios=z.read(MOD+'.ios.dylib')
        require(macho_arches(ios)=={0x100000c},'iOS must contain ARM64')
        audit_ios(ios)
        require(macho_arches(z.read(MOD+'.dylib'))=={0x1000007,0x100000c},'macOS must be universal')
    print(f'Validated all platform binaries and ZIP integrity: {path}')

if __name__=='__main__':
    for path in sys.argv[1:]:
        validate(path)
    require(len(sys.argv)>1,'Pass a .geode path')
