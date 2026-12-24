def clamp_above_max(typ, max_limit):
    v = max_limit + 1.0
    if typ == 'BOOL':
        v = min(v, 1.0)
    elif typ == '16-bit':
        v = min(v, 65535.0)
    elif typ == '32-bit':
        v = min(v, 4294967295.0)
    if v <= max_limit:
        v = max_limit + 1.0
    return v

def test():
    assert clamp_above_max('16-bit', 1000) == 1001
    assert clamp_above_max('16-bit', 65535) == 65535  # clamped
    assert clamp_above_max('BOOL', 1) == 1

if __name__ == '__main__':
    test()
    print('above_max test OK')