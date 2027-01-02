# Changelog

## 0.5.0 (02.01.2027)
### Final release: read-only OPC DA 2.0 -> Modbus RTU bridge for Windows XP SP3
- **Types and areas:** `BOOL` (1 register), `16-bit` (1), `32-bit` (2),
  `FLOAT` (2), `64-bit`/`DOUBLE` (`VT_R8`, `span = 4`, low-word-first
  `w0..w3`, address bounds `start+3 <= 65535` / max start 65532). Register
  areas `HR`, `IR`, `Coil`, `Discrete` are independent: bounds, spans and
  collisions are validated per area, so `HR 0` and `Coil 0` never collide;
  same-area overlap diagnostics name area, range, row and OPC item.
- **OPC DA 2.0 COM client:** real interfaces `IOPCGroupStateMgt` (returned by
  `IOPCServer::AddGroup`), `IOPCItemMgt` (`AddItems`) and `IOPCSyncIO`
  (`Read`), replacing the erroneous combined vtable that caused the live
  `HRESULT=0xC0000005` access violation in `readOnce`/`AddItems`.
  All pointers, group handles and result arrays are validated; empty/
  whitespace ProgID and tag IDs are rejected. Native resources are released
  safely (`CoTaskMemFree` for each `pBlob`, result arrays and `OPCITEMSTATE`
  arrays; `VariantClear` for every returned `VARIANT`; group interfaces
  released before `RemoveGroup`). `CoInitScope` and COM initialization in the
  STA polling thread keep `CoInitializeEx`/`CoUninitialize` balanced.
  Detailed read failures are throttled (at most once per 30 s or when the
  diagnostic changes).
- **Live monitoring and protection:** configurable `setPollInterval`
  (default 1000 ms; 0/invalid falls back to 1000 ms), thread-safe
  `getTagStates()`, and live table columns `OPC Value`, `Quality / Status`,
  `Protection`, `Modbus Value` (effective value after `Max` and
  `fault_mode`). BAD / UNCERTAIN quality or a value above `Max` never passes
  through raw; `fault_mode` supports `above_max`/`fault_value`, `zero` and
  `hold_last`. Runtime `fault_value` validation rejects NaN/Inf/out-of-range
  and writes safe 0. Logging is state-change-only for protection states.
- **Area Map:** `BuildTagRangeReport` dialog with per-area summary and detail
  tables, overlap/out-of-range highlighting, and double-click / `Show in main
  table` navigation to the matching main-table row.
- **Tree `Browse tags`:** `SysTreeView32` with lazy `TVN_ITEMEXPANDING` branch
  loading through `BrowseOpcBranch`, `GetItemID()` leaf resolution, a basket
  that preserves marks across filtering, a `Flat list` fallback, and cache
  reset when the ProgID changes.
- **Responsive XP GUI:** all main-window geometry centralized in
  `include/ui_layout.h` and `LayoutMainWindow(HWND, w, h)` called from
  `WM_SIZE` (`SIZE_MINIMIZED` skipped; `SIZE_MAXIMIZED` and `SIZE_RESTORED`
  share the same path). `WS_CLIPCHILDREN`, a single deferred
  `BeginDeferWindowPos`/`DeferWindowPos`/`EndDeferWindowPos` batch, and font
  metrics derived from the current `HFONT` without recreating fonts on
  resize. Fixed-height top connection bar (only the OPC combo stretches), tag
  `ListView` absorbing all extra height with readable columns and horizontal
  scroll, compact left-aligned table action buttons with fixed gap/height, and
  bottom-anchored fixed-height service/log/counter blocks. `WM_GETMINMAXINFO`
  and initial placement respect `SPI_GETWORKAREA` and minimum sizes.
- **Service UX:** `InstallService(..., notify)` removes the duplicate
  `Service installed successfully.` output; the GUI logs and shows it exactly
  once, while CLI service commands keep their diagnostics.
- **Tests and compatibility checks:** `test_automap`, `test_validation`
  (areas, 64-bit, CSV/INI, offline layout geometry), `test_bad_above_max`,
  `test_live_state` (protection, poll interval, invalid/empty inputs, safe
  `readOnce`, throttled diagnostics and no `0xC0000005` in log),
  `test_csv.py`, `test_above_max.py`, `test_frames.py`, `test_config.py` all
  pass. `opcda_modbus.exe` is built with MinGW-w64 i686 (C++98, static),
  PE subsystem patched to `5.0`; `check_xp_compat.py` and
  `check_imports.py` pass (only legacy Win32 DLL imports).
- **Limitation (read-only bridge):** writing to Modbus registers is NOT
  implemented. This release provides OPC DA polling, live monitoring,
  protection and register mapping only; there is no Modbus register write
  path from OPC/GUI/service.
- **Live XP SP3 validation:** the rc5 build was verified live on Windows XP
  SP3 against `Matrikon.OPC.Simulation.1`: polling via
  `IOPCItemMgt`/`IOPCSyncIO` without `0xC0000005`, 9 tags including 64-bit
  `Real8`, `Browse tags` + `Area Map`, responsive GUI, `tags.csv` export,
  single `Service installed successfully.` message, service `RUNNING`, and
  clean `Monitoring stopped.`.
- **Build host note:** `Matrikon.OPC.Simulation.1` is not registered on the
  build host (`CLSIDFromProgID` -> `0x800401F3`), so the live smoke test
  cannot be repeated there; offline tests and the OPC/Modbus paths pass.

### Key development stages of 0.5.0
- **Stage 1 (base polling):** real OPC DA polling on an STA thread,
  BAD/UNCERTAIN/above-Max protection via `fault_mode`, runtime `fault_value`
  validation, Area/Regs/Range columns, INI/CSV backward compatibility
  (missing area defaults to `HR`).
- **Stage 2 (64-bit and areas):** `VT_R8` mapped to `64-bit` span 4
  low-word-first, per-area occupancy and auto-map, BOOL `HR`/`Coil` choice,
  auto-map preview, all four fault modes accepted in INI/validation.
- **Stage 3 (live UI):** `setPollInterval`, thread-safe `OpcTagState`, live
  columns, `Area Map`, tree-style `Browse tags` with lazy loading, basket,
  filter and `Flat list` fallback.
- **Stage 4 (live-test fixes):** area-aware `RegisterMap`/
  `BuildRegisterMapFromTags`, tree `TVINSERTSTRUCT`/`lParam`/`GetItemID`
  fixes, immediate single-tag row insertion and row-preserving
  `RestartMonitoringIfActive`.
- **Stage 5 (COM fix and final polish):** real OPC DA 2.0 interfaces and
  cleanup/throttling, duplicate service message fix, unified responsive GUI
  (`ui_layout.h`/`LayoutMainWindow`), regression tests and successful live
  Windows XP SP3 validation.

## 0.4.0
- Browse tags (flat/hierarchical OPC DA), multi-select, auto first-fit Modbus
  register mapping (low word first for 32-bit/FLOAT).
- GUI/service buttons, logging, admin checks.
