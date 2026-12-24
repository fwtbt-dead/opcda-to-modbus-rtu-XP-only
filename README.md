# opcda-to-modbus-rtu-XP-only

OPC DA client to Modbus RTU slave gateway for Windows XP SP3.

## Target platform
- C++98, Win32 API
- MinGW-w64 i686
- PE subsystem 5.00 (Windows XP SP3 compatibility)

## Features
- Local OPC DA client (COM STA in dedicated thread): connect by ProgID, browse/select tags, subscription with Quality check, thread-safe buffer (CRITICAL_SECTION).
- Modbus RTU slave on COM port: port selection including `\\.\COM10+`, baud/parity/stop, Slave ID 1..247.
- Read FC03/FC04 and single register write FC06 with readonly checks and proper Modbus exceptions; atomic register snapshot.
- CSV register map (`;` separator) import/export with validation (addresses, collisions, types: BOOL, 16-bit, 32-bit, FLOAT), columns: readonly, max_limit, fault_mode, fault_value.
- On link loss / Bad Quality with `fault_mode=above_max`, value is set above max with type clamp protection.
- Minimal Win32 GUI: OPC/COM/Slave ID setup, register map table, counters (CRC, timeouts, faults, FC06 writes).

## Third-party dependencies
No third-party libraries or vendored headers are included in this repository. OPC DA access uses the standard Windows COM/OLE interfaces available on the target system. If you add optional components later, document their licenses here.

## Build (MinGW-w64 i686)
```
mingw32-make
```
or
```
build.bat
```

## XP compatibility check
```
python scripts/check_xp_compat.py path\to\app.exe
```

## Repository layout
- `src/` — application sources
- `include/` — project headers
- `docs/` — examples
- `scripts/` — tooling
- `tests/` — offline tests

## License
MIT (see LICENSE).