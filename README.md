# opcda-to-modbus-rtu-XP-only

Мост OPC DA → Modbus RTU Slave для Windows XP SP3.

Локальный OPC DA клиент (COM STA в отдельном потоке) читает теги с OPC-сервера
и отдаёт их через Modbus RTU Slave на COM-порту. Поддерживает карту регистров
в CSV с типами `BOOL`, `16-bit`, `32-bit`, `FLOAT`, флагами `readonly`,
`max_limit`, `fault_mode`, `fault_value`.

## Архитектура и модули

| Модуль | Файл | Назначение |
|--------|------|------------|
| `RegisterMap` | `src/register_map.cpp`, `include/register_map.h` | Карта регистров, валидация адресов/коллизий/типов, атомарный снапшот регистров, clamp `above_max` |
| `CsvParser` | `src/csv_parser.cpp`, `include/csv_parser.h` | Импорт/экспорт карты в CSV (`;`-разделитель) |
| `ModbusSlave` | `src/modbus_slave.cpp`, `include/modbus_slave.h` | Modbus RTU Slave на COM-порту: FC03/FC04 (чтение), FC06 (запись одного регистра), CRC-16, exception-ответы, счётчики CRC/таймаутов/аварий/записей |
| `OpcClient` | `src/opc_client.cpp`, `include/opc_client.h` | Локальный OPC DA клиент: COM STA в отдельном потоке, ProgID, browse, подписка с контролем Quality, потокобезопасный буфер (`CRITICAL_SECTION`) |
| GUI | `src/gui.cpp`, `src/main.cpp` | Минимальный Win32 GUI: настройка OPC/COM/Slave ID, таблица карты, счётчики |

### Как работает мост

1. **OPC DA клиент** подключается к ProgID, подписывается на теги, проверяет Quality.
   При `Bad Quality` / потере связи применяется `fault_mode` (например, `above_max` —
   значение выше максимума с защитой от переполнения типа).
2. Значения записываются в потокобезопасный буфер (`CRITICAL_SECTION`).
3. **RegisterMap** хранит карту регистров и атомарный снапшот (массив `uint16_t[65536]`).
   Типы `32-bit` и `FLOAT` занимают 2 последовательных регистра.
4. **Modbus RTU Slave** читает из снапшота (FC03/FC04), записывает один регистр (FC06)
   с проверкой `readonly` и корректными exception-ответами.

### Формат карты регистров (CSV, `;`-разделитель)

```
address;type;readonly;max_limit;fault_mode;fault_value;opc_item;description
0;BOOL;0;1;above_max;2;Channel1.Tag1;Digital input
1;16-bit;0;1000;above_max;1001;Channel1.Tag2;Analog 16-bit
3;32-bit;0;100000;above_max;100001;Channel1.Tag4;Counter 32-bit
7;FLOAT;0;100.0;above_max;101.0;Channel1.Tag6;Temperature float
```

- `type`: `BOOL`, `16-bit`, `32-bit`, `FLOAT`
- `readonly`: `0`/`1`
- `fault_mode`: `above_max` (значение > max с clamp) или `hold_last`
- `fault_value`: значение при `hold_last` (не используется при `above_max`)
- `32-bit`/`FLOAT` занимают адрес и адрес+1

## Требования

### Целевая платформа
- **ОС:** Windows XP SP3 (x86)
- **PE subsystem:** 5.00 (GUI)
- **Компилятор:** MinGW-w64 i686 (msvcrt runtime)
- **Стандарт:** C++98, Win32 API

### Окружение для локальной сборки
- MinGW-w64 i686 (msvcrt, не UCRT) — например, winlibs.com (msvcrt-версии)
- `mingw32-make` (GNU Make)
- Python 3.x (для `scripts/check_xp_compat.py` и офлайн-тестов)

## Быстрый старт

### Скачать готовый бинарник
1. Скачайте `opcda_modbus.exe` из [GitHub Releases](https://github.com/fwtbt-dead/opcda-to-modbus-rtu-XP-only/releases/tag/v0.1.0)
   или из артефакта CI (`opcda-modbus-xp`).
2. Поместите в чистую папку. Бинарник **автономный** — не требует сторонних DLL
   (`libwinpthread-1.dll`, `libgcc_s_dw2-1.dll`, `libstdc++-6.dll` не нужны).
3. Запустите `opcda_modbus.exe`.

### Параметры запуска
GUI-приложение (без командной строки). Настройка OPC/COM/Slave ID и карты регистров
выполняется через интерфейс.

## Локальная сборка

```bash
# В каталоге репозитория:
mingw32-make
```

Или через `build.bat`:
```bat
build.bat
```

### Проверка PE subsystem (Windows XP SP3)
```bash
python scripts/check_xp_compat.py opcda_modbus.exe
```
Ожидаемый результат: `RESULT: OK`, Subsystem version: 5.0, Machine: 0x014c (i386).

### Проверка импортов (отсутствие MinGW runtime DLL)
```bash
python -c "
import struct
data = open('opcda_modbus.exe','rb').read()
pe = struct.unpack('<I', data[0x3C:0x40])[0]
opt = struct.unpack('<H', data[pe+24:pe+26])[0]
dd = pe + 24 + (96 if opt==0x10b else 112)
rva = struct.unpack('<I', data[dd+8:dd+12])[0]
ns = struct.unpack('<H', data[pe+6:pe+8])[0]
so = pe + 24 + (224 if opt==0x10b else 240)
secs=[]
for i in range(ns):
    s=so+i*40; va=struct.unpack('<I',data[s+12:s+16])[0]; vs=struct.unpack('<I',data[s+16:s+20])[0]; rp=struct.unpack('<I',data[s+20:s+24])[0]; secs.append((va,vs,rp))
def off(rva):
    for va,vs,rp in secs:
        if va<=rva<va+vs: return rp+(rva-va)
    return None
o=off(rva); dlls=[]
i=0
while True:
    ilt=struct.unpack('<I',data[o+i*20:o+i*20+4])[0]
    if ilt==0: break
    nr=struct.unpack('<I',data[o+i*20+12:o+i*20+16])[0]; no=off(nr)
    dlls.append(data[no:].split(b'\x00')[0].decode('ascii','replace'))
    i+=1
print('Imports:', dlls)
forbidden=['libwinpthread','libgcc','libstdc++']
bad=[d for d in dlls if any(f in d.lower() for f in forbidden)]
print('Forbidden found:', bad if bad else 'NONE')
"
```

### Офлайн-тесты
```bash
python tests/test_csv.py
python tests/test_above_max.py
python tests/test_frames.py
```

### PE subsystem patch (если компилятор не установил 5.0)
```bash
python scripts/patch_pe_subsystem.py opcda_modbus.exe
```

## CI/CD

Workflow: `.github/workflows/build.yml`
- Runner: `windows-latest` с MSYS2 MinGW-w64 i686
- Этапы: checkout → setup-python → setup-msys2 → verify compiler → `make` → patch PE subsystem → check XP compat → offline tests → upload artifact
- Артефакт: `opcda-modbus-xp` (opcda_modbus.exe)
- Триггеры: push в `main`, pull request в `main`

## Troubleshooting / FAQ

**Q: Бинарник требует `libwinpthread-1.dll` / `libgcc_s_dw2-1.dll` / `libstdc++-6.dll`?**
A: Сборка использует `-static` для полной статической линковки. Если проблема сохраняется — проверьте, что используется MinGW-w64 с msvcrt (не UCRT), и что флаг `-static` присутствует в `Makefile`/`build.bat`.

**Q: `check_xp_compat.py` показывает Subsystem version != 5.0?**
A: Запустите `python scripts/patch_pe_subsystem.py opcda_modbus.exe` — скрипт пропишет 5.0 в PE header.

**Q: Ошибка компиляции C++98?**
A: Убедитесь, что используется `-std=c++98`. Код не использует C++11-фичи (`std::to_string` заменён на `std::ostringstream`).

**Q: Ошибки `target not found` в pacman (MSYS2)?**
A: Используйте `make` (не `mingw-w64-i686-make`), `mingw-w64-i686-gcc` (не `gcc`), и Python через `actions/setup-python` (не через pacman).

**Q: PE subsystem version 4.0 вместо 5.0?**
A: MinGW-w64 по умолчанию выставляет 4.0. Используйте `scripts/patch_pe_subsystem.py` для пост-обработки.

## Лицензия

MIT License (см. `LICENSE`).

Сторонние зависимости не включены в репозиторий — OPC DA доступен через стандартные
Windows COM/OLE интерфейсы.