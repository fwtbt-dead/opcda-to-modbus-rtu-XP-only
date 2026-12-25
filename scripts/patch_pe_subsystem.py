import struct, sys
path = sys.argv[1] if len(sys.argv) > 1 else 'opcda_modbus.exe'
with open(path, 'rb') as f:
    data = bytearray(f.read())
pe_offset = struct.unpack('<I', data[0x3C:0x40])[0]
maj_off = pe_offset + 24 + 40
min_off = pe_offset + 24 + 42
data[maj_off:maj_off+2] = struct.pack('<H', 5)
data[min_off:min_off+2] = struct.pack('<H', 0)
with open(path, 'wb') as f:
    f.write(data)
print('PE subsystem version patched to 5.0')