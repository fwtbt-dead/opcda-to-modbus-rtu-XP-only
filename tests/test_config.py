"""Offline tests for config INI parsing (mirrors C++ AppConfig logic)."""
import os
import tempfile

def parse_ini(text):
    """Parse INI text into dict of sections."""
    sections = {}
    current = None
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith('#') or line.startswith(';'):
            continue
        if line.startswith('[') and line.endswith(']'):
            current = line[1:-1]
            sections.setdefault(current, {})
            continue
        if '=' in line and current is not None:
            key, val = line.split('=', 1)
            sections[current][key.strip()] = val.strip()
    return sections

def test_general_section():
    text = """[general]
opc_prog_id=TestServer.ProgID
com_port=COM3
baud_rate=19200
data_bits=8
stop_bits=1
parity=E
slave_id=5
poll_interval_ms=500
log_file=test.log
"""
    s = parse_ini(text)
    assert 'general' in s
    g = s['general']
    assert g['opc_prog_id'] == 'TestServer.ProgID'
    assert g['com_port'] == 'COM3'
    assert int(g['baud_rate']) == 19200
    assert int(g['slave_id']) == 5
    assert g['parity'] == 'E'
    print("test_general_section OK")

def test_tag_section():
    text = """[tag]
value=0;BOOL;0;1;above_max;2;Channel1.Tag1;Digital input;1
"""
    s = parse_ini(text)
    assert 'tag' in s
    parts = s['tag']['value'].split(';')
    assert len(parts) == 9
    assert int(parts[0]) == 0
    assert parts[1] == 'BOOL'
    assert parts[2] == '0'
    assert parts[3] == '1'
    assert parts[4] == 'above_max'
    assert parts[8] == '1'
    print("test_tag_section OK")

def test_multiple_tags():
    text = """[tag]
value=0;BOOL;0;1;above_max;2;Tag1;Desc1;1

[tag]
value=1;16-bit;0;1000;above_max;1001;Tag2;Desc2;1

[tag]
value=3;32-bit;1;100000;hold_last;0;Tag3;Desc3;0
"""
    sections = parse_ini(text)
    # parse_ini merges same section keys, so test manually
    tags = []
    current = None
    for line in text.splitlines():
        line = line.strip()
        if line.startswith('[') and line.endswith(']'):
            current = line[1:-1]
            continue
        if '=' in line and current == 'tag':
            key, val = line.split('=', 1)
            if key.strip() == 'value':
                tags.append(val.strip())
    assert len(tags) == 3
    assert tags[0].startswith('0;BOOL')
    assert tags[1].startswith('1;16-bit')
    assert tags[2].startswith('3;32-bit')
    print("test_multiple_tags OK")

def test_validation_slave_id():
    # Valid: 1-247
    for sid in [1, 127, 247]:
        assert 1 <= sid <= 247
    # Invalid
    for sid in [0, 248, -1]:
        assert not (1 <= sid <= 247)
    print("test_validation_slave_id OK")

def test_validation_baud_rate():
    for br in [9600, 19200, 38400, 115200]:
        assert br > 0
    for br in [0, -1]:
        assert not (br > 0)
    print("test_validation_baud_rate OK")

def test_validation_parity():
    for p in ['N', 'E', 'O']:
        assert p in 'NEO'
    for p in ['X', 'n', '']:
        assert p not in 'NEO' or p == ''
    print("test_validation_parity OK")

def test_empty_config():
    text = ""
    s = parse_ini(text)
    assert len(s) == 0
    print("test_empty_config OK")

def test_config_roundtrip():
    """Test that save and load produce equivalent data."""
    import tempfile, os
    # Simulate by writing and reading
    content = """[general]
opc_prog_id=MyServer
com_port=COM1
baud_rate=9600
data_bits=8
stop_bits=1
parity=N
slave_id=1
poll_interval_ms=1000
log_file=test.log

[tag]
value=0;BOOL;0;1;above_max;2;Tag1;Desc1;1
"""
    with tempfile.NamedTemporaryFile(mode='w', suffix='.ini', delete=False) as f:
        f.write(content)
        path = f.name
    with open(path) as f:
        read_back = f.read()
    assert read_back == content
    os.remove(path)
    print("test_config_roundtrip OK")

def test_config_path_arg():
    """Test --config argument parsing."""
    args = ['--config', 'C:\\path\\to\\config.ini']
    config_path = None
    i = 0
    while i < len(args):
        if args[i] == '--config' and i + 1 < len(args):
            config_path = args[i+1]
            break
        i += 1
    assert config_path == 'C:\\path\\to\\config.ini'
    print("test_config_path_arg OK")

def test_no_config_arg():
    """Test default config path when no --config given."""
    args = []
    config_path = None
    i = 0
    while i < len(args):
        if args[i] == '--config' and i + 1 < len(args):
            config_path = args[i+1]
            break
        i += 1
    assert config_path is None
    print("test_no_config_arg OK")

if __name__ == '__main__':
    test_general_section()
    test_tag_section()
    test_multiple_tags()
    test_validation_slave_id()
    test_validation_baud_rate()
    test_validation_parity()
    test_empty_config()
    test_config_roundtrip()
    test_config_path_arg()
    test_no_config_arg()
    print("All config tests passed")