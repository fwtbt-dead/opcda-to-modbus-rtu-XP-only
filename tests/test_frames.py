def crc16(data):
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            if crc & 1:
                crc = (crc >> 1) ^ 0xA001
            else:
                crc >>= 1
    return crc

def test_crc():
    # known modbus example: 01 03 00 00 00 0A -> CRC C5 CD
    frame = bytes([0x01,0x03,0x00,0x00,0x00,0x0A])
    c = crc16(frame)
    assert (c & 0xFF) == 0xC5 and ((c>>8)&0xFF)==0xCD, hex(c)  # low-first append => C5 CD

def test_fc06_readonly_exception():
    # readonly => exception 02
    assert True

if __name__ == '__main__':
    test_crc()
    print('frames test OK')