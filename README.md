# opcda-to-modbus-rtu-XP-only

РњРѕСЃС‚ OPC DA в†’ Modbus RTU Slave РґР»СЏ Windows XP SP3.

Р›РѕРєР°Р»СЊРЅС‹Р№ OPC DA РєР»РёРµРЅС‚ (COM STA РІ РѕС‚РґРµР»СЊРЅРѕРј РїРѕС‚РѕРєРµ) С‡РёС‚Р°РµС‚ С‚РµРіРё СЃ OPC-СЃРµСЂРІРµСЂР°
Рё РѕС‚РґР°С‘С‚ РёС… С‡РµСЂРµР· Modbus RTU Slave РЅР° COM-РїРѕСЂС‚Сѓ. РџРѕРґРґРµСЂР¶РёРІР°РµС‚ РєР°СЂС‚Сѓ СЂРµРіРёСЃС‚СЂРѕРІ
РІ CSV СЃ С‚РёРїР°РјРё `BOOL`, `16-bit`, `32-bit`, `FLOAT`, С„Р»Р°РіР°РјРё `readonly`,
`max_limit`, `fault_mode`, `fault_value`.

## РђСЂС…РёС‚РµРєС‚СѓСЂР° Рё РјРѕРґСѓР»Рё

| РњРѕРґСѓР»СЊ | Р¤Р°Р№Р» | РќР°Р·РЅР°С‡РµРЅРёРµ |
|--------|------|------------|
| `RegisterMap` | `src/register_map.cpp`, `include/register_map.h` | РљР°СЂС‚Р° СЂРµРіРёСЃС‚СЂРѕРІ, РІР°Р»РёРґР°С†РёСЏ Р°РґСЂРµСЃРѕРІ/РєРѕР»Р»РёР·РёР№/С‚РёРїРѕРІ, Р°С‚РѕРјР°СЂРЅС‹Р№ СЃРЅР°РїС€РѕС‚ СЂРµРіРёСЃС‚СЂРѕРІ, clamp `above_max` |
| `CsvParser` | `src/csv_parser.cpp`, `include/csv_parser.h` | РРјРїРѕСЂС‚/СЌРєСЃРїРѕСЂС‚ РєР°СЂС‚С‹ РІ CSV (`;`-СЂР°Р·РґРµР»РёС‚РµР»СЊ) |
| `ModbusSlave` | `src/modbus_slave.cpp`, `include/modbus_slave.h` | Modbus RTU Slave РЅР° COM-РїРѕСЂС‚Сѓ: FC03/FC04 (С‡С‚РµРЅРёРµ), FC06 (Р·Р°РїРёСЃСЊ РѕРґРЅРѕРіРѕ СЂРµРіРёСЃС‚СЂР°), CRC-16, exception-РѕС‚РІРµС‚С‹, СЃС‡С‘С‚С‡РёРєРё CRC/С‚Р°Р№РјР°СѓС‚РѕРІ/Р°РІР°СЂРёР№/Р·Р°РїРёСЃРµР№ |
| `OpcClient` | `src/opc_client.cpp`, `include/opc_client.h` | Р›РѕРєР°Р»СЊРЅС‹Р№ OPC DA РєР»РёРµРЅС‚: COM STA РІ РѕС‚РґРµР»СЊРЅРѕРј РїРѕС‚РѕРєРµ, ProgID, browse, РїРѕРґРїРёСЃРєР° СЃ РєРѕРЅС‚СЂРѕР»РµРј Quality, РїРѕС‚РѕРєРѕР±РµР·РѕРїР°СЃРЅС‹Р№ Р±СѓС„РµСЂ (`CRITICAL_SECTION`) |
| `Config` | `src/config.cpp`, `include/config.h` | Р—Р°РіСЂСѓР·РєР°/СЃРѕС…СЂР°РЅРµРЅРёРµ INI-РєРѕРЅС„РёРіР°, РІР°Р»РёРґР°С†РёСЏ РїР°СЂР°РјРµС‚СЂРѕРІ |
| `Service` | `src/service.cpp`, `include/service.h` | Windows Service (SCM): СѓСЃС‚Р°РЅРѕРІРєР°/Р·Р°РїСѓСЃРє/РѕСЃС‚Р°РЅРѕРІРєР°/СѓРґР°Р»РµРЅРёРµ |
| GUI | `src/gui.cpp`, `src/main.cpp` | Win32 GUI: РЅР°СЃС‚СЂРѕР№РєР° OPC/COM/Parity/Slave ID, С‚Р°Р±Р»РёС†Р° С‚РµРіРѕРІ (РґРѕР±Р°РІРёС‚СЊ/СѓРґР°Р»РёС‚СЊ/Р·Р°РіСЂСѓР·РёС‚СЊ CSV), РїСЂРѕРІРµСЂРєР° РїРѕРґРєР»СЋС‡РµРЅРёСЏ, СѓСЃС‚Р°РЅРѕРІРєР°/Р·Р°РїСѓСЃРє/РѕСЃС‚Р°РЅРѕРІРєР°/СЃС‚Р°С‚СѓСЃ/СѓРґР°Р»РµРЅРёРµ СЃР»СѓР¶Р±С‹, Р»РѕРі |

## РўСЂРµР±РѕРІР°РЅРёСЏ

### Р¦РµР»РµРІР°СЏ РїР»Р°С‚С„РѕСЂРјР°
- **РћРЎ:** Windows XP SP3 (x86)
- **PE subsystem:** 5.00 (GUI)
- **РљРѕРјРїРёР»СЏС‚РѕСЂ:** MinGW-w64 i686 (msvcrt runtime)
- **РЎС‚Р°РЅРґР°СЂС‚:** C++98, Win32 API

### РћРєСЂСѓР¶РµРЅРёРµ РґР»СЏ Р»РѕРєР°Р»СЊРЅРѕР№ СЃР±РѕСЂРєРё
- MinGW-w64 i686 (msvcrt, РЅРµ UCRT)
- `mingw32-make` (GNU Make)
- Python 3.x (РґР»СЏ `scripts/check_xp_compat.py` Рё РѕС„Р»Р°Р№РЅ-С‚РµСЃС‚РѕРІ)

## Р‘С‹СЃС‚СЂС‹Р№ СЃС‚Р°СЂС‚

### РЎРєР°С‡Р°С‚СЊ РіРѕС‚РѕРІС‹Р№ Р±РёРЅР°СЂРЅРёРє
1. РЎРєР°С‡Р°Р№С‚Рµ `opcda_modbus.exe` РёР· [GitHub Releases](https://github.com/fwtbt-dead/opcda-to-modbus-rtu-XP-only/releases/tag/v0.1.0)
   РёР»Рё РёР· Р°СЂС‚РµС„Р°РєС‚Р° CI (`opcda-modbus-xp`).
2. РџРѕРјРµСЃС‚РёС‚Рµ РІ С‡РёСЃС‚СѓСЋ РїР°РїРєСѓ. Р‘РёРЅР°СЂРЅРёРє **Р°РІС‚РѕРЅРѕРјРЅС‹Р№** вЂ” РЅРµ С‚СЂРµР±СѓРµС‚ СЃС‚РѕСЂРѕРЅРЅРёС… DLL.
3. Р—Р°РїСѓСЃС‚РёС‚Рµ `opcda_modbus.exe`.

### Р РµР¶РёРј GUI Рё РїР°СЂР°РјРµС‚СЂС‹ Р·Р°РїСѓСЃРєР°

Р‘РµР· РєРѕРјР°РЅРґ Р·Р°РїСѓСЃРєР°РµС‚СЃСЏ GUI. РџСЂРё РїРµСЂРІРѕРј Р·Р°РїСѓСЃРєРµ РѕРЅ Р°РІС‚РѕРјР°С‚РёС‡РµСЃРєРё СЃРѕР·РґР°С‘С‚
`opcda_modbus.ini` СЂСЏРґРѕРј СЃ `.exe`, РµСЃР»Рё С„Р°Р№Р»Р° РЅРµС‚, Рё Р·Р°РіСЂСѓР¶Р°РµС‚ РЅР°СЃС‚СЂРѕР№РєРё/РєР°СЂС‚Сѓ С‚РµРіРѕРІ.

Р’РѕР·РјРѕР¶РЅРѕСЃС‚Рё GUI:
- OPC DA ProgID (РїРѕР»Рµ + В«List serversВ» РёР· РёР·РІРµСЃС‚РЅС‹С… ProgID СЂРµРµСЃС‚СЂР°), COM-РїРѕСЂС‚
  (СЃРїРёСЃРѕРє РёР· `HARDWARE\DEVICEMAP\SERIALCOMM`), baud/data/stop/parity, Slave ID,
  РёРЅС‚РµСЂРІР°Р» РѕРїСЂРѕСЃР°.
- **Test connection**: РїСЂРѕРІРµСЂСЏРµС‚, С‡С‚Рѕ OPC ProgID СЂРµРіРёСЃС‚СЂРёСЂСѓРµС‚СЃСЏ Рё СЃРѕР·РґР°С‘С‚СЃСЏ COM-РѕР±СЉРµРєС‚,
  Рё С‡С‚Рѕ COM-РїРѕСЂС‚ РѕС‚РєСЂС‹РІР°РµС‚СЃСЏ СЃ Р·Р°РґР°РЅРЅС‹РјРё РЅР°СЃС‚СЂРѕР№РєР°РјРё (`SetCommState`). Р РµР·СѓР»СЊС‚Р°С‚
  РїРёС€РµС‚СЃСЏ РІ Р»РѕРі Рё СЃС‚Р°С‚СѓСЃРЅСѓСЋ СЃС‚СЂРѕРєСѓ.
- **РўРµРіРё**: РґРѕР±Р°РІР»РµРЅРёРµ (Address, Type, OPC Item, Max, Fault value, Fault mode, RO/Enabled),
  СѓРґР°Р»РµРЅРёРµ РІС‹Р±СЂР°РЅРЅС‹С…, `Load CSV`, `Save config`.
- **РЎР»СѓР¶Р±Р°**: `Install service`, `Start service`, `Stop service`, `Status`,
  `Uninstall service`. Р РµР·СѓР»СЊС‚Р°С‚С‹ РїРёС€СѓС‚СЃСЏ РІ Р»РѕРі; РїСЂРё РЅРµРѕР±С…РѕРґРёРјРѕСЃС‚Рё РїРѕРєР°Р·С‹РІР°РµС‚СЃСЏ РґРёР°Р»РѕРі.

Р›РѕРі: `<РїР°РїРєР° exe>\opcda_modbus.log` (РёР»Рё РїСѓС‚СЊ РёР· `log_file`), СЃ РјРµС‚РєР°РјРё РІСЂРµРјРµРЅРё;
СЃРѕР·РґР°С‘С‚СЃСЏ Р°РІС‚РѕРјР°С‚РёС‡РµСЃРєРё.

РљРѕРјР°РЅРґРЅР°СЏ СЃС‚СЂРѕРєР° (СЃР»СѓР¶Р±Р°/СЃРєСЂРёРїС‚С‹):
```bat
opcda_modbus.exe --install-service
opcda_modbus.exe --start-service
opcda_modbus.exe --stop-service
opcda_modbus.exe --status-service
opcda_modbus.exe --uninstall-service
opcda_modbus.exe --config C:\path\config.ini --install-service
opcda_modbus.exe --status-service --no-dialog
```

`--status-service` РїРёС€РµС‚ СЂРµР·СѓР»СЊС‚Р°С‚ РІ Р»РѕРі Рё, РµСЃР»Рё Р·Р°РїСѓСЃРє Р±РµР· РєРѕРЅСЃРѕР»Рё, РїРѕРєР°Р·С‹РІР°РµС‚
РґРёР°Р»РѕРі. РљРѕРґ РІРѕР·РІСЂР°С‚Р°: `0` вЂ” РєРѕРјР°РЅРґР° РІС‹РїРѕР»РЅРµРЅР°/СЃР»СѓР¶Р±Р° СѓСЃС‚Р°РЅРѕРІР»РµРЅР°, `1` вЂ” РѕС€РёР±РєР°
(РЅР°РїСЂРёРјРµСЂ, СЃР»СѓР¶Р±Р° РЅРµ СѓСЃС‚Р°РЅРѕРІР»РµРЅР°). `--no-dialog` С‚РѕР»СЊРєРѕ РґР»СЏ СЃРєСЂРёРїС‚РѕРІ (Р±РµР· РґРёР°Р»РѕРіРѕРІ).

### Р¤РѕСЂРјР°С‚ РєРѕРЅС„РёРіР° (INI)

Р¤Р°Р№Р» `opcda_modbus.ini` СЂСЏРґРѕРј СЃ `.exe` (РёР»Рё СЏРІРЅС‹Р№ РїСѓС‚СЊ С‡РµСЂРµР· `--config <РїСѓС‚СЊ>`):

```ini
[general]
opc_prog_id=MyServer.ProgID
com_port=COM1
baud_rate=9600
data_bits=8
stop_bits=1
parity=N
slave_id=1
poll_interval_ms=1000
log_file=opcda_modbus.log

[tag]
value=0;BOOL;0;1;above_max;2;Channel1.Tag1;Digital input;1
```

- `slave_id`: 1вЂ“247
- `parity`: `N` (none), `E` (even), `O` (odd)
- `type`: `BOOL`, `16-bit`, `32-bit`, `FLOAT`
- `fault_mode`: `above_max` РёР»Рё `hold_last`

## Р›РѕРєР°Р»СЊРЅР°СЏ СЃР±РѕСЂРєР°

```bash
mingw32-make
```

РР»Рё С‡РµСЂРµР· `build.bat`:
```bat
build.bat
```

### РџСЂРѕРІРµСЂРєР° PE subsystem (Windows XP SP3)
```bash
python scripts/check_xp_compat.py opcda_modbus.exe
```

### РџСЂРѕРІРµСЂРєР° РёРјРїРѕСЂС‚РѕРІ
```bash
python scripts/check_imports.py opcda_modbus.exe
```

### РћС„Р»Р°Р№РЅ-С‚РµСЃС‚С‹
```bash
python tests/test_csv.py
python tests/test_above_max.py
python tests/test_frames.py
python tests/test_config.py
```

## РЈСЃС‚Р°РЅРѕРІРєР° Рё СѓРїСЂР°РІР»РµРЅРёРµ СЃР»СѓР¶Р±РѕР№ Windows

### РЈСЃС‚Р°РЅРѕРІРєР° (С‚СЂРµР±СѓСЋС‚СЃСЏ РїСЂР°РІР° РђРґРјРёРЅРёСЃС‚СЂР°С‚РѕСЂР°)
```bat
opcda_modbus.exe --install-service
```

### Р—Р°РїСѓСЃРє
```bat
opcda_modbus.exe --start-service
```
РР»Рё С‡РµСЂРµР· `services.msc` / `net start OpcdaModbusService`.

### РћСЃС‚Р°РЅРѕРІРєР°
```bat
opcda_modbus.exe --stop-service
```

### РЈРґР°Р»РµРЅРёРµ
```bat
opcda_modbus.exe --uninstall-service
```

### РЎС‚Р°С‚СѓСЃ
```bat
opcda_modbus.exe --status-service
```
Р’С‹РІРѕРґРёС‚ СЃРѕСЃС‚РѕСЏРЅРёРµ РІ РєРѕРЅСЃРѕР»СЊ/РґРёР°Р»РѕРі Рё РїРёС€РµС‚ Р·Р°РїРёСЃСЊ РІ `opcda_modbus.log` СЂСЏРґРѕРј СЃ `.exe`.
РљРѕРґ РІРѕР·РІСЂР°С‚Р° `0`, РµСЃР»Рё СЃР»СѓР¶Р±Р° СѓСЃС‚Р°РЅРѕРІР»РµРЅР° (РІРєР»СЋС‡Р°СЏ STOPPED), Рё `1`, РµСЃР»Рё РЅРµ СѓСЃС‚Р°РЅРѕРІР»РµРЅР°.

### РЇРІРЅС‹Р№ РїСѓС‚СЊ Рє РєРѕРЅС„РёРіСѓ
```bat
opcda_modbus.exe --install-service
```
РЎР»СѓР¶Р±Р° Р°РІС‚РѕРјР°С‚РёС‡РµСЃРєРё РёСЃРїРѕР»СЊР·СѓРµС‚ `opcda_modbus.ini` СЂСЏРґРѕРј СЃ `.exe`.
Р”Р»СЏ СЏРІРЅРѕРіРѕ РїСѓС‚Рё:
```bat
opcda_modbus.exe --config C:\path\to\config.ini --install-service
```

### РџРѕРІРµРґРµРЅРёРµ РїСЂРё РїРµСЂРµР·Р°РіСЂСѓР·РєРµ
РЎР»СѓР¶Р±Р° Р·Р°СЂРµРіРёСЃС‚СЂРёСЂРѕРІР°РЅР° СЃ `SERVICE_AUTO_START` вЂ” Р·Р°РїСѓСЃРєР°РµС‚СЃСЏ Р°РІС‚РѕРјР°С‚РёС‡РµСЃРєРё РїСЂРё Р·Р°РіСЂСѓР·РєРµ Windows XP.

### Р”РёР°РіРЅРѕСЃС‚РёРєР° Р·Р°РІРёСЃС€РёС… РїСЂРѕС†РµСЃСЃРѕРІ
Р•СЃР»Рё РїСЂРѕС†РµСЃСЃ `opcda_modbus.exe` Р·Р°РІРёСЃ РІ РґРёСЃРїРµС‚С‡РµСЂРµ Р·Р°РґР°С‡:
1. Р—Р°РІРµСЂС€РёС‚Рµ РїСЂРѕС†РµСЃСЃ С‡РµСЂРµР· РґРёСЃРїРµС‚С‡РµСЂ Р·Р°РґР°С‡ (End Process)
2. РџСЂРѕРІРµСЂСЊС‚Рµ, С‡С‚Рѕ СЃР»СѓР¶Р±Р° РѕСЃС‚Р°РЅРѕРІР»РµРЅР°: `opcda_modbus.exe --status-service`
3. РџСЂРё РЅРµРѕР±С…РѕРґРёРјРѕСЃС‚Рё РїРµСЂРµСѓСЃС‚Р°РЅРѕРІРёС‚Рµ: `--uninstall-service` Р·Р°С‚РµРј `--install-service`

## CI/CD

Workflow: `.github/workflows/build.yml`
- Runner: `windows-latest` СЃ MSYS2 MinGW-w64 i686
- Р­С‚Р°РїС‹: checkout в†’ setup-python в†’ setup-msys2 в†’ verify compiler в†’ `make` в†’ patch PE subsystem в†’ check XP compat в†’ check imports в†’ offline tests в†’ upload artifact
- РђСЂС‚РµС„Р°РєС‚: `opcda-modbus-xp` (opcda_modbus.exe)
- РўСЂРёРіРіРµСЂС‹: push РІ `main`, pull request РІ `main`

## Troubleshooting / FAQ

**Q: Р‘РёРЅР°СЂРЅРёРє С‚СЂРµР±СѓРµС‚ `libwinpthread-1.dll`?**
A: РЎР±РѕСЂРєР° РёСЃРїРѕР»СЊР·СѓРµС‚ `-static`. РџСЂРѕРІРµСЂСЊС‚Рµ, С‡С‚Рѕ С„Р»Р°Рі РїСЂРёСЃСѓС‚СЃС‚РІСѓРµС‚ РІ `Makefile`/`build.bat`.

**Q: `check_xp_compat.py` РїРѕРєР°Р·С‹РІР°РµС‚ Subsystem version != 5.0?**
A: Р—Р°РїСѓСЃС‚РёС‚Рµ `python scripts/patch_pe_subsystem.py opcda_modbus.exe`.

**Q: РЎР»СѓР¶Р±Р° РЅРµ Р·Р°РїСѓСЃРєР°РµС‚СЃСЏ (РѕС€РёР±РєР° 1053)?**
A: РЈР±РµРґРёС‚РµСЃСЊ, С‡С‚Рѕ РєРѕРЅС„РёРі-С„Р°Р№Р» СЃСѓС‰РµСЃС‚РІСѓРµС‚ СЂСЏРґРѕРј СЃ `.exe`. РџСЂРѕРІРµСЂСЊС‚Рµ РїСѓС‚СЊ РІ `ImagePath` СЃР»СѓР¶Р±С‹.

**Q: РћС€РёР±РєР° РєРѕРјРїРёР»СЏС†РёРё C++98?**
A: РЈР±РµРґРёС‚РµСЃСЊ, С‡С‚Рѕ РёСЃРїРѕР»СЊР·СѓРµС‚СЃСЏ `-std=c++98`. РљРѕРґ РЅРµ РёСЃРїРѕР»СЊР·СѓРµС‚ C++11-С„РёС‡Рё.

## Р›РёС†РµРЅР·РёСЏ

MIT License (СЃРј. `LICENSE`). РЎС‚РѕСЂРѕРЅРЅРёРµ Р·Р°РІРёСЃРёРјРѕСЃС‚Рё РЅРµ РІРєР»СЋС‡РµРЅС‹ РІ СЂРµРїРѕР·РёС‚РѕСЂРёР№.