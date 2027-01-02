# opcda-to-modbus-rtu-XP-only

Мост OPC DA → Modbus RTU Slave для Windows XP SP3.

Версия: 0.5.0.

Локальный OPC DA клиент (COM STA в отдельном потоке) читает теги с OPC-сервера
и отдаёт их через Modbus RTU Slave на COM-порту. Поддерживает карту регистров
в CSV с типами `BOOL`, `16-bit`, `32-bit`, `FLOAT`, `64-bit`/`DOUBLE`, флагами `readonly`,
`max_limit`, `fault_mode`, `fault_value`.

Мост работает **только на чтение (read-only bridge)**: запись в Modbus-регистры
**не реализована** — доступны опрос OPC DA, живой мониторинг, защита значений
и мэппинг в регистры Modbus RTU.

## Архитектура и модули

| Модуль | Файл | Назначение |
|--------|------|------------|
| `RegisterMap` | `src/register_map.cpp`, `include/register_map.h` | Карта регистров, валидация адресов/коллизий/типов, атомарный снапшот регистров, clamp `above_max` |
| `CsvParser` | `src/csv_parser.cpp`, `include/csv_parser.h` | РРјРїРѕСЂС‚/СЌРєСЃРїРѕСЂС‚ РєР°СЂС‚С‹ РІ CSV (`;`-СЂР°Р·РґРµР»РёС‚РµР»СЊ) |
| `ModbusSlave` | `src/modbus_slave.cpp`, `include/modbus_slave.h` | Modbus RTU Slave на COM-порту: FC03/FC04 (чтение), CRC-16, exception-ответы, счётчики CRC/таймаутов/аварий; запись в Modbus-регистры не реализована (read-only bridge) |
| `OpcClient` | `src/opc_client.cpp`, `include/opc_client.h` | Локальный OPC DA клиент: COM STA в отдельном потоке, ProgID, browse, подписка с контролем Quality, потокобезопасный буфер (`CRITICAL_SECTION`) |
| `OpcBrowser` | `src/opc_browser.cpp`, `include/opc_browser.h` | Просмотр тегов OPC DA сервера через `IOPCBrowseServerAddressSpace` (flat/hierarchical), получение типов через `IOPCItemMgt`/`IOPCItemProperties`, аккуратное освобождение COM-ресурсов |
| `TagAutomap` | `src/tag_automap.cpp`, `include/tag_automap.h` | Автомаппинг выбранных OPC-тегов в свободные регистры Modbus RTU (first-fit, без коллизий, с учётом типов и границ 0–65535) |
| `Config` | `src/config.cpp`, `include/config.h` | Загрузка/сохранение INI-конфига, валидация параметров |
| `Service` | `src/service.cpp`, `include/service.h` | Windows Service (SCM): установка/запуск/остановка/удаление |
| GUI | `src/gui.cpp`, `src/main.cpp` | Win32 GUI: настройка OPC/COM/Parity/Slave ID, `Browse tags` с фильтром и мультивыбором, предпросмотр автомаппинга, таблица тегов (добавить/удалить/загрузить CSV), проверка подключения, установка/запуск/остановка/статус/удаление службы, лог |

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
1. Скачайте `opcda_modbus.exe` из [GitHub Releases](https://github.com/fwtbt-dead/opcda-to-modbus-rtu-XP-only/releases/tag/v0.5.0)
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
- **Browse tags**: подключается к текущему OPC DA серверу в фоновом STA-потоке
  (кнопка блокируется на время запроса и разблокируется в любом случае). Поддерживаются
  flat и иерархический namespace (`IOPCBrowseServerAddressSpace`), канонические типы
  определяются через `IOPCItemMgt` (items добавляются неактивными и сразу удаляются),
  с запасным вариантом через `IOPCItemProperties`. При ошибке или 0 тегов в
  `opcda_modbus.log` пишется `HRESULT` в формате `0x%08lX`, показывается сообщение,
  существующий конфиг/CSV не изменяется.
  Открывается диалог со списком тегов и чекбоксами, фильтром по имени/Item ID/типу,
  кнопками `Select all` / `Clear`; можно выбрать несколько тегов.
- **Автомаппинг**: после выбора тегов показывается предпросмотр (адрес, тип, OPC Item,
  описание) и список пропущенных тегов с причинами; применение (`Apply`) добавляет
  строки в таблицу тегов, `Cancel` ничего не меняет. Адреса назначаются последовательно
  first-fit в свободные диапазоны с учётом уже занятых адресов и границ 0–65535:
  - `VT_BOOL` → `BOOL` (1 регистр);
  - `VT_I2`/`VT_UI2` (а также `VT_I1`/`VT_UI1`) → `16-bit` (1 регистр);
  - `VT_I4`/`VT_UI4`/`VT_INT`/`VT_UINT` → `32-bit` (2 регистра, младшее слово по
    базовому адресу, старшее по `base+1`, low word first);
  - `VT_R4` → `FLOAT` (2 регистра, тот же порядок слов);
  - `VT_R8` → `64-bit`/`DOUBLE` (4 регистра, low-word-first `w0..w3`, максимальный
    стартовый адрес 65532); строки и неподдерживаемые типы пропускаются с
    предупреждением; при отсутствии свободного диапазона тег также пропускается.
  В лог пишется количество добавленных тегов, диапазон адресов и число пропущенных.
- **Теги**: таблица показывает `Address`, `Type`, `Area` (`HR`/`IR`/`Coil`/`Discrete`,
  по умолчанию `HR`), `Regs` (1 для `BOOL`/`16-bit`, 2 для `32-bit`/`FLOAT`), `RO`,
  `Max`, `Fault mode`, `Fault value`, `OPC Item`, `Description`, `En`.
  `Add tag` выбирает теги с OPC-сервера, `Edit tag` (или двойной клик) редактирует
  Address/Type/Area и остальные поля с живой подсказкой диапазона `[addr..addr+span-1]`
  и проверкой границ/пересечений через общий `tag_validate`; при ошибке причина
  подсвечивается в диалоге и пишется в `opcda_modbus.log`, таблица не меняется.
  Доступны удаление выбранных, `Load CSV`, `Export CSV` (с экранированием `;`/кавычек,
  колонками `span`, `address_range`, `area`) и `Save config`.
  **Запись в Modbus-регистры не реализована (read-only bridge)** — сохраняется
  только режим опроса OPC, живого мониторинга и маппинга в регистры Modbus RTU.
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
value=0;BOOL;0;1;above_max;2;Channel1.Tag1;Digital input;1;HR
```

- `slave_id`: 1вЂ“247
- `parity`: `N` (none), `E` (even), `O` (odd)
- `type`: `BOOL`, `16-bit`, `32-bit`, `FLOAT`, `64-bit`, `DOUBLE`
- `fault_mode`: `above_max`, `fault_value`, `zero`, `hold_last`
- `area` (последнее поле строки `value=`): `HR`, `IR`, `Coil`, `Discrete`; если поле
  отсутствует (конфиги 0.4.0), используется безопасное значение `HR`.
  Область является отображаемым/хранимым атрибутом маппинга; запись в Modbus-регистры
  не реализована (read-only bridge). Количество регистров (`Regs`) вычисляется по `type`.

## Локальная сборка

```bash
mingw32-make
```

РР»Рё С‡РµСЂРµР· `build.bat`:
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

# юнит-тест автомаппинга (реальный C++ модуль src/tag_automap.cpp)
i686-w64-mingw32-g++ -std=c++98 -O2 -Wall -Wextra -Iinclude \
  src/tag_automap.cpp src/tag_validate.cpp tests/test_automap.cpp \
  -o tests/test_automap.exe -static
./tests/test_automap.exe

# тесты валидации ручного маппинга, CSV и INI (включая старые файлы без area)
i686-w64-mingw32-g++ -std=c++98 -O2 -Wall -Wextra -Iinclude \
  src/tag_validate.cpp src/tag_csv.cpp src/config.cpp src/register_map.cpp \
  tests/test_validation.cpp \
  -o tests/test_validation.exe -static
./tests/test_validation.exe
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
РР»Рё С‡РµСЂРµР· `services.msc` / `net start OpcdaModbusService`.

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

## Changelog

### 0.5.0 (02.01.2027)
- **Финальный релиз read-only моста OPC DA 2.0 → Modbus RTU для Windows XP SP3.** Запись в Modbus-регистры **не реализована** — только опрос OPC, живой мониторинг, защита значений и мэппинг.
- **Типы и области:** `BOOL` (1 регистр), `16-bit` (1), `32-bit` (2), `FLOAT` (2), `64-bit`/`DOUBLE` (`VT_R8`, `span = 4`, low-word-first `w0..w3`, максимум старта 65532). Области `HR`, `IR`, `Coil`, `Discrete` независимы: границы, спаны и пересечения проверяются по области, поэтому `HR 0` и `Coil 0` не конфликтуют; ошибки пересечения содержат область, диапазон, строку и OPC Item.
- **Полноценный COM-клиент OPC DA 2.0:** реальные интерфейсы `IOPCGroupStateMgt` (из `AddGroup`), `IOPCItemMgt` (`AddItems`) и `IOPCSyncIO` (`Read`) вместо ошибочной совмещённой vtable; устранён живой `HRESULT=0xC0000005` в `readOnce`/`AddItems`. Добавлены проверки указателей, группы и результирующих массивов, отклонение пустых/пробельных ProgID и Item ID, безопасное освобождение (`CoTaskMemFree` для `pBlob`/массивов/`OPCITEMSTATE`, `VariantClear`, `RemoveGroup` после освобождения интерфейсов), сбалансированный `CoInitScope` и COM-инициализация в STA-потоке опроса, троттлинг подробных ошибок чтения (не чаще раза в 30 с или при изменении сообщения).
- **Живой мониторинг:** `setPollInterval` (по умолчанию 1000 мс), потокобезопасный `getTagStates()`, колонки `OPC Value`, `Quality / Status`, `Protection`, `Modbus Value` (эффективное значение после `Max` и `fault_mode`). BAD/UNCERTAIN/above-Max не проходят «как есть»; режимы `fault_value`/`above_max`, `zero`, `hold_last`; runtime-проверка `fault_value` (NaN/Inf/вне диапазона → безопасный 0); логирование только смены состояния защиты.
- **Area Map:** диалог на основе `BuildTagRangeReport` со сводкой и деталями по областям, подсветкой пересечений/ошибок границ и переходом к строке главной таблицы (двойной клик / `Show in main table`).
- **Древовидный `Browse tags`:** `SysTreeView32` с ленивой загрузкой ветвей по `TVN_ITEMEXPANDING` (`BrowseOpcBranch`), листьями через `GetItemID()`, корзиной с сохранением отметок при фильтрации, `Flat list` fallback и сбросом кеша при смене ProgID.
- **Единая адаптивная компоновка GUI:** геометрия в `include/ui_layout.h` и `LayoutMainWindow(HWND, w, h)` из `WM_SIZE` (`SIZE_MINIMIZED` пропускается, `SIZE_MAXIMIZED`/`SIZE_RESTORED` — общий путь), `WS_CLIPCHILDREN`, единый пакет `BeginDeferWindowPos`/`DeferWindowPos`/`EndDeferWindowPos`, метрики от текущего `HFONT` без пересоздания шрифта. Фиксированная верхняя панель (растягивается только OPC combo), `ListView` забирает всю лишнюю высоту (читаемые колонки и горизонтальный скролл), компактные кнопки таблицы слева с фиксированными gap/высотой, нижние блоки службы/лога/счётчика привязаны к низу; `WM_GETMINMAXINFO` и стартовое размещение учитывают `SPI_GETWORKAREA` и минимальные размеры.
- **Служба:** `InstallService(..., notify)` убирает дублирование `Service installed successfully.` — GUI логирует и показывает сообщение ровно один раз; CLI-команды сохраняют диагностику.
- **Тесты и проверки:** `test_automap`, `test_validation` (области, 64-bit, CSV/INI, офлайн-геометрия), `test_bad_above_max`, `test_live_state` (защита, poll interval, пустые/невалидные входы, безопасный `readOnce`, троттлинг, отсутствие `0xC0000005` в логе), `test_csv.py`, `test_above_max.py`, `test_frames.py`, `test_config.py` — все проходят. `opcda_modbus.exe` собран MinGW-w64 i686 (C++98, static), PE subsystem `5.00`; `check_xp_compat.py` и `check_imports.py` проходят (только legacy Win32 DLL).
- **Живая проверка на Windows XP SP3:** сборка rc5 успешно проверена вживую с `Matrikon.OPC.Simulation.1`: опрос через `IOPCItemMgt`/`IOPCSyncIO` без `0xC0000005`, 9 тегов включая 64-bit `Real8`, `Browse tags` + `Area Map`, адаптивный GUI, экспорт `tags.csv`, одиночное сообщение `Service installed successfully.`, служба `RUNNING`, корректный `Monitoring stopped.`.
- **Примечание о сборочном хосте:** `Matrikon.OPC.Simulation.1` на сборочном хосте не зарегистрирован (`CLSIDFromProgID` → `0x800401F3`), поэтому живой smoke там недоступен; офлайн-тесты и OPC/Modbus-пути проходят.
- **История этапов 0.5.0:** (1) базовый OPC-опрос и защита BAD/UNCERTAIN/above-Max; (2) 64-bit `VT_R8`/`span 4`, независимые области, auto-map preview; (3) `setPollInterval`, live-колонки, `Area Map`, дерево `Browse tags`; (4) исправления area-aware `RegisterMap`, `TVINSERTSTRUCT`/`lParam`/`GetItemID`, немедленное добавление строки и сохранение строк при `RestartMonitoringIfActive`; (5) реальные OPC DA 2.0 интерфейсы и устранение `0xC0000005`, адаптивный GUI, тесты и живая валидация на XP SP3.

### 0.4.0
- Добавлена кнопка **Browse tags**: фоновый просмотр тегов выбранного OPC DA сервера
  (`IOPCBrowseServerAddressSpace`, flat и иерархический namespace), мультивыбор
  чекбоксами, фильтр по имени/Item ID/типу, `Select all` / `Clear`.
- Типы тегов определяются через `IOPCItemMgt` (`AddItems`/`RemoveItems` неактивных
  items) с запасным вариантом `IOPCItemProperties`; ошибки и `HRESULT` логируются.
- Добавлен автомаппинг выбранных тегов в регистры Modbus RTU с предпросмотром:
  учёт `VT_BOOL`/`VT_I2`/`VT_UI2`/`VT_I4`/`VT_UI4`/`VT_R4`, пропуск `VT_R8` и
  неподдерживаемых типов с предупреждением, последовательные адреса first-fit без
  коллизий и выхода за диапазон 0–65535, явный порядок слов low word first.
- В лог пишутся количество добавленных тегов, диапазон адресов и пропущенные теги;
  при ошибке просмотра существующий конфиг/CSV не изменяются.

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
