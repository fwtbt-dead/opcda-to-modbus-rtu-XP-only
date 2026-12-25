import struct, sys

path = sys.argv[1] if len(sys.argv) > 1 else 'opcda_modbus.exe'
with open(path, 'rb') as f:
    data = f.read()

pe_offset = struct.unpack('<I', data[0x3C:0x40])[0]
opt_magic = struct.unpack('<H', data[pe_offset+24:pe_offset+26])[0]
dd_offset = pe_offset + 24 + (96 if opt_magic == 0x10b else 112)
import_rva = struct.unpack('<I', data[dd_offset+8:dd_offset+12])[0]
import_size = struct.unpack('<I', data[dd_offset+12:dd_offset+16])[0]

num_sections = struct.unpack('<H', data[pe_offset+6:pe_offset+8])[0]
sec_offset = pe_offset + 24 + (224 if opt_magic == 0x10b else 240)
sections = []
for i in range(num_sections):
    s = sec_offset + i * 40
    va = struct.unpack('<I', data[s+12:s+16])[0]
    vs = struct.unpack('<I', data[s+16:s+20])[0]
    rp = struct.unpack('<I', data[s+20:s+24])[0]
    sections.append((va, vs, rp))

def rva_to_off(rva):
    for va, vs, rp in sections:
        if va <= rva < va + vs:
            return rp + (rva - va)
    return None

off = rva_to_off(import_rva)
dlls = []
i = 0
while True:
    ilt = struct.unpack('<I', data[off+i*20:off+i*20+4])[0]
    if ilt == 0:
        break
    name_rva = struct.unpack('<I', data[off+i*20+12:off+i*20+16])[0]
    noff = rva_to_off(name_rva)
    dll = data[noff:].split(b'\x00')[0].decode('ascii', 'replace') if noff else '?'
    dlls.append(dll)
    i += 1
    if i > 1000:
        break

print('Imported DLLs:', dlls)
forbidden = ['libwinpthread', 'libgcc', 'libstdc++']
bad = [d for d in dlls if any(f in d.lower() for f in forbidden)]
if bad:
    print('FAIL: forbidden MinGW runtime imports found:', bad)
    sys.exit(1)
print('OK: no forbidden MinGW runtime imports')