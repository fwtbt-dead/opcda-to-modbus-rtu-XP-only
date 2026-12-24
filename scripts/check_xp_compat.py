#!/usr/bin/env python3
import sys
import struct

def check_pe(path):
    with open(path, 'rb') as f:
        data = f.read()
    if data[:2] != b'MZ':
        print('Not a PE (no MZ)')
        return 1
    pe_offset = struct.unpack('<I', data[0x3C:0x40])[0]
    if data[pe_offset:pe_offset+4] != b'PE\x00\x00':
        print('Not a PE')
        return 1
    # COFF header
    machine = struct.unpack('<H', data[pe_offset+4:pe_offset+6])[0]
    # Optional header
    opt_magic = struct.unpack('<H', data[pe_offset+24:pe_offset+26])[0]
    # subsystem at offset 68 in optional header (for PE32) / 68? PE32+ subsystem at 68 too? Actually subsystem at 68 for PE32, 68 for PE32+? yes offset 68.
    subsystem = struct.unpack('<H', data[pe_offset+24+68:pe_offset+24+70])[0]
    print(f'Machine: 0x{machine:04x} (0x014c = i386)')
    print(f'Optional magic: 0x{opt_magic:04x}')
    print(f'Subsystem: {subsystem} (2=GUI, 3=Console)')
    # Check subsystem version (Major/Minor) at optional header offset 40/42
    major = struct.unpack('<H', data[pe_offset+24+40:pe_offset+24+42])[0]
    minor = struct.unpack('<H', data[pe_offset+24+42:pe_offset+24+44])[0]
    print(f'Subsystem version: {major}.{minor}')
    ok = True
    if machine != 0x014c:
        print('WARN: not i386')
        ok = False
    if subsystem not in (2,3):
        print('WARN: unusual subsystem')
    if (major, minor) != (5,0) and (major, minor) != (5,1):
        print('WARN: subsystem version not XP (expected 5.0/5.1)')
        ok = False
    # Imports (basic): parse data directory import table
    # For PE32, data dir starts at opt+96, import dir is index 1 (8 bytes each)
    if opt_magic == 0x10b:
        dd_offset = pe_offset + 24 + 96
    else:
        dd_offset = pe_offset + 24 + 112
    import_rva = struct.unpack('<I', data[dd_offset+8:dd_offset+12])[0]
    import_size = struct.unpack('<I', data[dd_offset+12:dd_offset+16])[0]
    print(f'Import table RVA: 0x{import_rva:08x}, size: {import_size}')
    # Resolve section
    num_sections = struct.unpack('<H', data[pe_offset+6:pe_offset+8])[0]
    sec_offset = pe_offset + 24 + (224 if opt_magic==0x10b else 240)
    sections = []
    for i in range(num_sections):
        s = sec_offset + i*40
        name = data[s:s+8].split(b'\x00')[0].decode('ascii','replace')
        va = struct.unpack('<I', data[s+12:s+16])[0]
        vs = struct.unpack('<I', data[s+16:s+20])[0]
        rp = struct.unpack('<I', data[s+20:s+24])[0]
        sections.append((name,va,vs,rp))
    def rva_to_off(rva):
        for name,va,vs,rp in sections:
            if va <= rva < va+vs:
                return rp + (rva-va)
        return None
    off = rva_to_off(import_rva)
    dlls = []
    if off is not None:
        i = 0
        while True:
            ilt = struct.unpack('<I', data[off+i*20:off+i*20+4])[0]
            if ilt == 0:
                break
            name_rva = struct.unpack('<I', data[off+i*20+12:off+i*20+16])[0]
            noff = rva_to_off(name_rva)
            dll = data[noff:].split(b'\x00')[0].decode('ascii','replace') if noff else '?'
            dlls.append(dll)
            i += 1
            if i > 1000: break
    print('Imported DLLs:')
    for d in dlls:
        print('  -', d)
    # Forbidden modern imports
    forbidden = ['api-ms-win-', 'ucrtbase', 'vcruntime', 'msvcp140', 'vcomp']
    bad = [d for d in dlls if any(f in d.lower() for f in forbidden)]
    if bad:
        print('FAIL: modern imports found:', bad)
        ok = False
    print('RESULT:', 'OK' if ok else 'FAIL')
    return 0 if ok else 2

if __name__ == '__main__':
    if len(sys.argv) < 2:
        print('Usage: check_xp_compat.py <pe-file>')
        sys.exit(1)
    sys.exit(check_pe(sys.argv[1]))