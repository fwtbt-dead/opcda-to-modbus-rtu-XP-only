# opcda-to-modbus-rtu-XP-only

Мост OPC DA → Modbus RTU Slave для Windows XP SP3.

Версия: 0.3.2.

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
| `Config` | `src/config.cpp`, `include/config.h` | Загрузка/сохранение INI-конфига, валидация параметров |
| `Service` | `src/service.cpp`, `include/service.h` | Windows Service (SCM): установка/запуск/остановка/удаление |
| GUI | `src/gui.cpp`, `src/main.cpp` | Win32 GUI: настройка OPC/COM/Parity/Slave ID, таблица тегов (добавить/удалить/загрузить CSV), проверка подключения, установка/запуск/остановка/статус/удаление службы, лог |

## Требования

### Целевая платформа
- **ОС:** Windows XP SP3 (x86)
- **PE subsystem:** 5.00 (GUI)
- **Компилятор:** MinGW-w64 i686 (msvcrt runtime)
- **Стандарт:** C++98, Win32 API

### Окружение для локальной сборки
- MinGW-w64 i686 (msvcrt, не UCRT)
- `mingw32-make` (GNU Make)
- Python 3.x (для `scripts/check_xp_compat.py` и офлайн-тестов)

## Быстрый старт

### Скачать готовый бинарник
1. Скачайте `opcda_modbus.exe` из [GitHub Releases](https://github.com/fwtbt-dead/opcda-to-modbus-rtu-XP-only/releases/tag/v0.3.2)
   или из артефакта CI (`opcda-modbus-xp`).
2. Поместите в чистую папку. Бинарник **автономный** — не требует сторонних DLL.
3. Запустите `opcda_modbus.exe`.

### Режим GUI и параметры запуска

Без команд запускается GUI. При первом запуске он автоматически создаёт
`opcda_modbus.ini` рядом с `.exe`, если файла нет, и загружает настройки/карту тегов.

Возможности GUI:
- OPC DA ProgID: выпадающий список с возможностью ручного ввода; «List servers»
  добавляет все найденные ProgID (OPCEnum DA 2.0/3.0, ICatInformation, реестр),
  выбор элемента подставляет ProgID в поле и конфиг (выбранный ProgID пишется в лог
  при сохранении конфига/установке службы). COM-порт (список из
  `HARDWARE\DEVICEMAP\SERIALCOMM`), baud/data/stop/parity, Slave ID, интервал опроса.
- **Test connection**: проверяет, что OPC ProgID регистрируется и создаётся COM-объект,
  и что COM-порт открывается с заданными настройками (`SetCommState`). Результат
  пишется в лог и статусную строку.
- **Теги**: добавление (Address, Type, OPC Item, Max, Fault value, Fault mode, RO/Enabled),
  удаление выбранных, `Load CSV`, `Save config`.
- **Служба**: `Install service`, `Start service`, `Stop service`, `Status`,
  `Uninstall service`. Результаты пишутся в лог; при необходимости показывается диалог.

Лог: `<папка exe>\opcda_modbus.log` (или путь из `log_file`), с метками времени;
создаётся автоматически.

Командная строка (служба/скрипты):
```bat
opcda_modbus.exe --install-service
opcda_modbus.exe --start-service
opcda_modbus.exe --stop-service
opcda_modbus.exe --status-service
opcda_modbus.exe --uninstall-service
opcda_modbus.exe --config C:\path\config.ini --install-service
opcda_modbus.exe --status-service --no-dialog
```

`--status-service` пишет результат в лог и, если запуск без консоли, показывает
диалог. Код возврата: `0` — команда выполнена/служба установлена, `1` — ошибка
(например, служба не установлена). `--no-dialog` только для скриптов (без диалогов).

### Формат конфига (INI)

Файл `opcda_modbus.ini` рядом с `.exe` (или явный путь через `--config <путь>`):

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

- `slave_id`: 1–247
- `parity`: `N` (none), `E` (even), `O` (odd)
- `type`: `BOOL`, `16-bit`, `32-bit`, `FLOAT`
- `fault_mode`: `above_max` или `hold_last`

## Локальная сборка

```bash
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

### Проверка импортов
```bash
python scripts/check_imports.py opcda_modbus.exe
```

### Офлайн-тесты
```bash
python tests/test_csv.py
python tests/test_above_max.py
python tests/test_frames.py
python tests/test_config.py
```

## Установка и управление службой Windows

### Установка (требуются права Администратора)
```bat
opcda_modbus.exe --install-service
```

### Запуск
```bat
opcda_modbus.exe --start-service
```
Или через `services.msc` / `net start OpcdaModbusService`.

### Остановка
```bat
opcda_modbus.exe --stop-service
```

### Удаление
```bat
opcda_modbus.exe --uninstall-service
```

### Статус
```bat
opcda_modbus.exe --status-service
```
Выводит состояние в консоль/диалог и пишет запись в `opcda_modbus.log` рядом с `.exe`.
Код возврата `0`, если служба установлена (включая STOPPED), и `1`, если не установлена.

### Явный путь к конфигу
```bat
opcda_modbus.exe --install-service
```
Служба автоматически использует `opcda_modbus.ini` рядом с `.exe`.
Для явного пути:
```bat
opcda_modbus.exe --config C:\path\to\config.ini --install-service
```

### Поведение при перезагрузке
Служба зарегистрирована с `SERVICE_AUTO_START` — запускается автоматически при загрузке Windows XP.

### Диагностика зависших процессов
Если процесс `opcda_modbus.exe` завис в диспетчере задач:
1. Завершите процесс через диспетчер задач (End Process)
2. Проверьте, что служба остановлена: `opcda_modbus.exe --status-service`
3. При необходимости переустановите: `--uninstall-service` затем `--install-service`

## CI/CD

Workflow: `.github/workflows/build.yml`
- Runner: `windows-latest` с MSYS2 MinGW-w64 i686
- Этапы: checkout → setup-python → setup-msys2 → verify compiler → `make` → patch PE subsystem → check XP compat → check imports → offline tests → upload artifact
- Артефакт: `opcda-modbus-xp` (opcda_modbus.exe)
- Триггеры: push в `main`, pull request в `main`

## Troubleshooting / FAQ

**Q: Бинарник требует `libwinpthread-1.dll`?**
A: Сборка использует `-static`. Проверьте, что флаг присутствует в `Makefile`/`build.bat`.

**Q: `check_xp_compat.py` показывает Subsystem version != 5.0?**
A: Запустите `python scripts/patch_pe_subsystem.py opcda_modbus.exe`.

**Q: Служба не запускается (ошибка 1053)?**
A: Убедитесь, что конфиг-файл существует рядом с `.exe`. Проверьте путь в `ImagePath` службы.

**Q: Ошибка компиляции C++98?**
A: Убедитесь, что используется `-std=c++98`. Код не использует C++11-фичи.

## Лицензия

MIT License (см. `LICENSE`). Сторонние зависимости не включены в репозиторий.