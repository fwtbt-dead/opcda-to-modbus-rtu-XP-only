import csv, io, os, subprocess, sys

def parse_csv(text):
    r = csv.reader(io.StringIO(text), delimiter=';')
    return list(r)

def run_importer(path):
    exe = os.path.join('tests', 'test_csv_import.exe')
    p = subprocess.run([exe, path], capture_output=True, text=True)
    return p.returncode, p.stdout.strip()

def test_example():
    with open('docs/register-map.example.csv') as f:
        rows = parse_csv(f.read())
    assert rows[0][0] == 'address'
    assert len(rows) > 1
    # The example includes a 64-bit row (span 4); it must import cleanly.
    rc, out = run_importer('docs/register-map.example.csv')
    assert rc == 0, out
    assert out.startswith('OK 8'), out

def test_64bit_import_ok():
    # 64-bit (DOUBLE) row: span 4, valid start 100 -> must import.
    csv_text = ("address;type;readonly;max_limit;fault_mode;fault_value;opc_item;description;enabled;span;address_range;area\r\n"
               "100;64-bit;0;1.7976931348623157e+308;above_max;0;Db.Tag;Double;1;4;100-103;Coil\r\n")
    path = 'test_csv_64bit_ok.csv'
    with open(path, 'w', newline='') as f:
        f.write(csv_text)
    rc, out = run_importer(path)
    assert rc == 0, out
    assert out.startswith('OK 1'), out
    os.remove(path)

def test_64bit_bounds_reject():
    # 64-bit starting at 65533 needs 65533..65536 -> out of range, must reject.
    csv_text = ("address;type;readonly;max_limit;fault_mode;fault_value;opc_item;description;enabled;span;address_range;area\r\n"
               "65533;64-bit;0;1;hold_last;0;Bad.Tag;Bad;1;4;65533-65536;HR\r\n")
    path = 'test_csv_64bit_bad.csv'
    with open(path, 'w', newline='') as f:
        f.write(csv_text)
    rc, out = run_importer(path)
    assert rc != 0, out
    os.remove(path)

def test_bool_area_coil_no_collision():
    # Holding 0 and Coil 0 must not collide on import/validation.
    csv_text = ("address;type;readonly;max_limit;fault_mode;fault_value;opc_item;description;enabled;span;address_range;area\r\n"
               "0;16-bit;0;100;hold_last;0;HR.Zero;HR;1;1;0;HR\r\n"
               "0;16-bit;0;100;hold_last;0;Coil.Zero;Coil;1;1;0;Coil\r\n")
    path = 'test_csv_areas_ok.csv'
    with open(path, 'w', newline='') as f:
        f.write(csv_text)
    rc, out = run_importer(path)
    assert rc == 0, out
    assert out.startswith('OK 2'), out
    os.remove(path)

if __name__ == '__main__':
    test_example()
    test_64bit_import_ok()
    test_64bit_bounds_reject()
    test_bool_area_coil_no_collision()
    print('CSV test OK')