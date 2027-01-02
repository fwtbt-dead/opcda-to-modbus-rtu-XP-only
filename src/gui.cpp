#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <objbase.h>
#include <combaseapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <map>
#include <utility>
#include "config.h"
#include "service.h"
#include "gui.h"
#include "register_map.h"
#include "opc_browser.h"
#include "opc_client.h"
#include "tag_automap.h"
#include "tag_validate.h"
#include "tag_csv.h"
#include "ui_layout.h"

// OPC DA server discovery via OPCEnum (XP-compatible, C++98)
// {13486D51-4821-11D2-A494-3CB306C10000}
static const CLSID CLSID_OpcServerList =
    { 0x13486d51, 0x4821, 0x11d2, { 0xa4, 0x94, 0x3c, 0xb3, 0x06, 0xc1, 0x00, 0x00 } };

// {63D5F432-CFE4-11d1-B2C8-0060083BA1FB}
// (OPC Foundation opcda.idl/opcda.h: CATID_OPCDAServer20)
static const GUID CATID_OPCDAServer20 =
    { 0x63d5f432, 0xcfe4, 0x11d1, { 0xb2, 0xc8, 0x00, 0x60, 0x08, 0x3b, 0xa1, 0xfb } };

// {CC603642-66D7-48f1-B69A-B625E73652D7}
// (OPC Foundation opcda.idl/opcda.h: CATID_OPCDAServer30)
static const GUID CATID_OPCDAServer30 =
    { 0xcc603642, 0x66d7, 0x48f1, { 0xb6, 0x9a, 0xb6, 0x25, 0xe7, 0x36, 0x52, 0xd7 } };

// {13486D50-4821-11D2-A494-3CB306C10000}
static const IID IID_IOPCServerList =
    { 0x13486d50, 0x4821, 0x11d2, { 0xa4, 0x94, 0x3c, 0xb3, 0x06, 0xc1, 0x00, 0x00 } };

// Canonical values (comcat.h defines IID_ICatInformation = 0x0002e013; uuid.lib provides
// CLSID_StdComponentCategoriesMgr). They are declared here as constants because including
// <comcat.h> would clash with the C++ IEnumGUID/ICatInformation declarations below.
//   IID_ICatInformation             = {0002E013-0000-0000-C000-000000000046}
//   CLSID_StdComponentCategoriesMgr = {0002E005-0000-0000-C000-000000000046}
static const CLSID CLSID_StdComponentCategoriesMgr =
    { 0x0002e005, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const IID IID_ICatInformation =
    { 0x0002e013, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

// Interface: IEnumGUID (forward declaration)
struct IEnumGUID : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Next(ULONG celt, GUID* rgelt, ULONG* pceltFetched) = 0;
    virtual HRESULT STDMETHODCALLTYPE Skip(ULONG celt) = 0;
    virtual HRESULT STDMETHODCALLTYPE Reset(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE Clone(IEnumGUID** ppenum) = 0;
};

// Interface: IOPCServerList (method order per opccomn.h/opcda.h:
// EnumClassesOfCategories, GetClassDetails, CLSIDFromProgID)
struct IOPCServerList : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE EnumClassesOfCategories(
        ULONG cImplemented, GUID rgimplcatid[],
        ULONG cRequired, GUID rgreqcatid[],
        IEnumGUID **ppenum) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetClassDetails(
        const CLSID& clsid, LPOLESTR *ppProgId, LPOLESTR *ppUserType) = 0;
    virtual HRESULT STDMETHODCALLTYPE CLSIDFromProgID(
        LPCOLESTR szProgId, LPCLSID clsid) = 0;
};

// Interface: IEnumCATEGORYINFO (forward declaration for ICatInformation)
struct IEnumCATEGORYINFO;

// Interface: ICatInformation (full vtable: EnumCategories, GetCategoryDesc,
// EnumClassesOfCategories, IsClassOfCategories, EnumImplCategoriesOfClass,
// EnumReqCategoriesOfClass). The two methods before EnumClassesOfCategories
// must be declared here, otherwise the vtable slot is wrong.
struct ICatInformation : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE EnumCategories(
        LCID lcid, IEnumCATEGORYINFO **ppenumCategoryInfo) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCategoryDesc(
        const GUID& rcatid, LCID lcid, LPWSTR *pszDesc) = 0;
    virtual HRESULT STDMETHODCALLTYPE EnumClassesOfCategories(
        ULONG cImplemented, const GUID rgcatidImpl[],
        ULONG cRequired, const GUID rgcatidReq[],
        IEnumGUID **ppenumClsid) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsClassOfCategories(
        const CLSID& rclsid, ULONG cImplemented, const GUID rgcatidImpl[],
        ULONG cRequired, const GUID rgcatidReq[]) = 0;
    virtual HRESULT STDMETHODCALLTYPE EnumImplCategoriesOfClass(
        const CLSID& rclsid, IEnumGUID **ppenumCatid) = 0;
    virtual HRESULT STDMETHODCALLTYPE EnumReqCategoriesOfClass(
        const CLSID& rclsid, IEnumGUID **ppenumCatid) = 0;
};

enum {
    IDC_OPC_PROGID_EDIT = 1001,
    IDC_LIST_SERVERS_BTN,
    IDC_BROWSE_TAGS_BTN,
    IDC_MONITOR_BTN,
    IDC_AREA_MAP_BTN,
    IDC_COM_PORT_COMBO,
    IDC_BAUD_EDIT,
    IDC_DATABITS_EDIT,
    IDC_STOPBITS_EDIT,
    IDC_PARITY_COMBO,
    IDC_SLAVEID_EDIT,
    IDC_POLL_EDIT,
    IDC_TEST_CONN_BTN,
    IDC_TAG_LISTVIEW,
    IDC_TAG_ADD_BTN,
    IDC_TAG_EDIT_BTN,
    IDC_TAG_REMOVE_BTN,
    IDC_TAG_LOAD_CSV_BTN,
    IDC_TAG_EXPORT_CSV_BTN,
    IDC_SAVE_CONFIG_BTN,
    IDC_INSTALL_SVC_BTN,
    IDC_START_SVC_BTN,
    IDC_STOP_SVC_BTN,
    IDC_STATUS_SVC_BTN,
    IDC_UNINSTALL_SVC_BTN,
    IDC_LOG_STATIC,
    IDC_COUNTER_STATIC
};

static HWND g_hwnd = NULL;
static HINSTANCE g_hInst = NULL;
static std::string g_cfgPath;
static AppConfig g_cfg;

static HWND g_hOpcLabel = NULL, g_hOpcCombo = NULL, g_hListBtn = NULL, g_hBrowseTagsBtn = NULL;
static HWND g_hAreaMapBtn = NULL;
static HWND g_hComLabel = NULL, g_hBaudLabel = NULL, g_hDataLabel = NULL;
static HWND g_hStopLabel = NULL, g_hParityLabel = NULL, g_hSlaveLabel = NULL;
static HWND g_hPollLabel = NULL, g_hTagsLabel = NULL, g_hServiceLabel = NULL;
static volatile LONG g_browseRunning = 0;
#define WM_APP_BROWSE_TAGS_DONE (WM_APP + 1)
#define WM_APP_BROWSE_TREE_DONE (WM_APP + 2)
#define WM_APP_BRANCH_CHILDREN (WM_APP + 3)
#define IDC_MONITOR_TIMER 0x7001

static RegisterMap g_rm;          // live mapping used by OpcClient (display-only writes)
static OpcClient* g_opc = NULL;   // polling thread, NULL when not monitoring
static bool g_monitoring = false;
static std::string g_monitorProgId;
static HWND g_hMonitorBtn = NULL;

static bool g_browseCacheValid = false;
static std::string g_browseCacheProgId;
static OpcBrowseResult g_browseCache;
static OpcTreeBrowseResult g_browseTreeCache;
static bool g_browseTreeCacheValid = false;
static std::string g_browseTreeCacheProgId;

static HWND g_hComCombo = NULL, g_hBaudEdit = NULL, g_hDataEdit = NULL;
static HWND g_hStopEdit = NULL, g_hParityCombo = NULL, g_hSlaveEdit = NULL, g_hPollEdit = NULL;
static HWND g_hTestBtn = NULL, g_hTagList = NULL, g_hTagAdd = NULL, g_hTagEdit = NULL;
static HWND g_hTagRemove = NULL, g_hTagLoad = NULL, g_hTagExport = NULL;
static HWND g_hSaveCfg = NULL, g_hInstall = NULL, g_hStart = NULL;
static HWND g_hStop = NULL, g_hStatus = NULL, g_hUninstall = NULL;
static HWND g_hLog = NULL, g_hCounter = NULL;
static std::string g_logDisplay;

static void CollectConfigFromControls(AppConfig& cfg);

static std::string Itos(int n) {
    char buf[32];
    sprintf(buf, "%d", n);
    return buf;
}

static std::string ResolveLogPath(const std::string& logFile) {
    if (logFile.empty()) return GetExeDir() + "\\opcda_modbus.log";
    if (logFile.size() >= 2 && logFile[1] == ':') return logFile;
    if (logFile.size() >= 2 && logFile[0] == '\\' && logFile[1] == '\\') return logFile;
    return GetExeDir() + "\\" + logFile;
}

// Strip a UTF-8 BOM and convert valid UTF-8 text to the ANSI code page used
// by the edit control. Plain ANSI text (non-UTF-8 high bytes) is kept as is.
static std::string NormalizeLogEncoding(const std::string& in) {
    std::string s = in;
    if (s.size() >= 3 &&
        (unsigned char)s[0] == 0xEF &&
        (unsigned char)s[1] == 0xBB &&
        (unsigned char)s[2] == 0xBF) {
        s.erase(0, 3);
    }
    bool hasHigh = false;
    for (size_t i = 0; i < s.size(); ++i) {
        if ((unsigned char)s[i] >= 0x80) { hasHigh = true; break; }
    }
    if (hasHigh) {
        int wn = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                     s.c_str(), (int)s.size(), NULL, 0);
        if (wn > 0) {
            std::wstring w((size_t)wn, L'\0');
            if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                    s.c_str(), (int)s.size(), &w[0], wn) > 0) {
                int an = WideCharToMultiByte(CP_ACP, 0, &w[0], wn, NULL, 0, NULL, NULL);
                if (an > 0) {
                    std::string a((size_t)an, '\0');
                    WideCharToMultiByte(CP_ACP, 0, &w[0], wn, &a[0], an, NULL, NULL);
                    s.swap(a);
                }
            }
        }
    }
    return s;
}

// Normalize line endings to CRLF (required by multiline EDIT controls) and
// drop control characters that would render as boxes/squares.
static std::string NormalizeLogText(const std::string& in) {
    std::string s = NormalizeLogEncoding(in);
    std::string out;
    out.reserve(s.size() + 16);
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c == '\r') {
            if (i + 1 < s.size() && s[i + 1] == '\n') ++i;
            out += "\r\n";
        } else if (c == '\n') {
            out += "\r\n";
        } else if (c == '\t' || (c >= 0x20 && c != 0x7F)) {
            out += (char)c;
        }
    }
    return out;
}

static void AppendLog(const std::string& msg) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    char ts[32];
    sprintf(ts, "%04u-%02u-%02u %02u:%02u:%02u",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::string line = std::string("[") + ts + "] " + msg;
    std::string displayLine = NormalizeLogText(line);

    if (g_hLog) {
        if (!g_logDisplay.empty()) g_logDisplay += "\r\n";
        g_logDisplay += displayLine;
        if (g_logDisplay.size() > 300000) {
            size_t cut = g_logDisplay.size() - 200000;
            size_t nl = g_logDisplay.find("\r\n", cut);
            if (nl != std::string::npos && nl + 2 < g_logDisplay.size()) {
                g_logDisplay.erase(0, nl + 2);
            } else {
                g_logDisplay.erase(0, cut);
            }
        }
        SetWindowTextA(g_hLog, g_logDisplay.c_str());
        int newLen = GetWindowTextLengthA(g_hLog);
        SendMessageA(g_hLog, EM_SETSEL, newLen, newLen);
        SendMessageA(g_hLog, EM_SCROLLCARET, 0, 0);
    }

    FILE* f = fopen(ResolveLogPath(g_cfg.log_file).c_str(), "a");
    if (f) {
        fprintf(f, "%s\n", displayLine.c_str());
        fclose(f);
    }
}

static void UpdateCounter(const AppConfig& cfg) {
    if (!g_hCounter) return;
    char buf[512];
    sprintf(buf, "Port: %s | Baud: %d | Data: %d | Stop: %d | Parity: %c | Slave: %d | Poll: %d ms",
            cfg.com_port.c_str(), cfg.baud_rate, cfg.data_bits, cfg.stop_bits, cfg.parity,
            cfg.slave_id, cfg.poll_interval_ms);
    SetWindowTextA(g_hCounter, buf);
}

static std::vector<std::string> EnumerateComPorts() {
    std::vector<std::string> ports;
    HKEY key;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DEVICEMAP\\SERIALCOMM", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        DWORD size = 0, type = 0;
        RegQueryValueExA(key, NULL, NULL, &type, NULL, &size);
        if (size > 0) {
            char* data = new char[size];
            if (RegQueryValueExA(key, NULL, NULL, &type, (LPBYTE)data, &size) == ERROR_SUCCESS) {
                char* p = data;
                while (p < data + size) {
                    char* nl = strchr(p, '\0');
                    if (!nl) break;
                    std::string port(p);
                    if (port.find("COM") == 0) ports.push_back(port);
                    p = nl + 1;
                }
            }
            delete[] data;
        }
        RegCloseKey(key);
    }
    return ports;
}

static bool ProgIdEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        char ca = a[i];
        char cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
        if (ca != cb) return false;
    }
    return true;
}

static void ResetTreeBrowseCache() {
    g_browseTreeCache = OpcTreeBrowseResult();
    g_browseTreeCacheValid = false;
    g_browseTreeCacheProgId.clear();
}

static void ResetFlatBrowseCache() {
    g_browseCache = OpcBrowseResult();
    g_browseCacheValid = false;
    g_browseCacheProgId.clear();
}

static void ResetBrowseCaches() {
    ResetTreeBrowseCache();
    ResetFlatBrowseCache();
}

static void ResetStaleBrowseCaches(const std::string& progId) {
    if (g_browseTreeCacheValid && !ProgIdEquals(g_browseTreeCacheProgId, progId))
        ResetTreeBrowseCache();
    if (g_browseCacheValid && !ProgIdEquals(g_browseCacheProgId, progId))
        ResetFlatBrowseCache();
}

static bool AddUniqueProgId(std::vector<std::string>& servers, const std::string& progId) {
    for (size_t i = 0; i < servers.size(); ++i) {
        if (ProgIdEquals(servers[i], progId)) return false;
    }
    servers.push_back(progId);
    return true;
}

static std::string WideToAnsi(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, NULL, 0, NULL, NULL);
    if (n <= 0) return std::string();
    char* buf = new char[n];
    WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, buf, n, NULL, NULL);
    std::string result(buf);
    delete[] buf;
    return result;
}

static bool ProgIdFromIOPCServerList(IOPCServerList* pList, const CLSID& clsid, std::string& progIdA) {
    progIdA.clear();
    LPOLESTR pszProgId = NULL;
    LPOLESTR pszUserType = NULL;
    HRESULT hr = pList->GetClassDetails(clsid, &pszProgId, &pszUserType);
    if (SUCCEEDED(hr) && pszProgId) {
        progIdA = WideToAnsi(std::wstring(pszProgId));
    }
    if (pszProgId) CoTaskMemFree(pszProgId);
    if (pszUserType) CoTaskMemFree(pszUserType);
    return !progIdA.empty();
}

static bool ProgIdFromClsidFallback(const CLSID& clsid, std::string& progIdA) {
    progIdA.clear();
    LPOLESTR pszProgId = NULL;
    HRESULT hr = ProgIDFromCLSID(clsid, &pszProgId);
    if (SUCCEEDED(hr) && pszProgId) {
        progIdA = WideToAnsi(std::wstring(pszProgId));
        CoTaskMemFree(pszProgId);
    }
    return !progIdA.empty();
}

static void LogHresult(const char* where, HRESULT hr) {
    char buf[128];
    sprintf(buf, "%s: HRESULT=0x%08lX", where, (unsigned long)hr);
    AppendLog(buf);
}

static std::string ClsidToStr(const CLSID& clsid) {
    wchar_t buf[64];
    if (StringFromGUID2(clsid, buf, 64) <= 0) return std::string("{?}" );
    return WideToAnsi(std::wstring(buf));
}

static void CollectClsidsFromEnum(IEnumGUID* pEnum, IOPCServerList* pList,
                                 std::vector<std::string>& servers, const char* label) {
    ULONG fetched = 0;
    CLSID clsid;
    ULONG count = 0;
    while (pEnum->Next(1, &clsid, &fetched) == S_OK && fetched == 1) {
        count++;
        std::string progIdA;
        bool found = pList && ProgIdFromIOPCServerList(pList, clsid, progIdA);
        if (!found) found = ProgIdFromClsidFallback(clsid, progIdA);
        if (found) {
            AddUniqueProgId(servers, progIdA);
            AppendLog(std::string(label) + ": CLSID " + ClsidToStr(clsid) + " -> " + progIdA);
        } else {
            AppendLog(std::string(label) + ": CLSID " + ClsidToStr(clsid) + " -> no ProgID (skipped)");
        }
    }
    AppendLog(std::string(label) + ": CLSID enumerated = " + Itos((int)count) +
              ", unique ProgIDs = " + Itos((int)servers.size()));
}

static void CollectEnumCat(IOPCServerList* pList, const GUID& cat, const char* label,
                          std::vector<std::string>& servers, bool& anyFailed) {
    IEnumGUID* pEnum = NULL;
    GUID catCopy = cat;
    HRESULT hr = pList->EnumClassesOfCategories(1, &catCopy, 0, NULL, &pEnum);
    if (FAILED(hr)) {
        char where[160];
        sprintf(where, "OPCEnum IOPCServerList::EnumClassesOfCategories(%s)", label);
        LogHresult(where, hr);
        anyFailed = true;
        return;
    }
    AppendLog(std::string("OPCEnum IOPCServerList::EnumClassesOfCategories(") + label + "): OK");
    CollectClsidsFromEnum(pEnum, pList, servers, label);
    pEnum->Release();
}

static bool GuidEquals(const GUID& a, const GUID& b) {
    return memcmp(&a, &b, sizeof(GUID)) == 0;
}

static std::string NormalizeGuidText(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        char c = in[i];
        if (c == '{' || c == '}' || c == ' ' || c == '\t') continue;
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        out += c;
    }
    return out;
}

static bool GuidFromStringA(const char* s, GUID& g) {
    wchar_t wbuf[128];
    if (s == NULL) return false;
    if (MultiByteToWideChar(CP_ACP, 0, s, -1, wbuf, 128) <= 0) return false;
    return IIDFromString(wbuf, &g) == S_OK;
}

static bool ReadRegStringA(HKEY key, const char* valueName, std::string& out) {
    out.clear();
    DWORD type = 0;
    DWORD size = 0;
    if (RegQueryValueExA(key, valueName, NULL, &type, NULL, &size) != ERROR_SUCCESS) return false;
    if (size == 0) return false;
    if (type != REG_SZ && type != REG_EXPAND_SZ) return false;
    std::vector<char> buf(size + 2, 0);
    if (RegQueryValueExA(key, valueName, NULL, &type, (LPBYTE)&buf[0], &size) != ERROR_SUCCESS) return false;
    if (size < buf.size()) buf[size] = 0;
    out.assign(buf.data());
    return !out.empty();
}

static bool ProgIdMapsToClsid(const std::string& progId, const std::string& clsidNorm) {
    std::string path = progId + "\\CLSID";
    HKEY hVal = NULL;
    if (RegOpenKeyExA(HKEY_CLASSES_ROOT, path.c_str(), 0, KEY_READ, &hVal) != ERROR_SUCCESS) return false;
    std::string clsid;
    bool ok = ReadRegStringA(hVal, NULL, clsid) && !clsid.empty()
              && NormalizeGuidText(clsid) == clsidNorm;
    RegCloseKey(hVal);
    return ok;
}

static bool BuildClsidToProgIdMap(std::map<std::string, std::string>& map) {
    map.clear();
    // On Windows XP there is no HKCR\ProgID container: ProgIDs are top-level
    // HKCR subkeys (e.g. HKCR\Matrikon.OPC.Simulation.1\CLSID). Enumerate them.
    DWORD index = 0;
    char subkey[512];
    DWORD cchSubkey = sizeof(subkey);
    LONG er;
    while ((er = RegEnumKeyExA(HKEY_CLASSES_ROOT, index, subkey, &cchSubkey, NULL, NULL, NULL, NULL)) == ERROR_SUCCESS) {
        if (subkey[0] != '.') {
            std::string path = std::string(subkey) + "\\CLSID";
            HKEY hVal = NULL;
            if (RegOpenKeyExA(HKEY_CLASSES_ROOT, path.c_str(), 0, KEY_READ, &hVal) == ERROR_SUCCESS) {
                std::string clsid;
                if (ReadRegStringA(hVal, NULL, clsid) && !clsid.empty()) {
                    map[NormalizeGuidText(clsid)] = subkey;
                }
                RegCloseKey(hVal);
            }
        }
        index++;
        cchSubkey = sizeof(subkey);
    }
    AppendLog("Registry: ProgID entries indexed from HKCR = " + Itos((int)map.size()));
    return !map.empty();
}

static bool MatchOpcCategory(HKEY hCat, std::string& matchedCat) {
    matchedCat.clear();

    // Standard layout: subkeys named by CATID, e.g.
    // HKCR\CLSID\{...}\Implemented Categories\{63D5F432-CFE4-11d1-B2C8-0060083BA1FB}
    DWORD index = 0;
    char subkey[256];
    DWORD cchSubkey = sizeof(subkey);
    LONG er;
    while ((er = RegEnumKeyExA(hCat, index, subkey, &cchSubkey, NULL, NULL, NULL, NULL)) == ERROR_SUCCESS) {
        GUID g;
        if (GuidFromStringA(subkey, g)
            && (GuidEquals(g, CATID_OPCDAServer20) || GuidEquals(g, CATID_OPCDAServer30))) {
            matchedCat = subkey;
            return true;
        }
        index++;
        cchSubkey = sizeof(subkey);
    }

    // Compatibility fallback: CATID stored as a REG_SZ value.
    index = 0;
    char valueName[256];
    DWORD cchValueName = sizeof(valueName);
    DWORD type = 0;
    BYTE data[512];
    DWORD cbData = sizeof(data);
    while ((er = RegEnumValueA(hCat, index, valueName, &cchValueName, NULL, &type,
                               data, &cbData)) == ERROR_SUCCESS) {
        if (type == REG_SZ && cbData > 0) {
            data[cbData - 1] = 0;
            data[sizeof(data) - 1] = 0;
            GUID g;
            if (GuidFromStringA((const char*)data, g)
                && (GuidEquals(g, CATID_OPCDAServer20) || GuidEquals(g, CATID_OPCDAServer30))) {
                matchedCat = (const char*)data;
                return true;
            }
        }
        index++;
        cchValueName = sizeof(valueName);
        type = 0;
        cbData = sizeof(data);
    }
    return false;
}

static std::vector<std::string> EnumerateOpcServersViaRegistry(std::string& source, std::string& err) {
    std::vector<std::string> servers;
    source = "Registry";
    err.clear();

    HKEY hClsid = NULL;
    LONG lr = RegOpenKeyExA(HKEY_CLASSES_ROOT, "CLSID", 0, KEY_READ, &hClsid);
    if (lr != ERROR_SUCCESS) {
        LogHresult("Registry RegOpenKeyEx(HKCR\\CLSID)", HRESULT_FROM_WIN32(lr));
        err = "RegOpenKeyEx(HKCR\\CLSID) failed";
        return servers;
    }
    AppendLog("Registry RegOpenKeyEx(HKCR\\CLSID): OK");

    std::vector<std::pair<std::string, std::string> > catClsids;
    DWORD index = 0;
    char subkey[512];
    DWORD cchSubkey = sizeof(subkey);
    LONG er;
    while ((er = RegEnumKeyExA(hClsid, index, subkey, &cchSubkey, NULL, NULL, NULL, NULL)) == ERROR_SUCCESS) {
        std::string catPath = std::string("CLSID\\") + subkey + "\\Implemented Categories";
        HKEY hCat = NULL;
        if (RegOpenKeyExA(HKEY_CLASSES_ROOT, catPath.c_str(), 0, KEY_READ, &hCat) != ERROR_SUCCESS) {
            index++;
            cchSubkey = sizeof(subkey);
            continue;
        }

        std::string matchedCat;
        if (MatchOpcCategory(hCat, matchedCat)) {
            catClsids.push_back(std::make_pair(std::string(subkey), matchedCat));
        }
        RegCloseKey(hCat);
        index++;
        cchSubkey = sizeof(subkey);
    }
    RegCloseKey(hClsid);
    AppendLog("Registry: CLSID entries with OPC DA category = " + Itos((int)catClsids.size()));

    std::map<std::string, std::string> clsidToProgId;
    bool mapBuilt = false;

    for (size_t i = 0; i < catClsids.size(); ++i) {
        const std::string& clsid = catClsids[i].first;
        std::string clsidNorm = NormalizeGuidText(clsid);
        std::string progId;

        GUID clsidGuid;
        if (GuidFromStringA(clsid.c_str(), clsidGuid)) {
            ProgIdFromClsidFallback(clsidGuid, progId);
        }
        if (progId.empty()) {
            if (!mapBuilt) {
                BuildClsidToProgIdMap(clsidToProgId);
                mapBuilt = true;
            }
            std::map<std::string, std::string>::iterator it = clsidToProgId.find(clsidNorm);
            if (it != clsidToProgId.end()) progId = it->second;
        }
        if (progId.empty()) {
            HKEY hClsidKey = NULL;
            std::string path = std::string("CLSID\\") + clsid;
            if (RegOpenKeyExA(HKEY_CLASSES_ROOT, path.c_str(), 0, KEY_READ, &hClsidKey) == ERROR_SUCCESS) {
                std::string candidate;
                if (ReadRegStringA(hClsidKey, "ProgID", candidate) && ProgIdMapsToClsid(candidate, clsidNorm)) {
                    progId = candidate;
                } else if (ReadRegStringA(hClsidKey, NULL, candidate) && ProgIdMapsToClsid(candidate, clsidNorm)) {
                    progId = candidate;
                }
                RegCloseKey(hClsidKey);
            }
        }

        if (!progId.empty()) {
            AddUniqueProgId(servers, progId);
            AppendLog("Registry: CLSID " + clsid + " [" + catClsids[i].second + "] -> " + progId);
        } else {
            AppendLog("Registry: CLSID " + clsid + " [" + catClsids[i].second + "] -> ProgID not found (skipped)");
        }
    }
    AppendLog("Registry: unique ProgIDs = " + Itos((int)servers.size()));
    if (servers.empty()) AppendLog("Registry: no servers found");
    source = "Registry";
    return servers;
}

static std::vector<std::string> EnumerateOpcServersViaOpcEnum(std::string& source, std::string& err) {
    std::vector<std::string> servers;
    source.clear();
    err.clear();

    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    bool weInitialized = (hr == S_OK || hr == S_FALSE);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        source = "OPCEnum";
        char buf[128];
        sprintf(buf, "CoInitializeEx failed (0x%08lX)", hr);
        err = buf;
        return servers;
    }

    IOPCServerList* pList = NULL;
    hr = CoCreateInstance(CLSID_OpcServerList, NULL, CLSCTX_LOCAL_SERVER | CLSCTX_INPROC_SERVER,
                          IID_IOPCServerList, (void**)&pList);
    if (FAILED(hr)) {
        source = "OPCEnum";
        LogHresult("OPCEnum CoCreateInstance(IOPCServerList)", hr);
        err = "CoCreateInstance(IOPCServerList) failed";
        if (weInitialized) CoUninitialize();
        return servers;
    }
    AppendLog("OPCEnum CoCreateInstance(IOPCServerList): OK");

    bool anyFailed = false;
    CollectEnumCat(pList, CATID_OPCDAServer20, "DA 2.0", servers, anyFailed);
    CollectEnumCat(pList, CATID_OPCDAServer30, "DA 3.0", servers, anyFailed);
    pList->Release();

    source = "OPCEnum";
    if (servers.empty()) {
        if (anyFailed) err = "EnumClassesOfCategories failed";
        else AppendLog("OPCEnum: no servers found");
    }
    if (weInitialized) CoUninitialize();
    return servers;
}

static std::vector<std::string> EnumerateOpcServersViaCatInfo(std::string& source, std::string& err) {
    std::vector<std::string> servers;
    source.clear();
    err.clear();

    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    bool weInitialized = (hr == S_OK || hr == S_FALSE);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        source = "ICatInformation";
        char buf[128];
        sprintf(buf, "CoInitializeEx failed (0x%08lX)", hr);
        err = buf;
        return servers;
    }

    ICatInformation* pCatInfo = NULL;
    hr = CoCreateInstance(CLSID_StdComponentCategoriesMgr, NULL, CLSCTX_LOCAL_SERVER | CLSCTX_INPROC_SERVER,
                          IID_ICatInformation, (void**)&pCatInfo);
    if (FAILED(hr)) {
        source = "ICatInformation";
        LogHresult("ICatInformation CoCreateInstance(ICatInformation)", hr);
        err = "CoCreateInstance(ICatInformation) failed";
        if (weInitialized) CoUninitialize();
        return servers;
    }
    AppendLog("ICatInformation CoCreateInstance(ICatInformation): OK");

    GUID cats[2];
    cats[0] = CATID_OPCDAServer20;
    cats[1] = CATID_OPCDAServer30;

    IEnumGUID* pEnum = NULL;
    hr = pCatInfo->EnumClassesOfCategories(2, cats, 0, NULL, &pEnum);
    if (FAILED(hr)) {
        source = "ICatInformation";
        LogHresult("ICatInformation ICatInformation::EnumClassesOfCategories", hr);
        err = "ICatInformation::EnumClassesOfCategories failed";
        pCatInfo->Release();
        if (weInitialized) CoUninitialize();
        return servers;
    }
    AppendLog("ICatInformation ICatInformation::EnumClassesOfCategories: OK");

    ULONG fetched = 0;
    CLSID clsid;
    ULONG count = 0;
    while (pEnum->Next(1, &clsid, &fetched) == S_OK && fetched == 1) {
        count++;
        std::string progIdA;
        if (ProgIdFromClsidFallback(clsid, progIdA)) {
            AddUniqueProgId(servers, progIdA);
        }
    }
    pEnum->Release();
    pCatInfo->Release();
    AppendLog("ICatInformation: CLSID enumerated = " + Itos((int)count) + ", unique ProgIDs = " + Itos((int)servers.size()));

    source = "ICatInformation";
    if (servers.empty()) AppendLog("ICatInformation: no servers found");
    if (weInitialized) CoUninitialize();
    return servers;
}

static std::vector<std::string> EnumerateOpcServers(std::string& source, std::string& err) {
    std::vector<std::string> servers;
    std::string source1, err1, source2, err2, source3, err3;

    servers = EnumerateOpcServersViaOpcEnum(source1, err1);
    if (!servers.empty()) {
        source = source1;
        err.clear();
        return servers;
    }

    servers = EnumerateOpcServersViaCatInfo(source2, err2);
    if (!servers.empty()) {
        source = source2;
        err.clear();
        return servers;
    }

    servers = EnumerateOpcServersViaRegistry(source3, err3);
    if (!servers.empty()) {
        source = source3;
        err.clear();
        return servers;
    }

    std::string details;
    if (!err1.empty()) details = err1;
    if (!err2.empty()) details = details.empty() ? err2 : (details + "; fallback: " + err2);
    if (!err3.empty()) details = details.empty() ? err3 : (details + "; fallback: " + err3);
    if (!details.empty()) {
        err = details;
        source = source3.empty() ? (source2.empty() ? source1 : source2) : source3;
    } else {
        err.clear();
        source = "Registry";
    }
    return servers;
}

static std::string GetOpcComboText() {
    std::string text;
    if (!g_hOpcCombo) return text;
    int len = GetWindowTextLengthA(g_hOpcCombo);
    if (len <= 0) return text;
    std::vector<char> buf(len + 1, 0);
    GetWindowTextA(g_hOpcCombo, &buf[0], len + 1);
    text = &buf[0];
    return text;
}

static void SetOpcComboText(const std::string& text) {
    if (g_hOpcCombo) SetWindowTextA(g_hOpcCombo, text.c_str());
}

static void OnOpcServerSelected() {
    if (!g_hOpcCombo) return;
    int sel = (int)SendMessageA(g_hOpcCombo, CB_GETCURSEL, 0, 0);
    if (sel == CB_ERR) return;
    int len = (int)SendMessageA(g_hOpcCombo, CB_GETLBTEXTLEN, (WPARAM)sel, 0);
    if (len < 0) return;
    std::vector<char> buf(len + 1, 0);
    SendMessageA(g_hOpcCombo, CB_GETLBTEXT, (WPARAM)sel, (LPARAM)&buf[0]);
    std::string progId = &buf[0];
    if (progId.empty()) return;
    SetOpcComboText(progId);
    g_cfg.opc_prog_id = progId;
    ResetBrowseCaches();
    AppendLog("OPC server selected: " + progId);
}

static void PopulateOpcServers() {
    if (!g_hListBtn || !g_hOpcCombo) return;

    // Block button during request
    EnableWindow(g_hListBtn, FALSE);

    std::string manual = GetOpcComboText();

    std::string source;
    std::string err;
    std::vector<std::string> servers = EnumerateOpcServers(source, err);

    // Re-enable button in all cases
    EnableWindow(g_hListBtn, TRUE);

    // Refresh the dropdown; all found unique ProgIDs are added while the
    // control remains editable (CBS_DROPDOWN) for manual input.
    SendMessageA(g_hOpcCombo, CB_RESETCONTENT, 0, 0);

    if (!servers.empty()) {
        int selectedIndex = 0;
        bool currentIsValid = false;
        std::string all;
        for (size_t i = 0; i < servers.size(); ++i) {
            SendMessageA(g_hOpcCombo, CB_ADDSTRING, 0, (LPARAM)servers[i].c_str());
            if (!all.empty()) all += ", ";
            all += servers[i];
        }
        for (size_t i = 0; i < servers.size(); ++i) {
            if (ProgIdEquals(servers[i], manual)) {
                selectedIndex = (int)i;
                currentIsValid = true;
                break;
            }
        }
        SendMessageA(g_hOpcCombo, CB_SETCURSEL, (WPARAM)selectedIndex, 0);
        SetOpcComboText(servers[selectedIndex]);
        if (!ProgIdEquals(g_cfg.opc_prog_id, servers[selectedIndex]))
            ResetBrowseCaches();
        g_cfg.opc_prog_id = servers[selectedIndex];
        AppendLog("OPC servers via " + source + ": " + Itos((int)servers.size()) + " ProgID(s) found");
        AppendLog("OPC servers list: " + all);
        if (currentIsValid) {
            AppendLog("Current ProgID kept: " + servers[selectedIndex]);
        } else {
            AppendLog("First ProgID selected: " + servers[selectedIndex]);
            if (!manual.empty()) AppendLog("Manual ProgID '" + manual + "' not in list (replaced)");
        }
    } else {
        // Do not overwrite manual input when discovery returns nothing.
        SendMessageA(g_hOpcCombo, CB_SETCURSEL, (WPARAM)-1, 0);
        SetOpcComboText(manual);
        g_cfg.opc_prog_id = manual;
        if (!err.empty()) {
            AppendLog("No OPC DA servers found. " + err);
        } else {
            AppendLog("No OPC DA servers found via OPCEnum, ICatInformation and Registry (all returned an empty list)");
        }
        AppendLog("Manual input preserved (not overwritten): " + manual);
        MessageBoxA(g_hwnd, "No OPC DA servers found. Enter the ProgID manually.",
            "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONINFORMATION);
    }
}

static void PopulateComPorts() {
    if (!g_hComCombo) return;
    SendMessageA(g_hComCombo, CB_RESETCONTENT, 0, 0);
    std::vector<std::string> ports = EnumerateComPorts();
    for (size_t i = 0; i < ports.size(); ++i)
        SendMessageA(g_hComCombo, CB_ADDSTRING, 0, (LPARAM)ports[i].c_str());
    if (ports.empty())
        SendMessageA(g_hComCombo, CB_ADDSTRING, 0, (LPARAM)"COM1");
}

static std::string TrimText(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static bool ParseIntStrict(const std::string& s, int& out) {
    std::string v = TrimText(s);
    if (v.empty()) return false;
    char* end = NULL;
    long n = strtol(v.c_str(), &end, 10);
    if (end == v.c_str() || !end || *end != '\0') return false;
    if (n < -2147483647L || n > 2147483647L) return false;
    out = (int)n;
    return true;
}

static bool ParseDoubleStrict(const std::string& s, double& out) {
    std::string v = TrimText(s);
    if (v.empty()) return false;
    char* end = NULL;
    out = strtod(v.c_str(), &end);
    if (end == v.c_str() || !end || *end != '\0') return false;
    if (out != out) return false; // reject NaN
    return true;
}

static std::string GetControlTextString(HWND parent, int id) {
    HWND c = GetDlgItem(parent, id);
    if (!c) return "";
    int len = GetWindowTextLengthA(c);
    if (len <= 0) return "";
    std::vector<char> buf((size_t)len + 1, 0);
    GetWindowTextA(c, &buf[0], len + 1);
    buf[(size_t)len] = '\0';
    return std::string(&buf[0]);
}

static void SelectComboText(HWND combo, const std::string& text, int fallbackIndex) {
    if (!combo) return;
    int sel = (int)SendMessageA(combo, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)text.c_str());
    if (sel == CB_ERR) sel = fallbackIndex;
    SendMessageA(combo, CB_SETCURSEL, (WPARAM)sel, 0);
}

static void SetListCellText(HWND list, int row, int col, const char* text) {
    if (!list) return;
    LVITEM item;
    memset(&item, 0, sizeof(item));
    item.mask = LVIF_TEXT;
    item.iItem = row;
    item.iSubItem = col;
    item.pszText = (LPSTR)(text ? text : "");
    SendMessageA(list, LVM_SETITEM, 0, (LPARAM)&item);
}

static std::string GetListCellText(HWND list, int row, int col) {
    if (!list) return "";
    char buf[1024];
    memset(buf, 0, sizeof(buf));
    LVITEM item;
    memset(&item, 0, sizeof(item));
    item.mask = LVIF_TEXT;
    item.iItem = row;
    item.iSubItem = col;
    item.pszText = buf;
    item.cchTextMax = (int)sizeof(buf);
    SendMessageA(list, LVM_GETITEMTEXT, (WPARAM)row, (LPARAM)&item);
    buf[sizeof(buf) - 1] = '\0';
    return std::string(buf);
}

// ---------------------------------------------------------------------------
// Live OPC/Modbus value columns (0 OPC Value, 1 Quality/Status,
// 2 Protection, 3 Modbus Value). These are display-only: the GUI never writes
// Modbus registers, it only polls OPC and reports the effective mapped value.
// ---------------------------------------------------------------------------
#include <cmath>

static std::string QualityTextLocal(unsigned long q) {
    if (q == OPC_QUALITY_GOOD) return "GOOD";
    if ((q & OPC_QUALITY_BAD) != 0) return "BAD";
    if ((q & OPC_QUALITY_UNCERTAIN) != 0) return "UNCERTAIN";
    char buf[64];
    sprintf(buf, "QUALITY=0x%08lX", (unsigned long)q);
    return buf;
}

static std::string FormatNumberByType(double v, const std::string& type) {
    if (!std::isfinite(v)) v = 0.0;
    std::string t = type;
    for (size_t i = 0; i < t.size(); ++i)
        if (t[i] >= 'A' && t[i] <= 'Z') t[i] = (char)(t[i] - 'A' + 'a');
    char buf[96];
    if (t == "bool") sprintf(buf, "%d", (v != 0.0) ? 1 : 0);
    else if (t == "16-bit" || t == "32-bit") sprintf(buf, "%.0f", v);
    else sprintf(buf, "%.6g", v);
    return buf;
}

static std::string FormatOpcTimestamp(const FILETIME& ft, bool have) {
    if (!have) return "no timestamp";
    FILETIME local;
    if (!FileTimeToLocalFileTime(&ft, &local)) return "bad timestamp";
    SYSTEMTIME st;
    if (!FileTimeToSystemTime(&local, &st)) return "bad timestamp";
    char buf[64];
    sprintf(buf, "%04u-%02u-%02u %02u:%02u:%02u",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

static std::string BuildStatusText(const OpcTagState& st, DWORD nowTick, int pollMs) {
    if (!st.hasValue) return "STALE";
    DWORD limit = (pollMs > 0 ? (DWORD)(pollMs * 3) : 3000u);
    if ((nowTick - st.tick) > limit) {
        std::string s = "STALE (last ";
        s += QualityTextLocal(st.quality);
        s += ")";
        return s;
    }
    std::string s = QualityTextLocal(st.quality);
    s += " " + FormatOpcTimestamp(st.timestamp, st.haveTimestamp);
    if (st.errorCode != S_OK) {
        char buf[64];
        sprintf(buf, " error=0x%08lX", (unsigned long)st.errorCode);
        s += buf;
    }
    return s;
}

static std::string BuildProtectionText(const OpcTagState& st,
                                       const std::string& faultMode) {
    if (!st.hasValue) return "—";
    if (st.protection.empty()) return "OK";
    std::string target;
    if (faultMode == "zero") target = "zero";
    else if (faultMode == "hold_last") target = "hold_last";
    else target = "fault_value"; // above_max / fault_value
    if (st.protection == "INVALID_FAULT_VALUE") return "Invalid fault_value -> 0";
    if (st.protection == "BAD" || st.protection == "UNCERTAIN")
        return st.protection + " -> " + target;
    if (st.protection == "above_max")
        return ">Max -> " + target;
    return st.protection + " -> " + target;
}

static std::vector<std::string> g_liveCache; // row*4 + column, invalidated on resize

static void ResetLiveColumns() {
    if (!g_hTagList) { g_liveCache.clear(); return; }
    int rows = (int)SendMessageA(g_hTagList, LVM_GETITEMCOUNT, 0, 0);
    g_liveCache.clear();
    g_liveCache.assign((size_t)(rows > 0 ? rows : 0) * 4, "");
    for (int r = 0; r < rows; ++r) {
        SetListCellText(g_hTagList, r, 11, "—");
        SetListCellText(g_hTagList, r, 12, "NOT MONITORED");
        SetListCellText(g_hTagList, r, 13, "—");
        SetListCellText(g_hTagList, r, 14, "—");
    }
}

static void RefreshLiveColumns() {
    if (!g_hTagList) return;
    int rows = (int)SendMessageA(g_hTagList, LVM_GETITEMCOUNT, 0, 0);
    if (rows <= 0) { g_liveCache.clear(); return; }

    if (!g_monitoring || !g_opc) {
        ResetLiveColumns();
        return;
    }

    std::vector<OpcTagState> states;
    g_opc->getTagStates(states);
    std::map<std::string, const OpcTagState*> byItem;
    for (size_t i = 0; i < states.size(); ++i) byItem[states[i].opcItem] = &states[i];

    if (g_liveCache.size() != (size_t)rows * 4)
        g_liveCache.assign((size_t)rows * 4, "");

    DWORD now = GetTickCount();
    int pollMs = g_cfg.poll_interval_ms > 0 ? g_cfg.poll_interval_ms : 1000;
    for (int row = 0; row < rows; ++row) {
        std::string opcItem = GetListCellText(g_hTagList, row, 8);
        std::string type = GetListCellText(g_hTagList, row, 1);
        std::string mode = GetListCellText(g_hTagList, row, 6);
        bool enabled = (TrimText(GetListCellText(g_hTagList, row, 10)) == "1");
        std::string vals[4];
        if (!enabled) {
            vals[0] = "—";
            vals[1] = "DISABLED";
            vals[2] = "—";
            vals[3] = "—";
        } else {
            std::map<std::string, const OpcTagState*>::iterator it = byItem.find(opcItem);
            if (it == byItem.end()) {
                vals[0] = "—";
                vals[1] = "STALE";
                vals[2] = "—";
                vals[3] = "—";
            } else {
                const OpcTagState& st = *it->second;
                vals[0] = FormatNumberByType(st.value, type);
                vals[1] = BuildStatusText(st, now, pollMs);
                vals[2] = BuildProtectionText(st, mode);
                vals[3] = FormatNumberByType(st.effective, type);
            }
        }
        for (int col = 0; col < 4; ++col) {
            size_t idx = (size_t)row * 4 + (size_t)col;
            if (g_liveCache[idx] != vals[col]) {
                SetListCellText(g_hTagList, row, 11 + col, vals[col].c_str());
                g_liveCache[idx] = vals[col];
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Live monitoring: OPC DA polling thread + display-only RegisterMap.
// The GUI never writes Modbus registers; OpcClient::applyValue only updates the
// in-memory map and the per-item snapshot used by the live table columns.
// BuildRegisterMapFromTags() lives in register_map.cpp and validates bounds
// and collisions strictly per data area.
// ---------------------------------------------------------------------------
static bool StartMonitoring(bool showErrors);

static void StopMonitoring() {
    if (!g_monitoring && !g_opc) return;
    if (g_opc) {
        g_opc->stopThread();
        delete g_opc;
        g_opc = NULL;
    }
    g_monitoring = false;
    g_monitorProgId.clear();
    if (g_hwnd) KillTimer(g_hwnd, IDC_MONITOR_TIMER);
    if (g_hMonitorBtn) SetWindowTextA(g_hMonitorBtn, "Start monitoring");
    ResetLiveColumns();
    AppendLog("Monitoring stopped.");
}

static bool StartMonitoring(bool showErrors) {
    CollectConfigFromControls(g_cfg);
    if (g_monitoring) StopMonitoring();

    if (g_cfg.opc_prog_id.empty()) {
        if (showErrors) {
            AppendLog("Monitoring not started: OPC ProgID is empty.");
            MessageBoxA(g_hwnd, "OPC DA Server ProgID is empty. Select or enter a server first.",
                "Monitoring", MB_OK | MB_ICONINFORMATION);
        }
        return false;
    }

    std::string err;
    if (!ValidateTagMappings(g_cfg.tags, err)) {
        AppendLog("Monitoring not started: tag validation failed: " + err);
        if (showErrors) MessageBoxA(g_hwnd, ("Tag validation failed:\n" + err).c_str(),
            "Monitoring", MB_OK | MB_ICONERROR);
        return false;
    }
    if (!BuildRegisterMapFromTags(g_cfg.tags, g_rm, err)) {
        AppendLog("Monitoring not started: " + err);
        if (showErrors) MessageBoxA(g_hwnd, ("Cannot build register map:\n" + err).c_str(),
            "Monitoring", MB_OK | MB_ICONERROR);
        return false;
    }

    if (g_opc) {
        delete g_opc;
        g_opc = NULL;
    }
    g_opc = new OpcClient(g_rm);
    if (!g_opc) return false;

    std::string cerr;
    if (!g_opc->connect(g_cfg.opc_prog_id, cerr)) {
        delete g_opc;
        g_opc = NULL;
        AppendLog("Monitoring not started: " + cerr);
        if (showErrors) MessageBoxA(g_hwnd, ("Cannot connect to OPC server:\n" + cerr).c_str(),
            "Monitoring", MB_OK | MB_ICONERROR);
        return false;
    }

    int added = 0;
    for (size_t i = 0; i < g_cfg.tags.size(); ++i) {
        const TagMapping& t = g_cfg.tags[i];
        if (!t.enabled) continue;
        std::string tagErr;
        if (!g_opc->addTag(t.opc_item, t.opc_item, tagErr)) {
            AppendLog("Monitoring not started: cannot add tag '" + t.opc_item + "': " + tagErr);
            delete g_opc;
            g_opc = NULL;
            if (showErrors)
                MessageBoxA(g_hwnd, ("Cannot add OPC tag:\n" + tagErr).c_str(),
                    "Monitoring", MB_OK | MB_ICONERROR);
            return false;
        }
        added++;
    }

    g_opc->setPollInterval(g_cfg.poll_interval_ms > 0 ? (unsigned int)g_cfg.poll_interval_ms : 1000u);
    g_opc->startThread();

    g_monitoring = true;
    g_monitorProgId = g_cfg.opc_prog_id;
    if (g_hwnd) SetTimer(g_hwnd, IDC_MONITOR_TIMER, 250, NULL);
    if (g_hMonitorBtn) SetWindowTextA(g_hMonitorBtn, "Stop monitoring");

    AppendLog("Monitoring started: server " + g_cfg.opc_prog_id + ", " + Itos(added) +
              " tag(s), poll " + Itos(g_cfg.poll_interval_ms > 0 ? g_cfg.poll_interval_ms : 1000) +
              " ms, live columns enabled.");
    RefreshLiveColumns();
    return true;
}

static void OnToggleMonitoring() {
    if (!g_hwnd) return;
    if (g_monitoring) {
        StopMonitoring();
        return;
    }
    if (!StartMonitoring(true))
        AppendLog("Monitoring not started. Check the OPC ProgID and tag table.");
}

static void ReadTagsFromListView(std::vector<TagMapping>& out);
static bool InsertTagRow(const TagMapping& t, bool makeVisible);

static void RestartMonitoringIfActive() {
    if (!g_monitoring) return;
    std::vector<TagMapping> rowsBefore;
    ReadTagsFromListView(rowsBefore);
    AppendLog("Tag list changed: rebuilding and restarting monitoring...");
    StopMonitoring();
    bool started = StartMonitoring(false);
    // Monitoring restart must never erase or hide table rows. If the row
    // count changed unexpectedly, restore the rows that were in the table.
    if (g_hTagList) {
        int after = (int)SendMessageA(g_hTagList, LVM_GETITEMCOUNT, 0, 0);
        if (after != (int)rowsBefore.size()) {
            AppendLog("Monitoring restart: tag table row count changed; restoring rows.");
            SendMessageA(g_hTagList, LVM_DELETEALLITEMS, 0, 0);
            for (size_t i = 0; i < rowsBefore.size(); ++i)
                InsertTagRow(rowsBefore[i], false);
            ResetLiveColumns();
        }
        InvalidateRect(g_hTagList, NULL, TRUE);
    }
    if (!started) {
        AppendLog("Monitoring restart failed; monitoring is stopped.");
        if (g_hMonitorBtn) SetWindowTextA(g_hMonitorBtn, "Start monitoring");
    }
}

// Column index layout used by the Tags SysListView32 (keep in sync with
// CreateControls, SetTagRow and ReadTagsFromListView):
//   0 Address, 1 Type, 2 Area, 3 Regs, 4 RO, 5 Max, 6 Fault mode,
//   7 Fault value, 8 OPC Item, 9 Description, 10 En.
static std::string TagSpanText(const std::string& type) {
    int span = 0;
    if (!IsKnownMappingType(type, span)) return "?";
    char buf[16];
    sprintf(buf, "%d", span);
    return buf;
}

static std::string TagRangeText(int address, int span) {
    char buf[64];
    if (span <= 0) return "(unknown)";
    sprintf(buf, "[%d..%d]", address, address + span - 1);
    return buf;
}

static void SetTagRow(int row, const TagMapping& t) {
    if (!g_hTagList || row < 0) return;
    char addr[32];
    sprintf(addr, "%d", t.address);
    SetListCellText(g_hTagList, row, 0, addr);
    SetListCellText(g_hTagList, row, 1, t.type.c_str());
    SetListCellText(g_hTagList, row, 2, EffectiveTagArea(t.area).c_str());
    SetListCellText(g_hTagList, row, 3, TagSpanText(t.type).c_str());
    SetListCellText(g_hTagList, row, 4, t.readonly ? "1" : "0");
    SetListCellText(g_hTagList, row, 5, t.max_limit.c_str());
    SetListCellText(g_hTagList, row, 6, t.fault_mode.c_str());
    SetListCellText(g_hTagList, row, 7, t.fault_value.c_str());
    SetListCellText(g_hTagList, row, 8, t.opc_item.c_str());
    SetListCellText(g_hTagList, row, 9, t.description.c_str());
    SetListCellText(g_hTagList, row, 10, t.enabled ? "1" : "0");
}

static void FocusTagRow(int row) {
    if (!g_hTagList || row < 0) return;
    int count = (int)SendMessageA(g_hTagList, LVM_GETITEMCOUNT, 0, 0);
    LVITEM lv;
    memset(&lv, 0, sizeof(lv));
    lv.stateMask = LVIS_SELECTED | LVIS_FOCUSED;
    lv.state = 0;
    for (int i = 0; i < count; ++i)
        SendMessageA(g_hTagList, LVM_SETITEMSTATE, (WPARAM)i, (LPARAM)&lv);
    lv.state = LVIS_SELECTED | LVIS_FOCUSED;
    SendMessageA(g_hTagList, LVM_SETITEMSTATE, (WPARAM)row, (LPARAM)&lv);
    SendMessageA(g_hTagList, LVM_ENSUREVISIBLE, (WPARAM)row, FALSE);
    SendMessageA(g_hTagList, LVM_UPDATE, (WPARAM)row, 0);
    InvalidateRect(g_hTagList, NULL, TRUE);
}

static bool InsertTagRow(const TagMapping& t, bool makeVisible) {
    if (!g_hTagList) return false;
    int idx = (int)SendMessageA(g_hTagList, LVM_GETITEMCOUNT, 0, 0);
    LVITEM item;
    memset(&item, 0, sizeof(item));
    item.mask = LVIF_TEXT;
    item.iItem = idx;
    item.iSubItem = 0;
    char addr[32];
    sprintf(addr, "%d", t.address);
    item.pszText = addr;
    int row = (int)SendMessageA(g_hTagList, LVM_INSERTITEM, 0, (LPARAM)&item);
    if (row < 0) return false;
    // Use the index returned by the list (important if styles ever change).
    SetTagRow(row, t);
    SetListCellText(g_hTagList, row, 11, "—");
    SetListCellText(g_hTagList, row, 12, "NOT MONITORED");
    SetListCellText(g_hTagList, row, 13, "—");
    SetListCellText(g_hTagList, row, 14, "—");
    if (makeVisible) FocusTagRow(row);
    return true;
}

static bool AddTagRow(const TagMapping& t) {
    return InsertTagRow(t, true);
}

static void LoadTagsToListView(const AppConfig& cfg) {
    if (!g_hTagList) return;
    SendMessageA(g_hTagList, LVM_DELETEALLITEMS, 0, 0);
    for (size_t i = 0; i < cfg.tags.size(); ++i) {
        TagMapping t = cfg.tags[i];
        InsertTagRow(t, false);
    }
    ResetLiveColumns();
}

// Read every cell from the Tags list with properly sized, zeroed buffers.
// Missing/unparseable address cells become -1 so validation reports the row
// instead of silently turning garbage into address 0.
static void ReadTagsFromListView(std::vector<TagMapping>& out) {
    out.clear();
    if (!g_hTagList) return;
    int count = (int)SendMessageA(g_hTagList, LVM_GETITEMCOUNT, 0, 0);
    if (count > 0) out.reserve((size_t)count);
    for (int i = 0; i < count; ++i) {
        TagMapping t;
        if (!ParseIntStrict(GetListCellText(g_hTagList, i, 0), t.address)) {
            t.address = -1;
        }
        t.type = TrimText(GetListCellText(g_hTagList, i, 1));
        std::string rawArea = TrimText(GetListCellText(g_hTagList, i, 2));
        std::string normArea = NormalizeTagArea(rawArea);
        t.area = normArea.empty() ? rawArea : normArea;
        // Column 3 is the derived Regs/Span display.
        t.readonly = (TrimText(GetListCellText(g_hTagList, i, 4)) == "1");
        t.max_limit = TrimText(GetListCellText(g_hTagList, i, 5));
        t.fault_mode = TrimText(GetListCellText(g_hTagList, i, 6));
        t.fault_value = TrimText(GetListCellText(g_hTagList, i, 7));
        t.opc_item = GetListCellText(g_hTagList, i, 8);
        t.description = GetListCellText(g_hTagList, i, 9);
        t.enabled = (TrimText(GetListCellText(g_hTagList, i, 10)) == "1");
        out.push_back(t);
    }
}

static int FindFreeAddressForNew(const std::vector<TagMapping>& rows, int span,
                                 const std::string& area) {
    std::string targetArea = NormalizeTagArea(area);
    if (targetArea.empty()) targetArea = "HR";
    std::vector<unsigned char> occupied(65536, 0);
    for (size_t i = 0; i < rows.size(); ++i) {
        if (EffectiveTagArea(rows[i].area) != targetArea) continue;
        int s = 0;
        if (!IsKnownMappingType(rows[i].type, s)) s = 1;
        if (rows[i].address < 0) continue;
        for (int j = 0; j < s; ++j) {
            if (rows[i].address + j >= 0 && rows[i].address + j < 65536) {
                occupied[rows[i].address + j] = 1;
            }
        }
    }
    int limit = 65536 - span;
    if (limit < 0) return 0;
    for (int a = 0; a <= limit; ++a) {
        bool free = true;
        for (int j = 0; j < span; ++j) {
            if (occupied[a + j]) { free = false; break; }
        }
        if (free) return a;
    }
    return 0;
}

struct TagDialogState {
    TagMapping tag;
    bool ok;
    int editIndex; // -1 for a new row, otherwise the row being edited

    TagDialogState() : ok(false), editIndex(-1) {}
};

static TagDialogState g_tagDlg;
static HWND g_tagDlgHwnd = NULL;

static void SetTagDialogError(HWND hwnd, const std::string& err) {
    HWND e = GetDlgItem(hwnd, 3011);
    if (e) {
        SetWindowTextA(e, err.c_str());
        InvalidateRect(e, NULL, TRUE);
    }
    AppendLog("Tag validation failed: " + err);
}

// Live hint/validation near Address/Type/Area. Does not write to the log
// unless logError is true (explicit OK click), to avoid log spam while typing.
static void UpdateTagDialogHint(HWND hwnd, bool logError) {
    if (!hwnd) return;
    std::string addrText = TrimText(GetControlTextString(hwnd, 3001));
    std::string type = TrimText(GetControlTextString(hwnd, 3002));
    std::string areaText = TrimText(GetControlTextString(hwnd, 3014));
    std::string areaNorm = NormalizeTagArea(areaText);
    std::string areaDisplay = areaNorm.empty()
        ? (areaText.empty() ? std::string("HR") : areaText)
        : areaNorm;

    int address = 0;
    bool addrOk = ParseIntStrict(addrText, address);
    int span = 0;
    bool typeOk = IsKnownMappingType(type, span);

    std::string hint = "Area: " + areaDisplay + " | Regs: " + (typeOk ? Itos(span) : "?");
    if (addrOk && typeOk) hint += " | Range: " + TagRangeText(address, span);
    else if (!addrOk) hint += " | Range: (enter numeric address 0..65535)";
    else hint += " | Range: (unknown type)";
    HWND hHint = GetDlgItem(hwnd, 3013);
    if (hHint) SetWindowTextA(hHint, hint.c_str());

    std::string err;
    if (!addrOk) {
        err = "Address must be a whole number in range 0..65535.";
    } else if (!typeOk) {
        err = "Unsupported type '" + type + "' (allowed: BOOL, 16-bit, 32-bit, FLOAT, 64-bit, DOUBLE).";
    } else if (areaNorm.empty()) {
        err = "Unsupported data area '" + areaText + "' (allowed: HR, IR, Coil, Discrete).";
    } else {
        TagMapping cand;
        cand.address = address;
        cand.type = type;
        cand.area = areaNorm;
        cand.fault_mode = "hold_last";
        std::vector<TagMapping> rows;
        ReadTagsFromListView(rows);
        if (!ValidateTagMappingEdit(rows, g_tagDlg.editIndex, cand, err)) {
            // err contains the clear reason from tag_validate
        }
    }
    HWND hErr = GetDlgItem(hwnd, 3011);
    if (hErr) {
        SetWindowTextA(hErr, err.c_str());
        InvalidateRect(hErr, NULL, TRUE);
    }
    if (logError && !err.empty()) {
        AppendLog("Tag validation failed: " + err);
    }
}

static LRESULT CALLBACK TagDialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HWND c;
            CreateWindowExA(0, "STATIC", "Address:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 12, 70, 20, hwnd, NULL, g_hInst, NULL);
            CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                85, 10, 80, 22, hwnd, (HMENU)3001, g_hInst, NULL);
            CreateWindowExA(0, "STATIC", "Type:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                180, 12, 40, 20, hwnd, NULL, g_hInst, NULL);
            c = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                225, 8, 115, 200, hwnd, (HMENU)3002, g_hInst, NULL);
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"BOOL");
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"16-bit");
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"32-bit");
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"FLOAT");
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"64-bit");
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"DOUBLE");
            SendMessageA(c, CB_SETCURSEL, 1, 0);
            CreateWindowExA(0, "STATIC", "Area:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                355, 12, 40, 20, hwnd, NULL, g_hInst, NULL);
            c = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                400, 8, 120, 200, hwnd, (HMENU)3014, g_hInst, NULL);
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"HR");
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"IR");
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"Coil");
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"Discrete");
            SendMessageA(c, CB_SETCURSEL, 0, 0);

            CreateWindowExA(0, "STATIC", "", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
                10, 38, 520, 20, hwnd, (HMENU)3013, g_hInst, NULL);

            CreateWindowExA(0, "STATIC", "OPC Item:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 68, 90, 20, hwnd, NULL, g_hInst, NULL);
            CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                100, 66, 430, 22, hwnd, (HMENU)3003, g_hInst, NULL);

            CreateWindowExA(0, "STATIC", "Description:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 102, 90, 20, hwnd, NULL, g_hInst, NULL);
            CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                100, 100, 430, 22, hwnd, (HMENU)3012, g_hInst, NULL);

            CreateWindowExA(0, "STATIC", "Max:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 136, 60, 20, hwnd, NULL, g_hInst, NULL);
            CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                100, 134, 100, 22, hwnd, (HMENU)3004, g_hInst, NULL);
            CreateWindowExA(0, "STATIC", "Fault value:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                220, 136, 110, 20, hwnd, NULL, g_hInst, NULL);
            CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                340, 134, 120, 22, hwnd, (HMENU)3005, g_hInst, NULL);

            CreateWindowExA(0, "STATIC", "Fault mode:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 170, 100, 20, hwnd, NULL, g_hInst, NULL);
            c = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                120, 168, 160, 200, hwnd, (HMENU)3006, g_hInst, NULL);
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"above_max");
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"hold_last");
            SendMessageA(c, CB_SETCURSEL, 0, 0);

            c = CreateWindowExA(0, "BUTTON", "Read-only", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                10, 204, 120, 24, hwnd, (HMENU)3007, g_hInst, NULL);
            (void)c;
            c = CreateWindowExA(0, "BUTTON", "Enabled", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                160, 204, 120, 24, hwnd, (HMENU)3008, g_hInst, NULL);
            SendMessageA(c, BM_SETCHECK, BST_CHECKED, 0);
            (void)c;

            CreateWindowExA(0, "STATIC", "", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
                10, 238, 520, 54, hwnd, (HMENU)3011, g_hInst, NULL);

            CreateWindowExA(0, "BUTTON", "OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                355, 306, 80, 28, hwnd, (HMENU)3009, g_hInst, NULL);
            CreateWindowExA(0, "BUTTON", "Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                445, 306, 80, 28, hwnd, (HMENU)3010, g_hInst, NULL);

            // Populate controls from the initial tag (new defaults or row being edited).
            SetWindowTextA(GetDlgItem(hwnd, 3001), Itos(g_tagDlg.tag.address).c_str());
            SelectComboText(GetDlgItem(hwnd, 3002), g_tagDlg.tag.type, 1);
            SelectComboText(GetDlgItem(hwnd, 3014), EffectiveTagArea(g_tagDlg.tag.area), 0);
            SetWindowTextA(GetDlgItem(hwnd, 3003), g_tagDlg.tag.opc_item.c_str());
            SetWindowTextA(GetDlgItem(hwnd, 3012), g_tagDlg.tag.description.c_str());
            SetWindowTextA(GetDlgItem(hwnd, 3004), g_tagDlg.tag.max_limit.c_str());
            SetWindowTextA(GetDlgItem(hwnd, 3005), g_tagDlg.tag.fault_value.c_str());
            SelectComboText(GetDlgItem(hwnd, 3006), g_tagDlg.tag.fault_mode, 0);
            SendMessageA(GetDlgItem(hwnd, 3007), BM_SETCHECK,
                g_tagDlg.tag.readonly ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageA(GetDlgItem(hwnd, 3008), BM_SETCHECK,
                g_tagDlg.tag.enabled ? BST_CHECKED : BST_UNCHECKED, 0);
            SetWindowTextA(GetDlgItem(hwnd, 3011), "");
            UpdateTagDialogHint(hwnd, false);
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wp;
            HWND ctl = (HWND)lp;
            if (ctl && GetDlgCtrlID(ctl) == 3011) {
                SetTextColor(hdc, RGB(192, 0, 0));
                SetBkMode(hdc, TRANSPARENT);
                return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
            }
            break;
        }
        case WM_COMMAND: {
            WORD cmdId = LOWORD(wp);
            WORD cmdCode = HIWORD(wp);
            if (cmdId == 3001 && cmdCode == EN_CHANGE) {
                UpdateTagDialogHint(hwnd, false);
                return 0;
            }
            if ((cmdId == 3002 || cmdId == 3014) && cmdCode == CBN_SELCHANGE) {
                UpdateTagDialogHint(hwnd, false);
                return 0;
            }
            if (cmdId == 3009) { // OK
                TagMapping t;
                std::string err;

                std::string addrText = TrimText(GetControlTextString(hwnd, 3001));
                if (!ParseIntStrict(addrText, t.address)) {
                    SetTagDialogError(hwnd, "Address must be a whole number in range 0..65535 (got '" + addrText + "').");
                    SetFocus(GetDlgItem(hwnd, 3001));
                    return 0;
                }

                t.type = TrimText(GetControlTextString(hwnd, 3002));
                int span = 0;
                if (!IsKnownMappingType(t.type, span)) {
                    SetTagDialogError(hwnd, "Unsupported type '" + t.type + "' (allowed: BOOL, 16-bit, 32-bit, FLOAT, 64-bit, DOUBLE).");
                    return 0;
                }

                std::string areaText = TrimText(GetControlTextString(hwnd, 3014));
                std::string areaNorm = NormalizeTagArea(areaText);
                if (areaNorm.empty()) {
                    SetTagDialogError(hwnd, "Unsupported data area '" + areaText +
                        "' (allowed: HR, IR, Coil, Discrete).");
                    return 0;
                }
                t.area = areaNorm;

                t.opc_item = TrimText(GetControlTextString(hwnd, 3003));
                if (t.opc_item.empty()) {
                    SetTagDialogError(hwnd, "OPC Item must not be empty.");
                    SetFocus(GetDlgItem(hwnd, 3003));
                    return 0;
                }
                t.description = GetControlTextString(hwnd, 3012);

                std::string maxText = TrimText(GetControlTextString(hwnd, 3004));
                double maxVal = 0.0;
                if (!ParseDoubleStrict(maxText, maxVal)) {
                    SetTagDialogError(hwnd, "Max must be a number (got '" + maxText + "').");
                    SetFocus(GetDlgItem(hwnd, 3004));
                    return 0;
                }
                t.max_limit = maxText;

                std::string faultText = TrimText(GetControlTextString(hwnd, 3005));
                double faultVal = 0.0;
                if (!ParseDoubleStrict(faultText, faultVal)) {
                    SetTagDialogError(hwnd, "Fault value must be a number (got '" + faultText + "').");
                    SetFocus(GetDlgItem(hwnd, 3005));
                    return 0;
                }
                t.fault_value = faultText;

                t.fault_mode = TrimText(GetControlTextString(hwnd, 3006));
                t.readonly = (SendMessageA(GetDlgItem(hwnd, 3007), BM_GETCHECK, 0, 0) == BST_CHECKED);
                t.enabled = (SendMessageA(GetDlgItem(hwnd, 3008), BM_GETCHECK, 0, 0) == BST_CHECKED);

                std::vector<TagMapping> rows;
                ReadTagsFromListView(rows);
                if (!ValidateTagMappingEdit(rows, g_tagDlg.editIndex, t, err)) {
                    SetTagDialogError(hwnd, err);
                    return 0;
                }

                SetWindowTextA(GetDlgItem(hwnd, 3011), "");
                g_tagDlg.tag = t;
                g_tagDlg.ok = true;
                DestroyWindow(hwnd);
                return 0;
            }
            if (LOWORD(wp) == 3010) { // Cancel
                g_tagDlg.ok = false;
                DestroyWindow(hwnd);
                return 0;
            }
            return 0;
        }
        case WM_CLOSE:
            g_tagDlg.ok = false;
            DestroyWindow(hwnd);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static bool RegisterTagDialogClass() {
    static bool done = false;
    if (done) return true;
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = TagDialogProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = "OpcModbusTagDialog";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    done = (RegisterClassA(&wc) != 0);
    return done;
}

static TagMapping MakeDefaultNewTag() {
    TagMapping t;
    t.address = 0;
    t.type = "16-bit";
    t.area = "HR";
    t.readonly = false;
    t.max_limit = "65535";
    t.fault_mode = "hold_last";
    t.fault_value = "0";
    t.opc_item = "";
    t.description = "";
    t.enabled = true;
    return t;
}

static bool ShowTagDialog(TagMapping& out, int editIndex, const TagMapping& initial) {
    if (!RegisterTagDialogClass()) return false;
    g_tagDlg.tag = initial;
    g_tagDlg.ok = false;
    g_tagDlg.editIndex = editIndex;
    EnableWindow(g_hwnd, FALSE);

    const char* title = (editIndex >= 0) ? "Edit tag" : "Add tag";
    HWND dlg = CreateWindowExA(0, "OpcModbusTagDialog", title,
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 560, 405, g_hwnd, NULL, g_hInst, NULL);
    if (!dlg) {
        EnableWindow(g_hwnd, TRUE);
        return false;
    }
    g_tagDlgHwnd = dlg;
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);
    SetFocus(GetDlgItem(dlg, 3001));

    MSG msg;
    memset(&msg, 0, sizeof(msg));
    while (IsWindow(dlg)) {
        BOOL r = GetMessage(&msg, NULL, 0, 0);
        if (r <= 0) {
            if (r == 0) PostQuitMessage((int)msg.wParam);
            break;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    if (IsWindow(dlg)) DestroyWindow(dlg);

    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    g_tagDlgHwnd = NULL;
    if (g_tagDlg.ok) out = g_tagDlg.tag;
    return g_tagDlg.ok;
}

static void OnAddTagManual() {
    std::vector<TagMapping> rows;
    ReadTagsFromListView(rows);
    TagMapping initial = MakeDefaultNewTag();
    initial.address = FindFreeAddressForNew(rows, 1, initial.area);
    TagMapping t;
    if (ShowTagDialog(t, -1, initial)) {
        if (AddTagRow(t)) {
            CollectConfigFromControls(g_cfg);
            UpdateCounter(g_cfg);
            AppendLog("Tag added manually: address " + Itos(t.address) +
                      ", area " + EffectiveTagArea(t.area) +
                      ", type " + t.type + " (" + TagSpanText(t.type) + " reg), item " + t.opc_item);
            if (g_monitoring) RestartMonitoringIfActive();
            else { ResetLiveColumns(); InvalidateRect(g_hTagList, NULL, TRUE); }
        }
    }
}

static void OnEditTagAt(int row) {
    if (!g_hTagList || row < 0) return;
    std::vector<TagMapping> rows;
    ReadTagsFromListView(rows);
    if (row >= (int)rows.size()) return;
    TagMapping updated;
    if (ShowTagDialog(updated, row, rows[row])) {
        SetTagRow(row, updated);
        CollectConfigFromControls(g_cfg);
        UpdateCounter(g_cfg);
        AppendLog("Tag updated: row " + Itos(row + 1) + ", address " +
                  Itos(updated.address) + ", area " + EffectiveTagArea(updated.area) +
                  ", type " + updated.type + " (" + TagSpanText(updated.type) + " reg), item " +
                  updated.opc_item);
        if (g_monitoring) RestartMonitoringIfActive();
        else { ResetLiveColumns(); InvalidateRect(g_hTagList, NULL, TRUE); }
    }
}

static void OnEditTag() {
    if (!g_hTagList) return;
    int sel = (int)SendMessageA(g_hTagList, LVM_GETNEXTITEM, -1, LVNI_SELECTED);
    if (sel == -1) {
        AppendLog("Edit tag: no tag selected.");
        MessageBoxA(g_hwnd, "Select a tag row to edit.", "Edit tag", MB_OK | MB_ICONINFORMATION);
        return;
    }
    OnEditTagAt(sel);
}

static void OnRemoveTag() {
    if (!g_hTagList) return;
    int sel = (int)SendMessageA(g_hTagList, LVM_GETNEXTITEM, -1, LVNI_SELECTED);
    if (sel == -1) {
        AppendLog("No tag selected.");
        return;
    }
    int idx[1000];
    int n = 0;
    int i = sel;
    while (i != -1 && n < 1000) {
        idx[n++] = i;
        i = (int)SendMessageA(g_hTagList, LVM_GETNEXTITEM, i, LVNI_SELECTED);
    }
    for (int k = n - 1; k >= 0; --k)
        SendMessageA(g_hTagList, LVM_DELETEITEM, idx[k], 0);
    AppendLog("Removed " + Itos(n) + " tag(s).");
    CollectConfigFromControls(g_cfg);
    UpdateCounter(g_cfg);
    if (g_monitoring) RestartMonitoringIfActive();
    else { ResetLiveColumns(); InvalidateRect(g_hTagList, NULL, TRUE); }
}

static void OnLoadCsv() {
    char file[MAX_PATH] = {0};
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = "CSV Files\0*.csv\0All Files\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameA(&ofn)) {
        AppendLog("CSV load cancelled: tags unchanged");
        return;
    }

    std::vector<TagMapping> loaded;
    std::string err;
    if (!ImportTagsCsv(file, loaded, err)) {
        AppendLog(std::string("CSV load failed: ") + file + ": " + err + "; existing tags unchanged");
        MessageBoxA(g_hwnd, ("CSV load failed: " + err + "\n\nExisting tags were not changed.").c_str(),
            "Load CSV", MB_OK | MB_ICONERROR);
        return;
    }

    CollectConfigFromControls(g_cfg);
    g_cfg.tags.swap(loaded);
    LoadTagsToListView(g_cfg);
    AppendLog("Loaded " + Itos((int)g_cfg.tags.size()) + " tag(s) from " + file);
    if (g_monitoring) RestartMonitoringIfActive();
    else ResetLiveColumns();
}

static void OnExportCsv() {
    CollectConfigFromControls(g_cfg);
    std::string err;
    if (!ValidateTagMappings(g_cfg.tags, err)) {
        AppendLog("CSV export blocked: validation failed: " + err);
        MessageBoxA(g_hwnd, ("CSV export blocked by validation error:\n" + err).c_str(),
            "Export CSV", MB_OK | MB_ICONERROR);
        return;
    }

    char file[MAX_PATH] = {0};
    std::string defPath = g_cfgPath;
    size_t slash = defPath.find_last_of("\\/");
    if (slash != std::string::npos) defPath = defPath.substr(0, slash + 1) + "tags.csv";
    else defPath = GetExeDir() + "\\tags.csv";
    lstrcpynA(file, defPath.c_str(), MAX_PATH);

    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = "CSV Files\0*.csv\0All Files\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = "csv";
    ofn.lpstrTitle = "Export tags to CSV";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (!GetSaveFileNameA(&ofn)) {
        AppendLog("CSV export cancelled");
        return;
    }

    if (!ExportTagsCsv(file, g_cfg.tags, err)) {
        AppendLog(std::string("CSV export failed: ") + file + ": " + err);
        MessageBoxA(g_hwnd, ("CSV export failed: " + err).c_str(),
            "Export CSV", MB_OK | MB_ICONERROR);
        return;
    }
    AppendLog("CSV exported: " + std::string(file) + " (" +
              Itos((int)g_cfg.tags.size()) + " tag(s))");
    MessageBoxA(g_hwnd, ("Exported " + Itos((int)g_cfg.tags.size()) +
              " tag(s) to:\n" + std::string(file)).c_str(),
        "Export CSV", MB_OK | MB_ICONINFORMATION);
}

static std::wstring ToWide(const std::string& s) {
    int n = MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, NULL, 0);
    if (n <= 0) return std::wstring();
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, &w[0], n);
    return w;
}

static bool TestOpcConnection(const std::string& progId, std::string& err) {
    err.clear();
    if (progId.empty()) {
        err = "OPC ProgID is empty";
        return false;
    }
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    bool weInitialized = (hr == S_OK);
    if (FAILED(hr)) {
        char buf[128];
        sprintf(buf, "CoInitializeEx failed (0x%08lX)", hr);
        err = buf;
        if (weInitialized) CoUninitialize();
        return false;
    }

    CLSID clsid;
    hr = CLSIDFromProgID(ToWide(progId).c_str(), &clsid);
    if (FAILED(hr)) {
        err = "ProgID not found in registry: " + progId;
        if (weInitialized) CoUninitialize();
        return false;
    }

    IUnknown* p = NULL;
    hr = CoCreateInstance(clsid, NULL, CLSCTX_ALL, IID_IUnknown, (void**)&p);
    if (FAILED(hr)) {
        err = "Cannot create OPC server (CoCreateInstance failed)";
        if (weInitialized) CoUninitialize();
        return false;
    }
    if (p) p->Release();
    if (weInitialized) CoUninitialize();
    return true;
}

static bool TestModbusPort(const AppConfig& cfg, std::string& err) {
    err.clear();
    if (cfg.com_port.empty()) {
        err = "COM port is empty";
        return false;
    }
    HANDLE h = CreateFileA(cfg.com_port.c_str(), GENERIC_READ | GENERIC_WRITE, 0,
        NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        err = "Cannot open " + cfg.com_port + " (error " + Itos(GetLastError()) + ")";
        return false;
    }
    DCB dcb;
    memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(h, &dcb)) {
        CloseHandle(h);
        err = "GetCommState failed";
        return false;
    }
    dcb.BaudRate = (DWORD)cfg.baud_rate;
    dcb.ByteSize = (BYTE)cfg.data_bits;
    dcb.Parity = (cfg.parity == 'E') ? EVENPARITY : ((cfg.parity == 'O') ? ODDPARITY : NOPARITY);
    dcb.StopBits = (cfg.stop_bits == 2) ? TWOSTOPBITS : ONESTOPBIT;
    if (!SetCommState(h, &dcb)) {
        DWORD e = GetLastError();
        CloseHandle(h);
        err = "SetCommState failed (error " + Itos(e) + ")";
        return false;
    }
    CloseHandle(h);
    return true;
}

static void OnTestConnection() {
    CollectConfigFromControls(g_cfg);
    std::string err;

    bool opc = TestOpcConnection(g_cfg.opc_prog_id, err);
    AppendLog(std::string("OPC test: ") + (opc ? "OK" : "FAILED - " + err));

    bool port = TestModbusPort(g_cfg, err);
    AppendLog(std::string("Modbus port test: ") + (port ? "OK" : "FAILED - " + err));

    UpdateCounter(g_cfg);
}

static void OnSaveConfig() {
    CollectConfigFromControls(g_cfg);
    AppendLog("Save config: selected OPC ProgID: " + g_cfg.opc_prog_id);
    std::string err = g_cfg.validate();
    if (!err.empty()) {
        AppendLog("Validation failed: " + err + "; config not saved");
        MessageBoxA(g_hwnd, ("Validation failed:\n" + err + "\n\nConfig was not saved.").c_str(),
            "Save config", MB_OK | MB_ICONERROR);
        return;
    }
    if (!g_cfg.save(g_cfgPath)) {
        AppendLog("Failed to save config: " + g_cfgPath);
        MessageBoxA(g_hwnd, ("Failed to save config:\n" + g_cfgPath).c_str(),
            "Save config", MB_OK | MB_ICONERROR);
        return;
    }
    AppendLog("Config saved: " + g_cfgPath);
}

static void OnInstallService() {
    AppendLog("Install service requested. Config: " + g_cfgPath);
    CollectConfigFromControls(g_cfg);
    AppendLog("Install service: selected OPC ProgID: " + g_cfg.opc_prog_id);
    std::string err = g_cfg.validate();
    if (!err.empty()) {
        AppendLog("Cannot install: " + err);
        MessageBoxA(g_hwnd, err.c_str(), "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
        return;
    }
    if (!g_cfg.save(g_cfgPath)) {
        AppendLog("Failed to save config: " + g_cfgPath);
        return;
    }
    // service.cpp reports through one channel; pass notify=false here so the
    // GUI logs and shows "Service installed successfully." exactly once.
    if (InstallService(g_cfgPath, false)) {
        AppendLog("Service installed successfully.");
        MessageBoxA(g_hwnd, "Service installed successfully.", "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONINFORMATION);
    } else {
        DWORD e = GetLastError();
        AppendLog("Service installation failed. GetLastError=" + Itos((int)e));
        if (e == ERROR_ACCESS_DENIED) {
            MessageBoxA(g_hwnd, "Install service failed: not running as Administrator (ERROR_ACCESS_DENIED).",
                "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
        } else {
            char msg[256];
            sprintf(msg, "Install service failed. GetLastError=%lu.", e);
            MessageBoxA(g_hwnd, msg, "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
        }
    }
}

static void OnStartService() {
    AppendLog("Start service requested. Config: " + g_cfgPath);
    CollectConfigFromControls(g_cfg);
    if (StartServiceCmd()) {
        AppendLog("Service start command completed.");
        MessageBoxA(g_hwnd, "Service start command completed.", "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONINFORMATION);
    } else {
        DWORD e = GetLastError();
        AppendLog("Service start command failed. GetLastError=" + Itos((int)e));
        if (e == ERROR_ACCESS_DENIED) {
            MessageBoxA(g_hwnd, "Start service failed: not running as Administrator (ERROR_ACCESS_DENIED).",
                "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
        } else {
            char msg[256];
            sprintf(msg, "Start service failed. GetLastError=%lu.", e);
            MessageBoxA(g_hwnd, msg, "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
        }
    }
}

static void OnStopService() {
    AppendLog("Stop service requested. Config: " + g_cfgPath);
    CollectConfigFromControls(g_cfg);
    if (StopServiceCmd()) {
        AppendLog("Service stop command completed.");
        MessageBoxA(g_hwnd, "Service stop command completed.", "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONINFORMATION);
    } else {
        DWORD e = GetLastError();
        AppendLog("Service stop command failed. GetLastError=" + Itos((int)e));
        if (e == ERROR_ACCESS_DENIED) {
            MessageBoxA(g_hwnd, "Stop service failed: not running as Administrator (ERROR_ACCESS_DENIED).",
                "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
        } else {
            char msg[256];
            sprintf(msg, "Stop service failed. GetLastError=%lu.", e);
            MessageBoxA(g_hwnd, msg, "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
        }
    }
}

static void OnUninstallService() {
    AppendLog("Uninstall service requested. Config: " + g_cfgPath);
    CollectConfigFromControls(g_cfg);
    if (UninstallService()) {
        AppendLog("Service uninstall command completed.");
        MessageBoxA(g_hwnd, "Service uninstall command completed.", "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONINFORMATION);
    } else {
        DWORD e = GetLastError();
        AppendLog("Service uninstall command failed. GetLastError=" + Itos((int)e));
        if (e == ERROR_ACCESS_DENIED) {
            MessageBoxA(g_hwnd, "Uninstall service failed: not running as Administrator (ERROR_ACCESS_DENIED).",
                "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
        } else {
            char msg[256];
            sprintf(msg, "Uninstall service failed. GetLastError=%lu.", e);
            MessageBoxA(g_hwnd, msg, "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
        }
    }
}

static void OnStatusService() {
    AppendLog("Status service requested. Config: " + g_cfgPath);
    CollectConfigFromControls(g_cfg);
    std::string state;
    if (GetServiceStateText(state)) {
        AppendLog("Service status: " + state);
        char buf[128];
        sprintf(buf, "Service: %s", state.c_str());
        SetWindowTextA(g_hCounter, buf);
        MessageBoxA(g_hwnd, state.c_str(), "Service status", MB_OK | MB_ICONINFORMATION);
    } else {
        AppendLog("Service not installed or not accessible.");
        MessageBoxA(g_hwnd, "Service not installed or not accessible.", "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
    }
}

static void CollectConfigFromControls(AppConfig& cfg) {
    char buf[512];

    if (g_hOpcCombo) { GetWindowTextA(g_hOpcCombo, buf, sizeof(buf)); cfg.opc_prog_id = buf; }
    if (g_hBaudEdit) { GetWindowTextA(g_hBaudEdit, buf, sizeof(buf)); cfg.baud_rate = atoi(buf); }
    if (g_hDataEdit) { GetWindowTextA(g_hDataEdit, buf, sizeof(buf)); cfg.data_bits = atoi(buf); }
    if (g_hStopEdit) { GetWindowTextA(g_hStopEdit, buf, sizeof(buf)); cfg.stop_bits = atoi(buf); }
    if (g_hParityCombo) {
        int p = (int)SendMessageA(g_hParityCombo, CB_GETCURSEL, 0, 0);
        cfg.parity = (p == 0) ? 'N' : ((p == 1) ? 'E' : 'O');
    }
    if (g_hSlaveEdit) { GetWindowTextA(g_hSlaveEdit, buf, sizeof(buf)); cfg.slave_id = atoi(buf); }
    if (g_hPollEdit) { GetWindowTextA(g_hPollEdit, buf, sizeof(buf)); cfg.poll_interval_ms = atoi(buf); }
    if (g_hComCombo) {
        int port = (int)SendMessageA(g_hComCombo, CB_GETCURSEL, 0, 0);
        if (port != CB_ERR) {
            char pbuf[64] = {0};
            SendMessageA(g_hComCombo, CB_GETLBTEXT, port, (LPARAM)pbuf);
            cfg.com_port = pbuf;
        }
    }

    ReadTagsFromListView(cfg.tags);
}

static void ApplyConfigToControls(const AppConfig& cfg) {
    if (g_hOpcCombo) {
        int sel = (int)SendMessageA(g_hOpcCombo, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)cfg.opc_prog_id.c_str());
        if (sel != CB_ERR) {
            SendMessageA(g_hOpcCombo, CB_SETCURSEL, (WPARAM)sel, 0);
        } else {
            SendMessageA(g_hOpcCombo, CB_SETCURSEL, (WPARAM)-1, 0);
            SetWindowTextA(g_hOpcCombo, cfg.opc_prog_id.c_str());
        }
    }
    if (g_hBaudEdit) SetWindowTextA(g_hBaudEdit, Itos(cfg.baud_rate).c_str());
    if (g_hDataEdit) SetWindowTextA(g_hDataEdit, Itos(cfg.data_bits).c_str());
    if (g_hStopEdit) SetWindowTextA(g_hStopEdit, Itos(cfg.stop_bits).c_str());
    if (g_hParityCombo)
        SendMessageA(g_hParityCombo, CB_SETCURSEL,
            cfg.parity == 'N' ? 0 : (cfg.parity == 'E' ? 1 : 2), 0);
    if (g_hSlaveEdit) SetWindowTextA(g_hSlaveEdit, Itos(cfg.slave_id).c_str());
    if (g_hPollEdit) SetWindowTextA(g_hPollEdit, Itos(cfg.poll_interval_ms).c_str());
    if (g_hComCombo) {
        int sel = (int)SendMessageA(g_hComCombo, CB_FINDSTRING, -1, (LPARAM)cfg.com_port.c_str());
        if (sel != CB_ERR) SendMessageA(g_hComCombo, CB_SETCURSEL, sel, 0);
        else SendMessageA(g_hComCombo, CB_SETCURSEL, 0, 0);
    }
    LoadTagsToListView(cfg);
    UpdateCounter(cfg);
}

// ---------------------------------------------------------------------------
// Browse tags (worker thread + selection dialog + auto-map preview)
// ---------------------------------------------------------------------------

struct BrowseThreadData {
    HWND hwnd;
    std::string progId;
};

static int g_browsePurpose = 0; // 0 = Browse tags, 1 = Add tag

static void SetBrowseButtonsEnabled(BOOL enabled) {
    if (g_hBrowseTagsBtn) EnableWindow(g_hBrowseTagsBtn, enabled);
    if (g_hTagAdd) EnableWindow(g_hTagAdd, enabled);
}

static DWORD WINAPI BrowseTagsThreadProc(LPVOID param) {
    BrowseThreadData* data = (BrowseThreadData*)param;
    OpcBrowseResult* res = new OpcBrowseResult();
    res->progId = data->progId;
    BrowseOpcServerTags(data->progId, *res);
    if (!PostMessageA(data->hwnd, WM_APP_BROWSE_TAGS_DONE, 0, (LPARAM)res)) {
        delete res;
    }
    delete data;
    return 0;
}

static bool StartBrowseWorker(const std::string& progId, int purpose, const char* label) {
    g_browsePurpose = purpose;
    SetBrowseButtonsEnabled(FALSE);
    if (g_hCounter) {
        SetWindowTextA(g_hCounter, purpose == 1 ? "Loading OPC tags..." : "Browsing OPC tags...");
    }
    AppendLog(std::string(label) + ": server " + progId);

    BrowseThreadData* data = new BrowseThreadData();
    data->hwnd = g_hwnd;
    data->progId = progId;
    DWORD tid = 0;
    HANDLE hThread = CreateThread(NULL, 0, BrowseTagsThreadProc, data, 0, &tid);
    if (!hThread) {
        delete data;
        g_browsePurpose = 0;
        InterlockedExchange(&g_browseRunning, 0);
        SetBrowseButtonsEnabled(TRUE);
        UpdateCounter(g_cfg);
        AppendLog(std::string(label) + ": failed: CreateThread failed");
        MessageBoxA(g_hwnd, "Browse tags failed: cannot create worker thread.",
            "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
        return false;
    }
    CloseHandle(hThread);
    return true;
}

static bool StartTreeBrowseWorker(const std::string& progId, int purpose, const char* label);
static void HandleTreeBrowseResult(const OpcTreeBrowseResult& res, int purpose);

static DWORD WINAPI BrowseTreeThreadProc(LPVOID param) {
    BrowseThreadData* data = (BrowseThreadData*)param;
    OpcTreeBrowseResult* res = new OpcTreeBrowseResult();
    res->progId = data->progId;
    BrowseOpcTree(data->progId, *res);
    if (!PostMessageA(data->hwnd, WM_APP_BROWSE_TREE_DONE, 0, (LPARAM)res)) {
        delete res;
    }
    delete data;
    return 0;
}

static bool StartTreeBrowseWorker(const std::string& progId, int purpose, const char* label) {
    g_browsePurpose = purpose;
    SetBrowseButtonsEnabled(FALSE);
    if (g_hCounter) {
        SetWindowTextA(g_hCounter, purpose == 1 ? "Loading OPC tags..." : "Browsing OPC tags...");
    }
    AppendLog(std::string(label) + ": server " + progId);

    BrowseThreadData* data = new BrowseThreadData();
    data->hwnd = g_hwnd;
    data->progId = progId;
    DWORD tid = 0;
    HANDLE hThread = CreateThread(NULL, 0, BrowseTreeThreadProc, data, 0, &tid);
    if (!hThread) {
        delete data;
        g_browsePurpose = 0;
        InterlockedExchange(&g_browseRunning, 0);
        SetBrowseButtonsEnabled(TRUE);
        UpdateCounter(g_cfg);
        AppendLog(std::string(label) + ": failed: CreateThread failed");
        MessageBoxA(g_hwnd, "Browse tags failed: cannot create worker thread.",
            "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
        return false;
    }
    CloseHandle(hThread);
    return true;
}

static void OnBrowseTags() {
    if (!g_hwnd) return;
    if (InterlockedCompareExchange(&g_browseRunning, 1, 0) != 0) return;

    CollectConfigFromControls(g_cfg);
    std::string progId = GetOpcComboText();
    if (progId.empty()) {
        InterlockedExchange(&g_browseRunning, 0);
        AppendLog("Browse tags failed: OPC ProgID is empty; HRESULT=0x00000000");
        MessageBoxA(g_hwnd, "OPC DA Server ProgID is empty. Select or enter a server first.",
            "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONINFORMATION);
        return;
    }
    ResetStaleBrowseCaches(progId);

    if (g_browseTreeCacheValid && ProgIdEquals(g_browseTreeCacheProgId, progId) &&
        (!g_browseTreeCache.flatTags.empty() || !g_browseTreeCache.roots.empty())) {
        InterlockedExchange(&g_browseRunning, 0);
        AppendLog("Browse tags: using cached tree for " + progId + " (" +
                  Itos((int)g_browseTreeCache.flatTags.size()) + " flat tag(s))");
        HandleTreeBrowseResult(g_browseTreeCache, 0);
        return;
    }

    StartTreeBrowseWorker(progId, 0, "Browse tags requested");
}

static std::string ToLowerAscii(const std::string& s) {
    std::string out = s;
    for (size_t i = 0; i < out.size(); ++i) {
        if (out[i] >= 'A' && out[i] <= 'Z') out[i] = (char)(out[i] - 'A' + 'a');
    }
    return out;
}

static bool ContainsNoCase(const std::string& haystack, const std::string& lowerNeedle) {
    if (lowerNeedle.empty()) return true;
    return ToLowerAscii(haystack).find(lowerNeedle) != std::string::npos;
}

static std::string BrowseTagName(const AutoMapTag& t) {
    return t.name.empty() ? t.itemId : t.name;
}

static std::string BrowseTagMappedType(unsigned short vt) {
    std::string type, reason;
    int span = 0;
    if (VartypeToMapping(vt, type, span, reason)) return type;
    return "skip";
}

// ---------------------------------------------------------------------------
// Tree-style Browse tags dialog: SysTreeView32 hierarchy, direct leaf tags in
// the list for the selected branch, and a "Tags to be added" basket on the right.
// Lazy branch loading uses TVN_ITEMEXPANDING; selection also loads one branch.
// Flat list mode uses result.flatTags and hides the tree.
// ---------------------------------------------------------------------------
struct BrowseTreeDialogState {
    const OpcTreeBrowseResult* result;
    HWND hwnd;
    HWND tree;
    HWND list;
    HWND basket;
    HWND filter;
    HWND flatCheck;
    HWND count;
    std::vector<AutoMapTag> basketTags;
    std::vector<AutoMapTag> selected;
    std::vector<std::string> treeItemIds; // TV item lParam -> itemId
    std::map<std::string, HTREEITEM> treeHandles;
    std::map<std::string, BrowseTreeNode> nodeById;
    std::map<std::string, std::vector<BrowseTreeNode> > branchChildren;
    std::map<std::string, bool> loaded;
    std::vector<BrowseTreeNode> listNodes; // leaves only, current branch or flat list
    std::string currentBranch;
    bool flatMode;
    bool rebuilding;
    bool accepted;

    BrowseTreeDialogState()
        : result(NULL), hwnd(NULL), tree(NULL), list(NULL), basket(NULL),
          filter(NULL), flatCheck(NULL), count(NULL), flatMode(false),
          rebuilding(false), accepted(false) {}
};
static BrowseTreeDialogState g_treeDlg;

static bool BrowseNodeMatchesFilter(const BrowseTreeNode& n, const std::string& lower) {
    if (lower.empty()) return true;
    std::string name = n.name.empty() ? n.itemId : n.name;
    if (ContainsNoCase(name, lower)) return true;
    if (ContainsNoCase(n.itemId, lower)) return true;
    if (ContainsNoCase(VartypeName(n.vt), lower)) return true;
    std::string mt = BrowseTagMappedType(n.vt);
    if (mt != "skip" && ContainsNoCase(mt, lower)) return true;
    return false;
}

static HTREEITEM TreeAddNode(HTREEITEM parent, const BrowseTreeNode& node) {
    std::string text = node.name.empty() ? node.itemId : node.name;
    int idx = (int)g_treeDlg.treeItemIds.size();
    g_treeDlg.treeItemIds.push_back(node.itemId);
    g_treeDlg.nodeById[node.itemId] = node;
    // TVM_INSERTITEM expects a TVINSERTSTRUCT (not a bare TV_ITEM): the old
    // code passed TV_ITEM as the insert structure, so hParent/hInsertAfter and
    // the item fields were read from garbage and the tree stayed malformed.
    TVINSERTSTRUCTA tvis;
    memset(&tvis, 0, sizeof(tvis));
    tvis.hParent = parent;
    tvis.hInsertAfter = TVI_LAST;
    tvis.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_CHILDREN;
    tvis.item.pszText = (LPSTR)text.c_str();
    tvis.item.lParam = (LPARAM)idx;
    tvis.item.cChildren = node.isLeaf ? 0 : 1;
    HTREEITEM h = (HTREEITEM)SendMessageA(g_treeDlg.tree, TVM_INSERTITEM,
        0, (LPARAM)&tvis);
    if (h) g_treeDlg.treeHandles[node.itemId] = h;
    return h;
}

static std::string TreeItemId(HTREEITEM h) {
    if (!h) return "";
    TV_ITEM item;
    memset(&item, 0, sizeof(item));
    item.mask = TVIF_HANDLE | TVIF_PARAM;
    item.hItem = h;
    if (!SendMessageA(g_treeDlg.tree, TVM_GETITEM, 0, (LPARAM)&item)) return "";
    if (item.lParam < 0 || item.lParam >= (int)g_treeDlg.treeItemIds.size()) return "";
    return g_treeDlg.treeItemIds[item.lParam];
}

static void LoadBranchChildren(const std::string& branchId, HTREEITEM parent) {
    if (g_treeDlg.loaded[branchId]) return;
    std::vector<BrowseTreeNode> children;
    std::string err;
    unsigned long hr = 0;
    if (!BrowseOpcBranch(g_treeDlg.result->progId, branchId, children, err, hr)) {
        char hrbuf[32];
        sprintf(hrbuf, "0x%08lX", hr);
        AppendLog("Browse tree: failed to load " + branchId + ": " + err +
                  " HRESULT=" + std::string(hrbuf));
        g_treeDlg.loaded[branchId] = true; // avoid repeated retries
        return;
    }
    g_treeDlg.branchChildren[branchId] = children;
    for (size_t i = 0; i < children.size(); ++i)
        TreeAddNode(parent, children[i]);
    g_treeDlg.loaded[branchId] = true;
}

static void UpdateTreeCount() {
    if (!g_treeDlg.count) return;
    int shown = (int)SendMessageA(g_treeDlg.list, LVM_GETITEMCOUNT, 0, 0);
    int total = (int)g_treeDlg.listNodes.size();
    char buf[128];
    sprintf(buf, "Shown: %d / %d, in basket: %d", shown, total, (int)g_treeDlg.basketTags.size());
    SetWindowTextA(g_treeDlg.count, buf);
}

static void RebuildTreeList();
static void ShowTreeBranch(const std::string& itemId);

static void RebuildTreeBasket() {
    if (!g_treeDlg.basket) return;
    SendMessageA(g_treeDlg.basket, LVM_DELETEALLITEMS, 0, 0);
    for (size_t i = 0; i < g_treeDlg.basketTags.size(); ++i) {
        const AutoMapTag& t = g_treeDlg.basketTags[i];
        LVITEM item;
        memset(&item, 0, sizeof(item));
        item.mask = LVIF_TEXT;
        item.iItem = (int)i;
        item.iSubItem = 0;
        item.pszText = (LPSTR)t.itemId.c_str();
        SendMessageA(g_treeDlg.basket, LVM_INSERTITEM, 0, (LPARAM)&item);
        item.iSubItem = 1;
        item.pszText = (LPSTR)VartypeName(t.vt).c_str();
        SendMessageA(g_treeDlg.basket, LVM_SETITEM, 0, (LPARAM)&item);
        std::string mt = BrowseTagMappedType(t.vt);
        item.iSubItem = 2;
        item.pszText = (LPSTR)(mt.empty() ? "skip" : mt.c_str());
        SendMessageA(g_treeDlg.basket, LVM_SETITEM, 0, (LPARAM)&item);
    }
    UpdateTreeCount();
}

static bool IsInBasket(const std::string& itemId) {
    for (size_t i = 0; i < g_treeDlg.basketTags.size(); ++i)
        if (g_treeDlg.basketTags[i].itemId == itemId) return true;
    return false;
}

static void AddToBasket(const AutoMapTag& t) {
    if (IsInBasket(t.itemId)) return;
    g_treeDlg.basketTags.push_back(t);
    RebuildTreeBasket();
    RebuildTreeList();
}

static void RemoveFromBasket(const std::string& itemId) {
    for (size_t i = 0; i < g_treeDlg.basketTags.size(); ++i) {
        if (g_treeDlg.basketTags[i].itemId == itemId) {
            g_treeDlg.basketTags.erase(g_treeDlg.basketTags.begin() + i);
            break;
        }
    }
    RebuildTreeBasket();
    RebuildTreeList();
}

static void RebuildTreeList() {
    if (!g_treeDlg.list || !g_treeDlg.result) return;
    g_treeDlg.rebuilding = true;
    SendMessageA(g_treeDlg.list, WM_SETREDRAW, FALSE, 0);
    int topRow = (int)SendMessageA(g_treeDlg.list, LVM_GETTOPINDEX, 0, 0);
    SendMessageA(g_treeDlg.list, LVM_DELETEALLITEMS, 0, 0);

    char fbuf[256] = {0};
    if (g_treeDlg.filter) GetWindowTextA(g_treeDlg.filter, fbuf, sizeof(fbuf));
    std::string lower = ToLowerAscii(fbuf);

    // Visible rows are numbered sequentially (0..N-1); lParam keeps the
    // source index into listNodes so filtered checkbox changes map back to the
    // correct tag (previously iItem used the unfiltered source index).
    int row = 0;
    for (size_t i = 0; i < g_treeDlg.listNodes.size(); ++i) {
        const BrowseTreeNode& n = g_treeDlg.listNodes[i];
        if (!BrowseNodeMatchesFilter(n, lower)) continue;
        LVITEM item;
        memset(&item, 0, sizeof(item));
        item.mask = LVIF_TEXT | LVIF_PARAM | LVIF_STATE;
        item.iItem = row;
        item.iSubItem = 0;
        item.stateMask = LVIS_STATEIMAGEMASK;
        item.state = INDEXTOSTATEIMAGEMASK(IsInBasket(n.itemId) ? 2 : 1);
        item.lParam = (LPARAM)i;
        std::string name = n.name.empty() ? n.itemId : n.name;
        item.pszText = (LPSTR)name.c_str();
        SendMessageA(g_treeDlg.list, LVM_INSERTITEM, 0, (LPARAM)&item);

        item.mask = LVIF_TEXT;
        item.iItem = row;
        item.iSubItem = 1;
        item.pszText = (LPSTR)VartypeName(n.vt).c_str();
        SendMessageA(g_treeDlg.list, LVM_SETITEM, 0, (LPARAM)&item);
        std::string mt = BrowseTagMappedType(n.vt);
        item.iSubItem = 2;
        item.pszText = (LPSTR)(mt.empty() ? "skip" : mt.c_str());
        SendMessageA(g_treeDlg.list, LVM_SETITEM, 0, (LPARAM)&item);
        item.iSubItem = 3;
        item.pszText = (LPSTR)n.itemId.c_str();
        SendMessageA(g_treeDlg.list, LVM_SETITEM, 0, (LPARAM)&item);
        row++;
    }
    if (topRow > 0 && row > 0) {
        if (topRow >= row) topRow = row - 1;
        SendMessageA(g_treeDlg.list, LVM_ENSUREVISIBLE, (WPARAM)topRow, FALSE);
    }

    SendMessageA(g_treeDlg.list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_treeDlg.list, NULL, TRUE);
    g_treeDlg.rebuilding = false;
    UpdateTreeCount();
}

static void ShowTreeBranch(const std::string& itemId) {
    if (itemId.empty()) return;
    g_treeDlg.currentBranch = itemId;
    std::map<std::string, BrowseTreeNode>::iterator it = g_treeDlg.nodeById.find(itemId);
    if (it == g_treeDlg.nodeById.end()) return;
    if (it->second.isLeaf) {
        g_treeDlg.listNodes.clear();
        g_treeDlg.listNodes.push_back(it->second);
    } else {
        std::map<std::string, HTREEITEM>::iterator hit = g_treeDlg.treeHandles.find(itemId);
        if (hit != g_treeDlg.treeHandles.end())
            LoadBranchChildren(itemId, hit->second);
        g_treeDlg.listNodes.clear();
        std::map<std::string, std::vector<BrowseTreeNode> >::iterator cit =
            g_treeDlg.branchChildren.find(itemId);
        if (cit != g_treeDlg.branchChildren.end()) {
            for (size_t i = 0; i < cit->second.size(); ++i)
                if (cit->second[i].isLeaf) g_treeDlg.listNodes.push_back(cit->second[i]);
        }
    }
    RebuildTreeList();
}

static void SetTreeFlatMode(bool flat) {
    if (g_treeDlg.flatMode == flat) return;
    g_treeDlg.flatMode = flat;
    if (g_treeDlg.tree) ShowWindow(g_treeDlg.tree, flat ? SW_HIDE : SW_SHOW);
    if (flat) {
        if (g_treeDlg.result) g_treeDlg.listNodes = g_treeDlg.result->flatTags;
    } else {
        if (!g_treeDlg.currentBranch.empty() &&
            g_treeDlg.nodeById.find(g_treeDlg.currentBranch) != g_treeDlg.nodeById.end()) {
            ShowTreeBranch(g_treeDlg.currentBranch);
        } else if (!g_treeDlg.result->roots.empty()) {
            ShowTreeBranch(g_treeDlg.result->roots[0].itemId);
        }
    }
    RebuildTreeList();
}

static void SelectAllTreeVisible() {
    char fbuf[256] = {0};
    if (g_treeDlg.filter) GetWindowTextA(g_treeDlg.filter, fbuf, sizeof(fbuf));
    std::string lower = ToLowerAscii(fbuf);
    for (size_t i = 0; i < g_treeDlg.listNodes.size(); ++i) {
        if (!g_treeDlg.listNodes[i].isLeaf) continue;
        if (!BrowseNodeMatchesFilter(g_treeDlg.listNodes[i], lower)) continue;
        AutoMapTag t;
        t.itemId = g_treeDlg.listNodes[i].itemId;
        t.name = g_treeDlg.listNodes[i].name;
        t.vt = g_treeDlg.listNodes[i].vt;
        if (!IsInBasket(t.itemId)) g_treeDlg.basketTags.push_back(t);
    }
    RebuildTreeBasket();
    RebuildTreeList();
}

static void ClearTreeBasket() {
    g_treeDlg.basketTags.clear();
    RebuildTreeBasket();
    RebuildTreeList();
}

static LRESULT CALLBACK BrowseTreeDialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_treeDlg.hwnd = hwnd;
            CreateWindowExA(0, "STATIC", "Filter:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 14, 44, 18, hwnd, NULL, g_hInst, NULL);
            g_treeDlg.filter = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE |
                WS_BORDER | ES_AUTOHSCROLL, 55, 10, 300, 24, hwnd, (HMENU)4201, g_hInst, NULL);
            CreateWindowExA(0, "BUTTON", "Flat list", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                370, 10, 110, 24, hwnd, (HMENU)4202, g_hInst, NULL);

            CreateWindowExA(0, "STATIC", "Tags to be added", WS_CHILD | WS_VISIBLE | SS_LEFT,
                620, 10, 260, 18, hwnd, NULL, g_hInst, NULL);
            g_treeDlg.basket = CreateWindowExA(WS_EX_CLIENTEDGE, "SysListView32", "",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS,
                620, 32, 260, 430, hwnd, (HMENU)4205, g_hInst, NULL);
            SendMessageA(g_treeDlg.basket, LVM_SETEXTENDEDLISTVIEWSTYLE,
                LVS_EX_FULLROWSELECT, LVS_EX_FULLROWSELECT);
            LVCOLUMN col;
            memset(&col, 0, sizeof(col));
            col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
            col.cx = 140; col.pszText = (LPSTR)"Item ID"; col.iSubItem = 0;
            SendMessageA(g_treeDlg.basket, LVM_INSERTCOLUMN, 0, (LPARAM)&col);
            col.cx = 70; col.pszText = (LPSTR)"VT"; col.iSubItem = 1;
            SendMessageA(g_treeDlg.basket, LVM_INSERTCOLUMN, 1, (LPARAM)&col);
            col.cx = 60; col.pszText = (LPSTR)"Modbus"; col.iSubItem = 2;
            SendMessageA(g_treeDlg.basket, LVM_INSERTCOLUMN, 2, (LPARAM)&col);

            g_treeDlg.tree = CreateWindowExA(0, "SysTreeView32", "",
                WS_CHILD | WS_VISIBLE | WS_BORDER | TVS_HASBUTTONS | TVS_HASLINES |
                TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_TRACKSELECT,
                10, 44, 250, 440, hwnd, (HMENU)4203, g_hInst, NULL);

            g_treeDlg.list = CreateWindowExA(WS_EX_CLIENTEDGE, "SysListView32", "",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_EX_CHECKBOXES,
                270, 44, 330, 440, hwnd, (HMENU)4204, g_hInst, NULL);
            SendMessageA(g_treeDlg.list, LVM_SETEXTENDEDLISTVIEWSTYLE,
                LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT,
                LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
            col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
            col.cx = 120; col.pszText = (LPSTR)"Tag"; col.iSubItem = 0;
            SendMessageA(g_treeDlg.list, LVM_INSERTCOLUMN, 0, (LPARAM)&col);
            col.cx = 70; col.pszText = (LPSTR)"VT"; col.iSubItem = 1;
            SendMessageA(g_treeDlg.list, LVM_INSERTCOLUMN, 1, (LPARAM)&col);
            col.cx = 70; col.pszText = (LPSTR)"Modbus"; col.iSubItem = 2;
            SendMessageA(g_treeDlg.list, LVM_INSERTCOLUMN, 2, (LPARAM)&col);
            col.cx = 180; col.pszText = (LPSTR)"Item ID"; col.iSubItem = 3;
            SendMessageA(g_treeDlg.list, LVM_INSERTCOLUMN, 3, (LPARAM)&col);

            CreateWindowExA(0, "BUTTON", "Select all", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                620, 490, 120, 28, hwnd, (HMENU)4206, g_hInst, NULL);
            CreateWindowExA(0, "BUTTON", "Clear", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                750, 490, 100, 28, hwnd, (HMENU)4207, g_hInst, NULL);
            g_treeDlg.count = CreateWindowExA(0, "STATIC", "", WS_CHILD | WS_VISIBLE | SS_RIGHT,
                10, 500, 590, 20, hwnd, (HMENU)4210, g_hInst, NULL);
            CreateWindowExA(0, "BUTTON", "OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                560, 540, 90, 28, hwnd, (HMENU)4208, g_hInst, NULL);
            CreateWindowExA(0, "BUTTON", "Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                660, 540, 100, 28, hwnd, (HMENU)4209, g_hInst, NULL);
            CreateWindowExA(0, "STATIC",
                "Double-click a tree branch to load it; the list shows its direct tags.",
                WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 575, 880, 34, hwnd, NULL, g_hInst, NULL);

            if (g_treeDlg.result) {
                for (size_t i = 0; i < g_treeDlg.result->roots.size(); ++i)
                    TreeAddNode(NULL, g_treeDlg.result->roots[i]);
                if (g_treeDlg.result->flat) {
                    g_treeDlg.flatMode = true;
                    CheckDlgButton(hwnd, 4202, BST_CHECKED);
                    ShowWindow(g_treeDlg.tree, SW_HIDE);
                    g_treeDlg.listNodes = g_treeDlg.result->flatTags;
                } else if (!g_treeDlg.result->roots.empty()) {
                    ShowTreeBranch(g_treeDlg.result->roots[0].itemId);
                    HTREEITEM h = g_treeDlg.treeHandles[g_treeDlg.result->roots[0].itemId];
                    if (h) SendMessageA(g_treeDlg.tree, TVM_SELECTITEM, (WPARAM)(ULONG_PTR)h, 0);
                }
            }
            RebuildTreeList();
            return 0;
        }
        case WM_SIZE:
            return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == 4201 && HIWORD(wp) == EN_CHANGE) {
                RebuildTreeList();
                return 0;
            }
            if (LOWORD(wp) == 4202) {
                SetTreeFlatMode(IsDlgButtonChecked(hwnd, 4202) != 0);
                return 0;
            }
            if (LOWORD(wp) == 4206) { SelectAllTreeVisible(); return 0; }
            if (LOWORD(wp) == 4207) { ClearTreeBasket(); return 0; }
            if (LOWORD(wp) == 4208) { // OK
                if (g_treeDlg.basketTags.empty()) {
                    MessageBoxA(hwnd, "Select at least one tag in the list or the basket.",
                        "Browse tags", MB_OK | MB_ICONINFORMATION);
                    return 0;
                }
                g_treeDlg.selected = g_treeDlg.basketTags;
                g_treeDlg.accepted = true;
                DestroyWindow(hwnd);
                return 0;
            }
            if (LOWORD(wp) == 4209) { // Cancel
                g_treeDlg.accepted = false;
                DestroyWindow(hwnd);
                return 0;
            }
            return 0;
        case WM_NOTIFY: {
            NMHDR* hdr = (NMHDR*)lp;
            if (!hdr) return 0;
            if (hdr->idFrom == 4203) { // tree
                if (hdr->code == TVN_ITEMEXPANDING) {
                    NMTREEVIEW* nt = (NMTREEVIEW*)lp;
                    HTREEITEM h = nt->itemNew.hItem;
                    std::string id = TreeItemId(h);
                    std::map<std::string, BrowseTreeNode>::iterator it =
                        g_treeDlg.nodeById.find(id);
                    if (it != g_treeDlg.nodeById.end() && !it->second.isLeaf &&
                        !g_treeDlg.loaded[id]) {
                        LoadBranchChildren(id, h);
                    }
                    return 0;
                }
                if (hdr->code == TVN_SELCHANGED) {
                    NMTREEVIEW* nt = (NMTREEVIEW*)lp;
                    HTREEITEM h = nt->itemNew.hItem;
                    std::string id = TreeItemId(h);
                    if (!id.empty()) ShowTreeBranch(id);
                    return 0;
                }
                return 0;
            }
            if (hdr->idFrom == 4204 && hdr->code == LVN_ITEMCHANGED) {
                NMLISTVIEW* nv = (NMLISTVIEW*)lp;
                if (!g_treeDlg.rebuilding && (nv->uChanged & LVIF_STATE) && nv->iItem >= 0) {
                    unsigned int newImg = ((unsigned int)nv->uNewState & LVIS_STATEIMAGEMASK) >> 12;
                    unsigned int oldImg = ((unsigned int)nv->uOldState & LVIS_STATEIMAGEMASK) >> 12;
                    if (newImg != oldImg && (newImg == 1 || newImg == 2)) {
                        // Resolve the visible list row back to listNodes via
                        // the stored lParam (survives filtering/rebuilds).
                        LVITEM lv;
                        memset(&lv, 0, sizeof(lv));
                        lv.mask = LVIF_PARAM;
                        lv.iItem = nv->iItem;
                        int src = -1;
                        if (SendMessageA(g_treeDlg.list, LVM_GETITEM, 0, (LPARAM)&lv))
                            src = (int)lv.lParam;
                        if (src >= 0 && src < (int)g_treeDlg.listNodes.size()) {
                            const std::string& id = g_treeDlg.listNodes[src].itemId;
                            if (newImg == 2) {
                                if (!IsInBasket(id)) {
                                    AutoMapTag t;
                                    t.itemId = g_treeDlg.listNodes[src].itemId;
                                    t.name = g_treeDlg.listNodes[src].name;
                                    t.vt = g_treeDlg.listNodes[src].vt;
                                    AddToBasket(t);
                                }
                            } else {
                                if (IsInBasket(id)) RemoveFromBasket(id);
                            }
                        }
                    }
                }
                return 0;
            }
            return 0;
        }
        case WM_CLOSE:
            g_treeDlg.accepted = false;
            DestroyWindow(hwnd);
            return 0;
        default:
            break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static bool RegisterBrowseTreeDialogClass() {
    static bool done = false;
    if (done) return true;
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = BrowseTreeDialogProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = "OpcModbusBrowseTreeDialog";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    done = (RegisterClassA(&wc) != 0);
    return done;
}

static bool ShowBrowseTreeDialog(const OpcTreeBrowseResult& res,
                                std::vector<AutoMapTag>& selected,
                                const char* titlePrefix) {
    if (!RegisterBrowseTreeDialogClass()) return false;
    if (res.roots.empty() && res.flatTags.empty()) {
        AppendLog("Browse tree: no tags found on " + res.progId);
        MessageBoxA(g_hwnd, "No tags found on the OPC server.", "Browse tags",
            MB_OK | MB_ICONERROR);
        return false;
    }

    g_treeDlg.result = &res;
    g_treeDlg.basketTags.clear();
    g_treeDlg.selected.clear();
    g_treeDlg.treeItemIds.clear();
    g_treeDlg.treeHandles.clear();
    g_treeDlg.nodeById.clear();
    g_treeDlg.branchChildren.clear();
    g_treeDlg.loaded.clear();
    g_treeDlg.listNodes.clear();
    g_treeDlg.currentBranch.clear();
    g_treeDlg.flatMode = res.flat;
    g_treeDlg.rebuilding = false;
    g_treeDlg.accepted = false;
    g_treeDlg.hwnd = NULL;
    g_treeDlg.tree = NULL;
    g_treeDlg.list = NULL;
    g_treeDlg.basket = NULL;
    g_treeDlg.filter = NULL;
    g_treeDlg.flatCheck = NULL;
    g_treeDlg.count = NULL;

    EnableWindow(g_hwnd, FALSE);
    std::string title = std::string(titlePrefix ? titlePrefix : "Browse tags") + " - " + res.progId;
    HWND dlg = CreateWindowExA(0, "OpcModbusBrowseTreeDialog", title.c_str(),
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 900, 620, g_hwnd, NULL, g_hInst, NULL);
    if (!dlg) {
        EnableWindow(g_hwnd, TRUE);
        g_treeDlg.result = NULL;
        return false;
    }
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);

    MSG msg;
    memset(&msg, 0, sizeof(msg));
    while (IsWindow(dlg)) {
        BOOL r = GetMessage(&msg, NULL, 0, 0);
        if (r <= 0) {
            if (r == 0) PostQuitMessage((int)msg.wParam);
            break;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    if (IsWindow(dlg)) DestroyWindow(dlg);

    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    if (g_treeDlg.accepted) selected = g_treeDlg.selected;
    g_treeDlg.result = NULL;
    g_treeDlg.hwnd = NULL;
    g_treeDlg.tree = NULL;
    g_treeDlg.list = NULL;
    g_treeDlg.basket = NULL;
    g_treeDlg.filter = NULL;
    g_treeDlg.flatCheck = NULL;
    g_treeDlg.count = NULL;
    return g_treeDlg.accepted;
}

static void UpdateTreeCache(const OpcTreeBrowseResult& res) {
    if (res.error.empty() && (!res.roots.empty() || !res.flatTags.empty())) {
        g_browseTreeCache = res;
        g_browseTreeCacheValid = true;
        g_browseTreeCacheProgId = res.progId;
    }
}

static void RunAutoMapForSelection(const std::string& progId,
                                  const std::vector<AutoMapTag>& selected,
                                  const char* title);

static void HandleTreeBrowseResult(const OpcTreeBrowseResult& res, int purpose) {
    std::string progId = res.progId;
    bool usable = res.error.empty() && (!res.roots.empty() || !res.flatTags.empty());
    if (!usable) {
        std::string err = res.error.empty() ? "No tags found on OPC server" : res.error;
        AppendLog("Browse tree failed for " + progId + ": " + err +
                  "; falling back to flat list");
        for (size_t i = 0; i < res.notes.size(); ++i)
            AppendLog("Browse tree note: " + res.notes[i]);
        char hrbuf[32];
        sprintf(hrbuf, "0x%08lX", res.hr);
        AppendLog("Browse tree HRESULT: " + std::string(hrbuf));
        StartBrowseWorker(progId, purpose, "Browse tags (flat fallback)");
        return;
    }

    UpdateTreeCache(res);
    AppendLog("Browse tags: server " + progId + ": " +
              Itos((int)res.flatTags.size()) + " flat tag(s), " +
              Itos((int)res.roots.size()) + " root node(s), " +
              "datatypes resolved=" + Itos(res.typeResolved));
    if (res.truncated)
        AppendLog("Browse tags: flat/truncated result at " + Itos((int)res.flatTags.size()) + " items");
    for (size_t i = 0; i < res.notes.size(); ++i)
        AppendLog("Browse tree note: " + res.notes[i]);

    std::vector<AutoMapTag> selected;
    const char* title = (purpose == 1) ? "Add tag" : "Browse tags";
    if (!ShowBrowseTreeDialog(res, selected, title)) {
        AppendLog(std::string(title) + " cancelled: no config/CSV changes");
        return;
    }
    if (selected.empty()) return;
    RunAutoMapForSelection(progId, selected, title);
}

struct BrowseDialogState {
    const OpcBrowseResult* result;
    std::vector<char> checked;
    std::vector<int> visible;
    HWND hwnd;
    HWND list;
    HWND filter;
    HWND count;
    bool rebuilding;
    bool accepted;
    std::vector<AutoMapTag> selected;

    BrowseDialogState()
        : result(NULL), hwnd(NULL), list(NULL), filter(NULL), count(NULL),
          rebuilding(false), accepted(false) {}
};
static BrowseDialogState g_browseDlg;

static void UpdateBrowseCount() {
    if (!g_browseDlg.count) return;
    int total = g_browseDlg.result ? (int)g_browseDlg.result->tags.size() : 0;
    int shown = (int)g_browseDlg.visible.size();
    int selected = 0;
    for (size_t i = 0; i < g_browseDlg.checked.size(); ++i) {
        if (g_browseDlg.checked[i]) selected++;
    }
    char buf[128];
    sprintf(buf, "Shown: %d / %d, selected: %d", shown, total, selected);
    SetWindowTextA(g_browseDlg.count, buf);
}

static void SetBrowseListCheck(int row, bool checked) {
    if (!g_browseDlg.list) return;
    LVITEM lv;
    memset(&lv, 0, sizeof(lv));
    lv.stateMask = LVIS_STATEIMAGEMASK;
    lv.state = INDEXTOSTATEIMAGEMASK(checked ? 2 : 1);
    SendMessageA(g_browseDlg.list, LVM_SETITEMSTATE, (WPARAM)row, (LPARAM)&lv);
}

static bool BrowseTagMatchesFilter(const AutoMapTag& t, const std::string& lowerFilter) {
    if (lowerFilter.empty()) return true;
    if (ContainsNoCase(BrowseTagName(t), lowerFilter)) return true;
    if (ContainsNoCase(t.itemId, lowerFilter)) return true;
    if (ContainsNoCase(VartypeName(t.vt), lowerFilter)) return true;
    if (ContainsNoCase(BrowseTagMappedType(t.vt), lowerFilter)) return true;
    return false;
}

static void RebuildBrowseList() {
    if (!g_browseDlg.list || !g_browseDlg.result) return;
    g_browseDlg.rebuilding = true;
    SendMessageA(g_browseDlg.list, WM_SETREDRAW, FALSE, 0);
    SendMessageA(g_browseDlg.list, LVM_DELETEALLITEMS, 0, 0);
    g_browseDlg.visible.clear();

    char fbuf[256] = {0};
    if (g_browseDlg.filter) GetWindowTextA(g_browseDlg.filter, fbuf, sizeof(fbuf));
    std::string lowerFilter = ToLowerAscii(fbuf);

    const std::vector<AutoMapTag>& tags = g_browseDlg.result->tags;
    for (size_t i = 0; i < tags.size(); ++i) {
        if (!BrowseTagMatchesFilter(tags[i], lowerFilter)) continue;
        int row = (int)g_browseDlg.visible.size();
        g_browseDlg.visible.push_back((int)i);
        std::string name = BrowseTagName(tags[i]);
        std::string vtName = VartypeName(tags[i].vt);
        std::string modType = BrowseTagMappedType(tags[i].vt);

        LVITEM item;
        memset(&item, 0, sizeof(item));
        item.mask = LVIF_TEXT | LVIF_PARAM | LVIF_STATE;
        item.iItem = row;
        item.iSubItem = 0;
        item.stateMask = LVIS_STATEIMAGEMASK;
        item.state = INDEXTOSTATEIMAGEMASK(g_browseDlg.checked[i] ? 2 : 1);
        item.lParam = (LPARAM)i;
        item.pszText = (LPSTR)name.c_str();
        SendMessageA(g_browseDlg.list, LVM_INSERTITEM, 0, (LPARAM)&item);

        item.mask = LVIF_TEXT;
        item.iSubItem = 1;
        item.pszText = (LPSTR)vtName.c_str();
        SendMessageA(g_browseDlg.list, LVM_SETITEM, 0, (LPARAM)&item);
        item.iSubItem = 2;
        item.pszText = (LPSTR)modType.c_str();
        SendMessageA(g_browseDlg.list, LVM_SETITEM, 0, (LPARAM)&item);
        item.iSubItem = 3;
        item.pszText = (LPSTR)tags[i].itemId.c_str();
        SendMessageA(g_browseDlg.list, LVM_SETITEM, 0, (LPARAM)&item);
    }

    SendMessageA(g_browseDlg.list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_browseDlg.list, NULL, TRUE);
    g_browseDlg.rebuilding = false;
    UpdateBrowseCount();
}

static void SetVisibleBrowseChecked(bool checked) {
    g_browseDlg.rebuilding = true;
    for (size_t row = 0; row < g_browseDlg.visible.size(); ++row) {
        int master = g_browseDlg.visible[row];
        if (master < 0 || master >= (int)g_browseDlg.checked.size()) continue;
        g_browseDlg.checked[master] = checked ? 1 : 0;
        SetBrowseListCheck((int)row, checked);
    }
    g_browseDlg.rebuilding = false;
    UpdateBrowseCount();
}

static LRESULT CALLBACK BrowseTagsDialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_browseDlg.hwnd = hwnd;
            CreateWindowExA(0, "STATIC", "Filter:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 14, 44, 20, hwnd, NULL, g_hInst, NULL);
            g_browseDlg.filter = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE |
                WS_BORDER | ES_AUTOHSCROLL, 55, 10, 440, 24, hwnd, (HMENU)4001, g_hInst, NULL);
            CreateWindowExA(0, "BUTTON", "Select all", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                505, 8, 100, 26, hwnd, (HMENU)4002, g_hInst, NULL);
            CreateWindowExA(0, "BUTTON", "Clear", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                615, 8, 80, 26, hwnd, (HMENU)4003, g_hInst, NULL);

            g_browseDlg.list = CreateWindowExA(WS_EX_CLIENTEDGE, "SysListView32", "",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS,
                10, 44, 740, 430, hwnd, (HMENU)4004, g_hInst, NULL);
            SendMessageA(g_browseDlg.list, LVM_SETEXTENDEDLISTVIEWSTYLE,
                LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT,
                LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);

            LVCOLUMN col;
            memset(&col, 0, sizeof(col));
            col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
            col.cx = 200; col.pszText = (LPSTR)"Tag"; col.iSubItem = 0;
            SendMessageA(g_browseDlg.list, LVM_INSERTCOLUMN, 0, (LPARAM)&col);
            col.cx = 120; col.pszText = (LPSTR)"OPC datatype"; col.iSubItem = 1;
            SendMessageA(g_browseDlg.list, LVM_INSERTCOLUMN, 1, (LPARAM)&col);
            col.cx = 90; col.pszText = (LPSTR)"Modbus type"; col.iSubItem = 2;
            SendMessageA(g_browseDlg.list, LVM_INSERTCOLUMN, 2, (LPARAM)&col);
            col.cx = 300; col.pszText = (LPSTR)"Item ID"; col.iSubItem = 3;
            SendMessageA(g_browseDlg.list, LVM_INSERTCOLUMN, 3, (LPARAM)&col);

            CreateWindowExA(0, "STATIC",
                "Checked tags are auto-mapped first-fit into free Modbus registers.",
                WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 484, 450, 20, hwnd, NULL, g_hInst, NULL);
            g_browseDlg.count = CreateWindowExA(0, "STATIC", "", WS_CHILD | WS_VISIBLE | SS_RIGHT,
                470, 484, 280, 20, hwnd, (HMENU)4007, g_hInst, NULL);
            CreateWindowExA(0, "BUTTON", "OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                540, 514, 90, 28, hwnd, (HMENU)4005, g_hInst, NULL);
            CreateWindowExA(0, "BUTTON", "Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                640, 514, 100, 28, hwnd, (HMENU)4006, g_hInst, NULL);

            RebuildBrowseList();
            return 0;
        }
        case WM_SIZE:
            return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == 4001 && HIWORD(wp) == EN_CHANGE) {
                RebuildBrowseList();
                return 0;
            }
            if (LOWORD(wp) == 4002) { SetVisibleBrowseChecked(true); return 0; }
            if (LOWORD(wp) == 4003) { SetVisibleBrowseChecked(false); return 0; }
            if (LOWORD(wp) == 4005) { // OK
                g_browseDlg.selected.clear();
                if (g_browseDlg.result) {
                    for (size_t i = 0; i < g_browseDlg.result->tags.size(); ++i) {
                        if (i < g_browseDlg.checked.size() && g_browseDlg.checked[i]) {
                            g_browseDlg.selected.push_back(g_browseDlg.result->tags[i]);
                        }
                    }
                }
                if (g_browseDlg.selected.empty()) {
                    MessageBoxA(hwnd, "Select at least one tag (checkbox or Select all).",
                        "Browse tags", MB_OK | MB_ICONINFORMATION);
                    return 0;
                }
                g_browseDlg.accepted = true;
                DestroyWindow(hwnd);
                return 0;
            }
            if (LOWORD(wp) == 4006) { // Cancel
                g_browseDlg.accepted = false;
                DestroyWindow(hwnd);
                return 0;
            }
            return 0;
        case WM_NOTIFY: {
            NMHDR* hdr = (NMHDR*)lp;
            if (hdr && hdr->idFrom == 4004 && hdr->code == LVN_ITEMCHANGED) {
                NMLISTVIEW* nv = (NMLISTVIEW*)lp;
                if (!g_browseDlg.rebuilding && (nv->uChanged & LVIF_STATE) && nv->iItem >= 0) {
                    unsigned int newImg = ((unsigned int)nv->uNewState & LVIS_STATEIMAGEMASK) >> 12;
                    unsigned int oldImg = ((unsigned int)nv->uOldState & LVIS_STATEIMAGEMASK) >> 12;
                    if (newImg != oldImg && (newImg == 1 || newImg == 2)) {
                        LVITEM lv;
                        memset(&lv, 0, sizeof(lv));
                        lv.mask = LVIF_PARAM;
                        lv.iItem = nv->iItem;
                        if (SendMessageA(g_browseDlg.list, LVM_GETITEM, 0, (LPARAM)&lv)) {
                            int idx = (int)lv.lParam;
                            if (idx >= 0 && idx < (int)g_browseDlg.checked.size()) {
                                g_browseDlg.checked[idx] = (newImg == 2) ? 1 : 0;
                                UpdateBrowseCount();
                            }
                        }
                    }
                }
                return 0;
            }
            return 0;
        }
        case WM_CLOSE:
            g_browseDlg.accepted = false;
            DestroyWindow(hwnd);
            return 0;
        default:
            break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static bool RegisterBrowseDialogClass() {
    static bool done = false;
    if (done) return true;
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = BrowseTagsDialogProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = "OpcModbusBrowseTagsDialog";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    done = (RegisterClassA(&wc) != 0);
    return done;
}

static bool ShowBrowseTagsDialog(const OpcBrowseResult& res, std::vector<AutoMapTag>& selected,
                                 const char* titlePrefix) {
    if (!RegisterBrowseDialogClass()) return false;
    g_browseDlg.result = &res;
    g_browseDlg.checked.assign(res.tags.size(), 0);
    g_browseDlg.visible.clear();
    g_browseDlg.selected.clear();
    g_browseDlg.hwnd = NULL;
    g_browseDlg.list = NULL;
    g_browseDlg.filter = NULL;
    g_browseDlg.count = NULL;
    g_browseDlg.rebuilding = false;
    g_browseDlg.accepted = false;

    EnableWindow(g_hwnd, FALSE);
    std::string title = std::string(titlePrefix ? titlePrefix : "Browse tags") + " - " + res.progId;
    HWND dlg = CreateWindowExA(0, "OpcModbusBrowseTagsDialog", title.c_str(),
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 780, 600, g_hwnd, NULL, g_hInst, NULL);
    if (!dlg) {
        EnableWindow(g_hwnd, TRUE);
        g_browseDlg.result = NULL;
        return false;
    }
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);

    MSG msg;
    memset(&msg, 0, sizeof(msg));
    while (IsWindow(dlg)) {
        BOOL r = GetMessage(&msg, NULL, 0, 0);
        if (r <= 0) {
            if (r == 0) PostQuitMessage((int)msg.wParam);
            break;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    if (IsWindow(dlg)) DestroyWindow(dlg);

    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    if (g_browseDlg.accepted) selected = g_browseDlg.selected;
    g_browseDlg.result = NULL;
    g_browseDlg.hwnd = NULL;
    g_browseDlg.list = NULL;
    g_browseDlg.filter = NULL;
    g_browseDlg.count = NULL;
    return g_browseDlg.accepted;
}

// Auto-map preview dialog. BOOL tags can be placed into Coil (or HR) while
// non-BOOL tags always go to HR; different data areas are independent address
// spaces, so Holding 0 and Coil 0 do not collide.
struct PreviewDialogState {
    std::vector<TagMapping> existing;
    std::vector<AutoMapTag> selected;
    AutoMapResult current;
    std::string boolArea;
    HWND list;
    HWND label;
    HWND dlg;
    bool apply;

    PreviewDialogState()
        : list(NULL), label(NULL), dlg(NULL), apply(false) { boolArea = "HR"; }
};
static PreviewDialogState g_previewDlg;

static void PopulateWarnings() {
    if (!g_previewDlg.dlg) return;
    HWND warn = GetDlgItem(g_previewDlg.dlg, 4104);
    if (!warn) return;
    std::string warnText;
    const AutoMapResult& r = g_previewDlg.current;
    for (size_t i = 0; i < r.warnings.size(); ++i) {
        if (!warnText.empty()) warnText += "\r\n";
        warnText += r.warnings[i];
    }
    if (warnText.empty()) warnText = "No skipped tags.";
    SetWindowTextA(warn, warnText.c_str());
}

static void PopulatePreview() {
    if (!g_previewDlg.list) return;
    SendMessageA(g_previewDlg.list, LVM_DELETEALLITEMS, 0, 0);
    const AutoMapResult& r = g_previewDlg.current;
    for (size_t i = 0; i < r.additions.size(); ++i) {
        const TagMapping& t = r.additions[i];
        char addr[32];
        sprintf(addr, "%d", t.address);
        LVITEM item;
        memset(&item, 0, sizeof(item));
        item.mask = LVIF_TEXT;
        item.iItem = (int)i;
        item.iSubItem = 0;
        item.pszText = addr;
        int row = (int)SendMessageA(g_previewDlg.list, LVM_INSERTITEM, 0, (LPARAM)&item);
        if (row >= 0) {
            SetListCellText(g_previewDlg.list, row, 1, t.type.c_str());
            SetListCellText(g_previewDlg.list, row, 2, EffectiveTagArea(t.area).c_str());
            SetListCellText(g_previewDlg.list, row, 3, TagSpanText(t.type).c_str());
            SetListCellText(g_previewDlg.list, row, 4, t.opc_item.c_str());
            SetListCellText(g_previewDlg.list, row, 5, t.description.c_str());
        }
    }
    if (g_previewDlg.label) {
        char title[192];
        sprintf(title, "Proposed Modbus mapping: %d tag(s) to add, %d skipped (BOOL area: %s)",
                (int)r.additions.size(), r.skipped, g_previewDlg.boolArea.c_str());
        SetWindowTextA(g_previewDlg.label, title);
    }
}

static bool RebuildPreview() {
    AutoMapResult am;
    std::string aerr;
    if (!BuildAutoMapArea(g_previewDlg.existing, g_previewDlg.selected,
                          g_previewDlg.boolArea.c_str(), am, aerr)) {
        return false;
    }
    g_previewDlg.current = am;
    PopulatePreview();
    PopulateWarnings();
    return true;
}

static LRESULT CALLBACK AutoMapPreviewProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE:
            return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == 4105) { // HR
                g_previewDlg.boolArea = "HR";
                RebuildPreview();
                return 0;
            }
            if (LOWORD(wp) == 4106) { // Coil
                g_previewDlg.boolArea = "Coil";
                RebuildPreview();
                return 0;
            }
            if (LOWORD(wp) == 4101) { // Apply
                g_previewDlg.apply = !g_previewDlg.current.additions.empty();
                DestroyWindow(hwnd);
                return 0;
            }
            if (LOWORD(wp) == 4102) { // Cancel
                g_previewDlg.apply = false;
                DestroyWindow(hwnd);
                return 0;
            }
            return 0;
        case WM_CLOSE:
            g_previewDlg.apply = false;
            DestroyWindow(hwnd);
            return 0;
        default:
            break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static bool RegisterAutoMapPreviewClass() {
    static bool done = false;
    if (done) return true;
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = AutoMapPreviewProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = "OpcModbusAutoMapPreview";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    done = (RegisterClassA(&wc) != 0);
    return done;
}

static bool ShowAutoMapPreview(const std::vector<TagMapping>& existing,
                              const std::vector<AutoMapTag>& selected,
                              const char* boolArea,
                              AutoMapResult& initialOut) {
    if (!RegisterAutoMapPreviewClass()) return false;
    g_previewDlg.existing = existing;
    g_previewDlg.selected = selected;
    g_previewDlg.boolArea = (boolArea && boolArea[0]) ? boolArea : "HR";
    if (!RebuildPreview()) {
        initialOut = AutoMapResult();
        return false;
    }
    initialOut = g_previewDlg.current;
    g_previewDlg.apply = false;

    EnableWindow(g_hwnd, FALSE);
    HWND dlg = CreateWindowExA(0, "OpcModbusAutoMapPreview", "Auto-map preview",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 700, 560, g_hwnd, NULL, g_hInst, NULL);
    if (!dlg) {
        EnableWindow(g_hwnd, TRUE);
        g_previewDlg.dlg = NULL;
        initialOut = AutoMapResult();
        return false;
    }
    g_previewDlg.dlg = dlg;

    HWND list = CreateWindowExA(WS_EX_CLIENTEDGE, "SysListView32", "",
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS,
        10, 40, 660, 220, dlg, (HMENU)4103, g_hInst, NULL);
    g_previewDlg.list = list;
    SendMessageA(list, LVM_SETEXTENDEDLISTVIEWSTYLE,
        LVS_EX_FULLROWSELECT, LVS_EX_FULLROWSELECT);
    LVCOLUMN col;
    memset(&col, 0, sizeof(col));
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    col.cx = 60; col.pszText = (LPSTR)"Address"; col.iSubItem = 0;
    SendMessageA(list, LVM_INSERTCOLUMN, 0, (LPARAM)&col);
    col.cx = 70; col.pszText = (LPSTR)"Type"; col.iSubItem = 1;
    SendMessageA(list, LVM_INSERTCOLUMN, 1, (LPARAM)&col);
    col.cx = 60; col.pszText = (LPSTR)"Area"; col.iSubItem = 2;
    SendMessageA(list, LVM_INSERTCOLUMN, 2, (LPARAM)&col);
    col.cx = 50; col.pszText = (LPSTR)"Regs"; col.iSubItem = 3;
    SendMessageA(list, LVM_INSERTCOLUMN, 3, (LPARAM)&col);
    col.cx = 200; col.pszText = (LPSTR)"OPC Item"; col.iSubItem = 4;
    SendMessageA(list, LVM_INSERTCOLUMN, 4, (LPARAM)&col);
    col.cx = 180; col.pszText = (LPSTR)"Description"; col.iSubItem = 5;
    SendMessageA(list, LVM_INSERTCOLUMN, 5, (LPARAM)&col);

    g_previewDlg.label = CreateWindowExA(0, "STATIC", "", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 12, 660, 20, dlg, NULL, g_hInst, NULL);

    CreateWindowExA(0, "STATIC", "BOOL area:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 268, 70, 18, dlg, NULL, g_hInst, NULL);
    CreateWindowExA(0, "BUTTON", "HR", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
        90, 266, 60, 20, dlg, (HMENU)4105, g_hInst, NULL);
    CreateWindowExA(0, "BUTTON", "Coil", WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
        160, 266, 60, 20, dlg, (HMENU)4106, g_hInst, NULL);
    CheckRadioButton(dlg, 4105, 4106, g_previewDlg.boolArea == "Coil" ? 4106 : 4105);

    CreateWindowExA(0, "STATIC",
        "Mapped area: HR (holding) / Coil / IR / Discrete. Regs: 1 BOOL/16-bit, 2 32-bit/FLOAT, 4 64-bit/DOUBLE.",
        WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 292, 660, 18, dlg, NULL, g_hInst, NULL);
    CreateWindowExA(0, "STATIC",
        "Word order: 32-bit/FLOAT low word first (base, base+1); 64-bit/DOUBLE w0..w3 low word first. Register write from GUI/service is not implemented.",
        WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 312, 660, 30, dlg, NULL, g_hInst, NULL);
    CreateWindowExA(0, "STATIC", "Skipped tags / warnings:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 346, 400, 18, dlg, NULL, g_hInst, NULL);

    std::string warnText;
    for (size_t i = 0; i < g_previewDlg.current.warnings.size(); ++i) {
        if (!warnText.empty()) warnText += "\r\n";
        warnText += g_previewDlg.current.warnings[i];
    }
    if (warnText.empty()) warnText = "No skipped tags.";
    HWND warn = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", warnText.c_str(),
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        10, 368, 660, 90, dlg, (HMENU)4104, g_hInst, NULL);
    SendMessageA(warn, EM_SETSEL, 0, 0);

    CreateWindowExA(0, "BUTTON", g_previewDlg.current.additions.empty() ? "Close" : "Apply",
        WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
        480, 470, 90, 28, dlg, (HMENU)4101, g_hInst, NULL);
    CreateWindowExA(0, "BUTTON", "Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        580, 470, 90, 28, dlg, (HMENU)4102, g_hInst, NULL);

    PopulatePreview();

    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);

    MSG msg;
    memset(&msg, 0, sizeof(msg));
    while (IsWindow(dlg)) {
        BOOL r = GetMessage(&msg, NULL, 0, 0);
        if (r <= 0) {
            if (r == 0) PostQuitMessage((int)msg.wParam);
            break;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    if (IsWindow(dlg)) DestroyWindow(dlg);

    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    bool apply = g_previewDlg.apply;
    g_previewDlg.dlg = NULL;
    g_previewDlg.list = NULL;
    g_previewDlg.label = NULL;
    initialOut = g_previewDlg.current;
    return apply;
}

static void UpdateBrowseCache(const OpcBrowseResult& res) {
    if (res.error.empty() && !res.tags.empty()) {
        g_browseCache = res;
        g_browseCacheValid = true;
        g_browseCacheProgId = res.progId;
    }
}

static void ApplyAutoMapAdditions(const std::string& progId, const AutoMapResult& am) {
    int minAddr = 65536;
    int maxAddr = -1;
    int inserted = 0;
    for (size_t i = 0; i < am.additions.size(); ++i) {
        TagMapping t = am.additions[i];
        if (!AddTagRow(t)) {
            AppendLog("Auto-map warning: failed to add row for item " + t.opc_item);
            continue;
        }
        inserted++;
        int span = MappingTypeSpan(t.type);
        if (t.address < minAddr) minAddr = t.address;
        if (t.address + span - 1 > maxAddr) maxAddr = t.address + span - 1;
    }
    CollectConfigFromControls(g_cfg);
    UpdateCounter(g_cfg);
    AppendLog("Auto-map: server " + progId + ": added " + Itos(inserted) +
              " tag(s), address range " + Itos(minAddr) + "-" + Itos(maxAddr) +
              " (inclusive), skipped " + Itos(am.skipped));
    if (inserted > 0 && g_hTagList) {
        int lastRow = (int)SendMessageA(g_hTagList, LVM_GETITEMCOUNT, 0, 0) - 1;
        if (lastRow >= 0) FocusTagRow(lastRow);
    }
    if (g_monitoring) RestartMonitoringIfActive();
    else { ResetLiveColumns(); InvalidateRect(g_hTagList, NULL, TRUE); }
}

static void RunAutoMapForSelection(const std::string& progId,
                                   const std::vector<AutoMapTag>& selected,
                                   const char* actionLabel) {
    CollectConfigFromControls(g_cfg);
    AutoMapResult am;
    std::string aerr;
    if (!BuildAutoMapArea(g_cfg.tags, selected, "HR", am, aerr)) {
        AppendLog(std::string(actionLabel) + ": auto-map failed: " + aerr);
        MessageBoxA(g_hwnd, ("Auto-map failed: " + aerr).c_str(),
            actionLabel, MB_OK | MB_ICONERROR);
        return;
    }

    AutoMapResult finalRes;
    bool apply = ShowAutoMapPreview(g_cfg.tags, selected, "HR", finalRes);
    for (size_t i = 0; i < finalRes.notes.size(); ++i) {
        AppendLog("Auto-map note: " + finalRes.notes[i]);
    }
    for (size_t i = 0; i < finalRes.warnings.size(); ++i) {
        AppendLog("Auto-map warning: " + finalRes.warnings[i]);
    }

    if (!apply || finalRes.additions.empty()) {
        if (finalRes.additions.empty()) {
            AppendLog(std::string(actionLabel) + ": server " + progId + ": added 0 tag(s), skipped " +
                      Itos(finalRes.skipped) + "; no registers changed");
        } else {
            AppendLog(std::string(actionLabel) + ": cancelled: server " + progId +
                      ": added 0 tag(s), skipped " +
                      Itos(finalRes.skipped) + "; no registers changed");
        }
        return;
    }

    ApplyAutoMapAdditions(progId, finalRes);
}

static void HandleBrowseResult(const OpcBrowseResult& res) {
    std::string progId = res.progId;
    if (!res.error.empty() || res.tags.empty()) {
        std::string err = res.error.empty() ? "No tags found on OPC server" : res.error;
        unsigned long hr = res.error.empty() ? 0 : res.hr;
        char hrbuf[32];
        sprintf(hrbuf, "0x%08lX", hr);
        AppendLog("Browse tags failed: server " + progId + ": " + err + "; HRESULT=" + hrbuf);
        for (size_t i = 0; i < res.notes.size(); ++i) {
            AppendLog("Browse tags note: " + res.notes[i]);
        }
        std::string msg = "Browse tags failed for " + progId + ".\n\n" + err +
                          "\nHRESULT: " + hrbuf +
                          "\n\nExisting config and CSV were not changed.";
        MessageBoxA(g_hwnd, msg.c_str(), "Browse tags", MB_OK | MB_ICONERROR);
        return;
    }

    UpdateBrowseCache(res);
    AppendLog("Browse tags: server " + progId + ": " + Itos((int)res.tags.size()) +
              " tag(s), branches visited=" + Itos(res.branchCount) +
              ", datatypes resolved=" + Itos(res.typeResolved));
    if (res.truncated) {
        AppendLog("Browse tags: tag list truncated at " + Itos((int)res.tags.size()) + " items");
    }
    for (size_t i = 0; i < res.notes.size(); ++i) {
        AppendLog("Browse tags note: " + res.notes[i]);
    }

    std::vector<AutoMapTag> selected;
    if (!ShowBrowseTagsDialog(res, selected, "Browse tags")) {
        AppendLog("Browse tags cancelled: no config/CSV changes");
        return;
    }
    if (selected.empty()) return;
    RunAutoMapForSelection(progId, selected, "Browse tags");
}

static void HandleAddTagBrowseResult(const OpcBrowseResult& res) {
    std::string progId = res.progId;
    if (!res.error.empty() || res.tags.empty()) {
        std::string err = res.error.empty() ? "No tags found on OPC server" : res.error;
        unsigned long hr = res.error.empty() ? 0 : res.hr;
        char hrbuf[32];
        sprintf(hrbuf, "0x%08lX", hr);
        AppendLog("Add tag: failed to load tags from server " + progId + ": " + err +
                  "; HRESULT=" + hrbuf);
        for (size_t i = 0; i < res.notes.size(); ++i) {
            AppendLog("Add tag note: " + res.notes[i]);
        }
        std::string msg = "Loading tags from " + progId + " failed.\n\n" + err +
                          "\nHRESULT: " + hrbuf +
                          "\n\nExisting tags and manual input were not changed.\n\n"
                          "Open the manual Add tag dialog instead?";
        if (MessageBoxA(g_hwnd, msg.c_str(), "Add tag", MB_YESNO | MB_ICONERROR) == IDYES) {
            OnAddTagManual();
        }
        return;
    }

    UpdateBrowseCache(res);
    AppendLog("Add tag: loaded " + Itos((int)res.tags.size()) + " tag(s) from server " + progId);
    for (size_t i = 0; i < res.notes.size(); ++i) {
        AppendLog("Add tag note: " + res.notes[i]);
    }

    std::vector<AutoMapTag> selected;
    if (!ShowBrowseTagsDialog(res, selected, "Add tag")) {
        AppendLog("Add tag cancelled: no changes");
        return;
    }
    if (selected.empty()) return;
    RunAutoMapForSelection(progId, selected, "Add tag");
}

static void OnAddTag() {
    if (!g_hwnd) return;
    if (InterlockedCompareExchange(&g_browseRunning, 1, 0) != 0) return;

    CollectConfigFromControls(g_cfg);
    std::string progId = GetOpcComboText();
    if (progId.empty()) {
        InterlockedExchange(&g_browseRunning, 0);
        AppendLog("Add tag: OPC ProgID is empty; existing tags unchanged");
        MessageBoxA(g_hwnd,
            "OPC DA Server ProgID is empty. Select or enter a server first.\n"
            "Existing tags were not changed.",
            "Add tag", MB_OK | MB_ICONINFORMATION);
        return;
    }
    ResetStaleBrowseCaches(progId);

    if (g_browseTreeCacheValid && ProgIdEquals(g_browseTreeCacheProgId, progId) &&
        (!g_browseTreeCache.flatTags.empty() || !g_browseTreeCache.roots.empty())) {
        InterlockedExchange(&g_browseRunning, 0);
        AppendLog("Add tag: using cached tree for " + progId + " (" +
                  Itos((int)g_browseTreeCache.flatTags.size()) + " flat tag(s))");
        HandleTreeBrowseResult(g_browseTreeCache, 1);
        return;
    }

    if (g_browseCacheValid && ProgIdEquals(g_browseCacheProgId, progId) &&
        !g_browseCache.tags.empty()) {
        InterlockedExchange(&g_browseRunning, 0);
        AppendLog("Add tag: using loaded flat tag list for server " + progId + " (" +
                  Itos((int)g_browseCache.tags.size()) + " tag(s))");
        HandleAddTagBrowseResult(g_browseCache);
        return;
    }

    StartTreeBrowseWorker(progId, 1, "Add tag: loading tags from");
}

// ---------------------------------------------------------------------------
// Area Map dialog: per-area ranges/overlaps based on BuildTagRangeReport.
// Read-only; double-click or "Show in main table" highlights a main-table row.
// ---------------------------------------------------------------------------
struct AreaMapDialogState {
    HWND hwnd;
    HWND summary;
    HWND detail;
    HWND status;
    std::vector<TagMapping> rows;
    std::vector<TagRangeIssue> issues;
    HBRUSH redBrush;

    AreaMapDialogState() : hwnd(NULL), summary(NULL), detail(NULL), status(NULL),
                          redBrush(NULL) {}
};
static AreaMapDialogState g_areaMap;

static std::string AreaMapEndText(const TagMapping& t) {
    int span = 0;
    if (!IsKnownMappingType(t.type, span)) return "—";
    if (t.address < 0) return "—";
    if (t.address + span - 1 > 65535) return ">65535";
    char buf[32];
    sprintf(buf, "%d", t.address + span - 1);
    return buf;
}

static void AreaMapPopulateSummary() {
    if (!g_areaMap.summary) return;
    SendMessageA(g_areaMap.summary, LVM_DELETEALLITEMS, 0, 0);
    const char* areas[4] = { "HR", "IR", "Coil", "Discrete" };
    for (int a = 0; a < 4; ++a) {
        int count = 0, errors = 0, minAddr = 65536, maxEnd = -1;
        for (size_t i = 0; i < g_areaMap.rows.size(); ++i) {
            if (EffectiveTagArea(g_areaMap.rows[i].area) != areas[a]) continue;
            count++;
            int span = 0;
            if (IsKnownMappingType(g_areaMap.rows[i].type, span) && g_areaMap.rows[i].address >= 0) {
                int end = g_areaMap.rows[i].address + span - 1;
                if (g_areaMap.rows[i].address < minAddr) minAddr = g_areaMap.rows[i].address;
                if (end > maxEnd) maxEnd = end;
            }
        }
        for (size_t i = 0; i < g_areaMap.rows.size(); ++i) {
            if (EffectiveTagArea(g_areaMap.rows[i].area) != areas[a]) continue;
            if (i < g_areaMap.issues.size() && g_areaMap.issues[i].error) errors++;
        }
        char minText[32], maxText[32];
        if (count == 0) { strcpy(minText, "-"); strcpy(maxText, "-"); }
        else { sprintf(minText, "%d", minAddr); sprintf(maxText, "%d", maxEnd); }
        char rowText[64];
        sprintf(rowText, "%s", areas[a]);
        LVITEM item;
        memset(&item, 0, sizeof(item));
        item.mask = LVIF_TEXT;
        item.iItem = a;
        item.iSubItem = 0;
        item.pszText = rowText;
        SendMessageA(g_areaMap.summary, LVM_INSERTITEM, 0, (LPARAM)&item);
        item.iSubItem = 1;
        {
            char buf[32];
            sprintf(buf, "%d", count);
            item.pszText = buf;
        }
        SendMessageA(g_areaMap.summary, LVM_SETITEM, 0, (LPARAM)&item);
        item.iSubItem = 2;
        item.pszText = minText;
        SendMessageA(g_areaMap.summary, LVM_SETITEM, 0, (LPARAM)&item);
        item.iSubItem = 3;
        item.pszText = maxText;
        SendMessageA(g_areaMap.summary, LVM_SETITEM, 0, (LPARAM)&item);
        item.iSubItem = 4;
        {
            char buf[32];
            sprintf(buf, "%d", errors);
            item.pszText = buf;
        }
        SendMessageA(g_areaMap.summary, LVM_SETITEM, 0, (LPARAM)&item);
    }
}

static void AreaMapPopulateDetail() {
    if (!g_areaMap.detail) return;
    SendMessageA(g_areaMap.detail, LVM_DELETEALLITEMS, 0, 0);
    for (size_t i = 0; i < g_areaMap.rows.size(); ++i) {
        const TagMapping& t = g_areaMap.rows[i];
        int span = 0;
        if (!IsKnownMappingType(t.type, span)) span = 0;
        char addr[32], spanText[16];
        sprintf(addr, "%d", t.address);
        sprintf(spanText, "%d", span);
        LVITEM item;
        memset(&item, 0, sizeof(item));
        item.mask = LVIF_TEXT;
        item.iItem = (int)i;
        item.iSubItem = 0;
        item.pszText = addr;
        SendMessageA(g_areaMap.detail, LVM_INSERTITEM, 0, (LPARAM)&item);

        struct Cell { int col; std::string text; };
        Cell cells[6] = {
            { 1, EffectiveTagArea(t.area) },
            { 2, t.type },
            { 3, spanText },
            { 4, AreaMapEndText(t) },
            { 5, t.opc_item },
            { 6, (i < g_areaMap.issues.size()) ? g_areaMap.issues[i].status : "OK" }
        };
        for (int c = 0; c < 6; ++c) {
            item.iSubItem = cells[c].col;
            item.pszText = const_cast<char*>(cells[c].text.c_str());
            SendMessageA(g_areaMap.detail, LVM_SETITEM, 0, (LPARAM)&item);
        }
    }
}

static void AreaMapSelectMainRow(int row) {
    if (!g_hTagList || row < 0) return;
    LVITEM item;
    memset(&item, 0, sizeof(item));
    item.mask = LVIS_SELECTED | LVIS_FOCUSED;
    item.stateMask = LVIS_SELECTED | LVIS_FOCUSED;
    item.iItem = row;
    SendMessageA(g_hTagList, LVM_SETITEMSTATE, (WPARAM)row, (LPARAM)&item);
    SendMessageA(g_hTagList, LVM_ENSUREVISIBLE, (WPARAM)row, TRUE);
    SetFocus(g_hTagList);
}

static int AreaMapFindMainRow(int row) {
    if (row < 0 || row >= (int)g_areaMap.rows.size()) return -1;
    const TagMapping& t = g_areaMap.rows[row];
    int count = (int)SendMessageA(g_hTagList, LVM_GETITEMCOUNT, 0, 0);
    for (int i = 0; i < count; ++i) {
        if (GetListCellText(g_hTagList, i, 0) != Itos(t.address)) continue;
        if (GetListCellText(g_hTagList, i, 1) != t.type) continue;
        if (GetListCellText(g_hTagList, i, 2) != EffectiveTagArea(t.area)) continue;
        if (GetListCellText(g_hTagList, i, 8) != t.opc_item) continue;
        return i;
    }
    return -1;
}

static void AreaMapShowSelected() {
    if (!g_areaMap.detail) return;
    int row = (int)SendMessageA(g_areaMap.detail, LVM_GETNEXTITEM, -1, LVNI_SELECTED);
    if (row < 0) {
        MessageBoxA(g_areaMap.hwnd, "Select a row in the detail table first.",
            "Area Map", MB_OK | MB_ICONINFORMATION);
        return;
    }
    int mainRow = AreaMapFindMainRow(row);
    if (mainRow >= 0) {
        AreaMapSelectMainRow(mainRow);
        if (g_areaMap.status) {
            SetWindowTextA(g_areaMap.status,
                ("Row " + Itos(row + 1) + " -> main table row " + Itos(mainRow + 1) + " selected.").c_str());
        }
    } else {
        AppendLog("Area Map: row " + Itos(row + 1) + " not found in the main tag table.");
        MessageBoxA(g_areaMap.hwnd, "This tag is not present in the main table.",
            "Area Map", MB_OK | MB_ICONINFORMATION);
    }
}

static void AreaMapHighlightErrors() {
    if (!g_areaMap.detail) return;
    for (size_t i = 0; i < g_areaMap.issues.size(); ++i) {
        if (!g_areaMap.issues[i].error) continue;
        LVITEM item;
        memset(&item, 0, sizeof(item));
        item.mask = LVIS_SELECTED;
        item.stateMask = LVIS_SELECTED;
        item.iItem = (int)i;
        SendMessageA(g_areaMap.detail, LVM_SETITEMSTATE, (WPARAM)i, (LPARAM)&item);
    }
}

static LRESULT CALLBACK AreaMapDialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            g_areaMap.hwnd = hwnd;
            CreateWindowExA(0, "STATIC", "Area summary", WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 10, 400, 18, hwnd, NULL, g_hInst, NULL);
            g_areaMap.summary = CreateWindowExA(WS_EX_CLIENTEDGE, "SysListView32", "",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS,
                10, 30, 880, 110, hwnd, (HMENU)4301, g_hInst, NULL);
            SendMessageA(g_areaMap.summary, LVM_SETEXTENDEDLISTVIEWSTYLE,
                LVS_EX_FULLROWSELECT, LVS_EX_FULLROWSELECT);
            LVCOLUMN col;
            memset(&col, 0, sizeof(col));
            col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
            col.cx = 140; col.pszText = (LPSTR)"Area"; col.iSubItem = 0;
            SendMessageA(g_areaMap.summary, LVM_INSERTCOLUMN, 0, (LPARAM)&col);
            col.cx = 80; col.pszText = (LPSTR)"Tags"; col.iSubItem = 1;
            SendMessageA(g_areaMap.summary, LVM_INSERTCOLUMN, 1, (LPARAM)&col);
            col.cx = 110; col.pszText = (LPSTR)"Start"; col.iSubItem = 2;
            SendMessageA(g_areaMap.summary, LVM_INSERTCOLUMN, 2, (LPARAM)&col);
            col.cx = 110; col.pszText = (LPSTR)"End"; col.iSubItem = 3;
            SendMessageA(g_areaMap.summary, LVM_INSERTCOLUMN, 3, (LPARAM)&col);
            col.cx = 100; col.pszText = (LPSTR)"Errors"; col.iSubItem = 4;
            SendMessageA(g_areaMap.summary, LVM_INSERTCOLUMN, 4, (LPARAM)&col);

            CreateWindowExA(0, "STATIC", "Tag ranges (red = overlap/out-of-range)",
                WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 150, 600, 18, hwnd, NULL, g_hInst, NULL);
            g_areaMap.detail = CreateWindowExA(WS_EX_CLIENTEDGE, "SysListView32", "",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS,
                10, 170, 880, 360, hwnd, (HMENU)4302, g_hInst, NULL);
            SendMessageA(g_areaMap.detail, LVM_SETEXTENDEDLISTVIEWSTYLE,
                LVS_EX_FULLROWSELECT, LVS_EX_FULLROWSELECT);
            col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
            col.cx = 70; col.pszText = (LPSTR)"Area"; col.iSubItem = 0;
            SendMessageA(g_areaMap.detail, LVM_INSERTCOLUMN, 0, (LPARAM)&col);
            col.cx = 70; col.pszText = (LPSTR)"Address"; col.iSubItem = 1;
            SendMessageA(g_areaMap.detail, LVM_INSERTCOLUMN, 1, (LPARAM)&col);
            col.cx = 90; col.pszText = (LPSTR)"Type"; col.iSubItem = 2;
            SendMessageA(g_areaMap.detail, LVM_INSERTCOLUMN, 2, (LPARAM)&col);
            col.cx = 50; col.pszText = (LPSTR)"Span"; col.iSubItem = 3;
            SendMessageA(g_areaMap.detail, LVM_INSERTCOLUMN, 3, (LPARAM)&col);
            col.cx = 80; col.pszText = (LPSTR)"End"; col.iSubItem = 4;
            SendMessageA(g_areaMap.detail, LVM_INSERTCOLUMN, 4, (LPARAM)&col);
            col.cx = 280; col.pszText = (LPSTR)"OPC Item"; col.iSubItem = 5;
            SendMessageA(g_areaMap.detail, LVM_INSERTCOLUMN, 5, (LPARAM)&col);
            col.cx = 360; col.pszText = (LPSTR)"Status"; col.iSubItem = 6;
            SendMessageA(g_areaMap.detail, LVM_INSERTCOLUMN, 6, (LPARAM)&col);

            g_areaMap.status = CreateWindowExA(0, "STATIC", "",
                WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 540, 880, 34, hwnd, NULL, g_hInst, NULL);
            CreateWindowExA(0, "BUTTON", "Show in main table", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                10, 580, 180, 30, hwnd, (HMENU)4303, g_hInst, NULL);
            CreateWindowExA(0, "BUTTON", "Close", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                200, 580, 100, 30, hwnd, (HMENU)4304, g_hInst, NULL);

            CollectConfigFromControls(g_cfg);
            g_areaMap.rows = g_cfg.tags;
            std::string err;
            BuildTagRangeReport(g_areaMap.rows, g_areaMap.issues);
            AreaMapPopulateSummary();
            AreaMapPopulateDetail();
            AreaMapHighlightErrors();
            if (g_areaMap.status) SetWindowTextA(g_areaMap.status, "Error rows are highlighted (selected). Double-click a row to select it in the main table.");
            return 0;
        }
        case WM_SIZE:
            return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == 4303) { AreaMapShowSelected(); return 0; }
            if (LOWORD(wp) == 4304) { DestroyWindow(hwnd); return 0; }
            return 0;
        case WM_NOTIFY: {
            NMHDR* hdr = (NMHDR*)lp;
            if (hdr && hdr->idFrom == 4302 && hdr->code == NM_DBLCLK) {
                NMITEMACTIVATE* nm = (NMITEMACTIVATE*)lp;
                if (nm->iItem >= 0) AreaMapShowSelected();
                return 0;
            }
            return 0;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        default:
            break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static bool RegisterAreaMapDialogClass() {
    static bool done = false;
    if (done) return true;
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = AreaMapDialogProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = "OpcModbusAreaMapDialog";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    done = (RegisterClassA(&wc) != 0);
    return done;
}

static void OnAreaMap() {
    if (!g_hwnd) return;
    if (!RegisterAreaMapDialogClass()) return;
    EnableWindow(g_hwnd, FALSE);
    HWND dlg = CreateWindowExA(0, "OpcModbusAreaMapDialog", "Area Map",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 920, 640, g_hwnd, NULL, g_hInst, NULL);
    if (!dlg) {
        EnableWindow(g_hwnd, TRUE);
        return;
    }
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);
    MSG msg;
    memset(&msg, 0, sizeof(msg));
    while (IsWindow(dlg)) {
        BOOL r = GetMessage(&msg, NULL, 0, 0);
        if (r <= 0) {
            if (r == 0) PostQuitMessage((int)msg.wParam);
            break;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    if (IsWindow(dlg)) DestroyWindow(dlg);
    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
}

// ---------------------------------------------------------------------------
// Main window layout (single geometry function used on every WM_SIZE).
// All rectangle math lives in include/ui_layout.h so it can be unit-tested
// offline; this file only measures text with the current HFONT and applies
// the resulting rectangles through a single deferred-position batch.
// ---------------------------------------------------------------------------
typedef UiLayoutMetrics UiMetrics;

static HFONT GetUiFont(HWND hwnd) {
    HFONT font = (HFONT)SendMessageA(hwnd, WM_GETFONT, 0, 0);
    if (!font && g_hTagList) font = (HFONT)SendMessageA(g_hTagList, WM_GETFONT, 0, 0);
    if (!font) font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    return font;
}

static void GetUiMetrics(HWND hwnd, UiMetrics& m) {
    TEXTMETRICA tm;
    memset(&tm, 0, sizeof(tm));
    HDC dc = GetDC(hwnd);
    if (dc) {
        HFONT font = GetUiFont(hwnd);
        HGDIOBJ old = font ? SelectObject(dc, font) : NULL;
        GetTextMetricsA(dc, &tm);
        if (old) SelectObject(dc, old);
        ReleaseDC(hwnd, dc);
    }
    int lineH = tm.tmHeight > 0 ? (int)tm.tmHeight : 13;
    int aveW = tm.tmAveCharWidth > 0 ? (int)tm.tmAveCharWidth : 6;
    m.lineH = lineH;
    m.editH = lineH + 10;
    if (m.editH < 22) m.editH = 22;
    m.btnH = lineH + 14;
    if (m.btnH < 28) m.btnH = 28;
    m.gap = lineH / 3;
    if (m.gap < 4) m.gap = 4;
    if (m.gap > 8) m.gap = 8;
    m.margin = aveW + 2;
    if (m.margin < 8) m.margin = 8;
    if (m.margin > 12) m.margin = 12;
    m.logH = lineH * 10;
    if (m.logH < 100) m.logH = 100;
    if (m.logH > 180) m.logH = 180;
    m.counterH = lineH + 6;
    m.padX = lineH;
    if (m.padX < 10) m.padX = 10;
    if (m.padX > 16) m.padX = 16;
}

static int UiTextWidth(HWND hwnd, const char* text) {
    if (!text) return 0;
    HDC dc = GetDC(hwnd);
    if (!dc) return (int)strlen(text) * 7;
    HFONT font = GetUiFont(hwnd);
    HGDIOBJ old = font ? SelectObject(dc, font) : NULL;
    SIZE sz;
    memset(&sz, 0, sizeof(sz));
    GetTextExtentPoint32A(dc, text, (int)strlen(text), &sz);
    if (old) SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
    return sz.cx;
}

static int UiButtonWidth(HWND hwnd, const char* text, const UiMetrics& m) {
    int w = UiTextWidth(hwnd, text) + 2 * m.padX;
    if (w < 60) w = 60;
    return w;
}

static void MeasureUiStrings(HWND hwnd, const UiMetrics& m,
                             int labelW[UI_LBL_COUNT],
                             int btnW[UI_BTN_COUNT]) {
    labelW[UI_LBL_OPC] = UiTextWidth(hwnd, "OPC DA Server:");
    labelW[UI_LBL_COM] = UiTextWidth(hwnd, "COM port:");
    labelW[UI_LBL_BAUD] = UiTextWidth(hwnd, "Baud:");
    labelW[UI_LBL_DATA] = UiTextWidth(hwnd, "Data:");
    labelW[UI_LBL_STOP] = UiTextWidth(hwnd, "Stop:");
    labelW[UI_LBL_PARITY] = UiTextWidth(hwnd, "Parity:");
    labelW[UI_LBL_SLAVE] = UiTextWidth(hwnd, "Slave ID:");
    labelW[UI_LBL_POLL] = UiTextWidth(hwnd, "Poll interval (ms):");
    labelW[UI_LBL_TAGS] = UiTextWidth(hwnd, "Tags:");
    labelW[UI_LBL_SERVICE] = UiTextWidth(hwnd, "Service:");

    btnW[UI_BTN_LIST] = UiButtonWidth(hwnd, "List servers", m);
    btnW[UI_BTN_BROWSE] = UiButtonWidth(hwnd, "Browse tags", m);
    btnW[UI_BTN_MONITOR] = UiButtonWidth(hwnd, "Start monitoring", m);
    btnW[UI_BTN_AREA] = UiButtonWidth(hwnd, "Area Map", m);
    btnW[UI_BTN_TEST] = UiButtonWidth(hwnd, "Test connection", m);
    btnW[UI_BTN_ADD] = UiButtonWidth(hwnd, "Add tag", m);
    btnW[UI_BTN_EDIT] = UiButtonWidth(hwnd, "Edit tag", m);
    btnW[UI_BTN_REMOVE] = UiButtonWidth(hwnd, "Remove tag", m);
    btnW[UI_BTN_LOAD] = UiButtonWidth(hwnd, "Load CSV", m);
    btnW[UI_BTN_EXPORT] = UiButtonWidth(hwnd, "Export CSV", m);
    btnW[UI_BTN_SAVE] = UiButtonWidth(hwnd, "Save config", m);
    btnW[UI_BTN_INSTALL] = UiButtonWidth(hwnd, "Install service", m);
    btnW[UI_BTN_START] = UiButtonWidth(hwnd, "Start service", m);
    btnW[UI_BTN_STOP] = UiButtonWidth(hwnd, "Stop service", m);
    btnW[UI_BTN_STATUS] = UiButtonWidth(hwnd, "Status", m);
    btnW[UI_BTN_UNINSTALL] = UiButtonWidth(hwnd, "Uninstall service", m);
}

static void GetMinClientSize(HWND hwnd, int& minW, int& minH) {
    UiMetrics m;
    GetUiMetrics(hwnd, m);
    int labelW[UI_LBL_COUNT];
    int btnW[UI_BTN_COUNT];
    MeasureUiStrings(hwnd, m, labelW, btnW);
    ComputeMinClientSize(m, labelW, btnW, minW, minH);
}

static HDWP DeferPlace(HDWP hdwp, HWND h, const UiRect& r) {
    if (!hdwp || !h || !IsWindow(h)) return hdwp;
    HDWP next = DeferWindowPos(hdwp, h, NULL, r.x, r.y, r.w, r.h,
                               SWP_NOZORDER | SWP_NOACTIVATE);
    return next ? next : hdwp;
}

static void LayoutMainWindow(HWND hwnd, int w, int h) {
    if (!hwnd || w <= 0 || h <= 0 || !g_hTagList) return;
    UiMetrics m;
    GetUiMetrics(hwnd, m);
    int labelW[UI_LBL_COUNT];
    int btnW[UI_BTN_COUNT];
    MeasureUiStrings(hwnd, m, labelW, btnW);
    UiMainLayout L;
    ComputeMainLayout(m, w, h, labelW, btnW, L);

    HDWP hdwp = BeginDeferWindowPos(40);
    if (!hdwp) return;
    hdwp = DeferPlace(hdwp, g_hOpcLabel, L.opcLabel);
    hdwp = DeferPlace(hdwp, g_hOpcCombo, L.opcCombo);
    hdwp = DeferPlace(hdwp, g_hListBtn, L.listServersBtn);
    hdwp = DeferPlace(hdwp, g_hBrowseTagsBtn, L.browseTagsBtn);
    hdwp = DeferPlace(hdwp, g_hMonitorBtn, L.monitorBtn);
    hdwp = DeferPlace(hdwp, g_hAreaMapBtn, L.areaMapBtn);

    hdwp = DeferPlace(hdwp, g_hComLabel, L.comLabel);
    hdwp = DeferPlace(hdwp, g_hComCombo, L.comCombo);
    hdwp = DeferPlace(hdwp, g_hBaudLabel, L.baudLabel);
    hdwp = DeferPlace(hdwp, g_hBaudEdit, L.baudEdit);
    hdwp = DeferPlace(hdwp, g_hDataLabel, L.dataLabel);
    hdwp = DeferPlace(hdwp, g_hDataEdit, L.dataEdit);
    hdwp = DeferPlace(hdwp, g_hStopLabel, L.stopLabel);
    hdwp = DeferPlace(hdwp, g_hStopEdit, L.stopEdit);
    hdwp = DeferPlace(hdwp, g_hParityLabel, L.parityLabel);
    hdwp = DeferPlace(hdwp, g_hParityCombo, L.parityCombo);

    hdwp = DeferPlace(hdwp, g_hSlaveLabel, L.slaveLabel);
    hdwp = DeferPlace(hdwp, g_hSlaveEdit, L.slaveEdit);
    hdwp = DeferPlace(hdwp, g_hPollLabel, L.pollLabel);
    hdwp = DeferPlace(hdwp, g_hPollEdit, L.pollEdit);
    hdwp = DeferPlace(hdwp, g_hTestBtn, L.testConnBtn);

    hdwp = DeferPlace(hdwp, g_hTagsLabel, L.tagsLabel);
    hdwp = DeferPlace(hdwp, g_hTagList, L.tagList);

    hdwp = DeferPlace(hdwp, g_hTagAdd, L.addBtn);
    hdwp = DeferPlace(hdwp, g_hTagEdit, L.editBtn);
    hdwp = DeferPlace(hdwp, g_hTagRemove, L.removeBtn);
    hdwp = DeferPlace(hdwp, g_hTagLoad, L.loadBtn);
    hdwp = DeferPlace(hdwp, g_hTagExport, L.exportBtn);
    hdwp = DeferPlace(hdwp, g_hSaveCfg, L.saveBtn);

    hdwp = DeferPlace(hdwp, g_hServiceLabel, L.serviceLabel);
    hdwp = DeferPlace(hdwp, g_hInstall, L.installBtn);
    hdwp = DeferPlace(hdwp, g_hStart, L.startBtn);
    hdwp = DeferPlace(hdwp, g_hStop, L.stopBtn);
    hdwp = DeferPlace(hdwp, g_hStatus, L.statusBtn);
    hdwp = DeferPlace(hdwp, g_hUninstall, L.uninstallBtn);

    hdwp = DeferPlace(hdwp, g_hLog, L.logEdit);
    hdwp = DeferPlace(hdwp, g_hCounter, L.counter);
    EndDeferWindowPos(hdwp);
}

static void CreateControls(HWND hwnd) {
    g_hwnd = hwnd;

    g_hOpcLabel = CreateWindowExA(0, "STATIC", "OPC DA Server:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 10, 120, 20, hwnd, NULL, g_hInst, NULL);
    g_hOpcCombo = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP |
        CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL,
        140, 8, 380, 240, hwnd, (HMENU)IDC_OPC_PROGID_EDIT, g_hInst, NULL);
    g_hListBtn = CreateWindowExA(0, "BUTTON", "List servers", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        540, 8, 140, 26, hwnd, (HMENU)IDC_LIST_SERVERS_BTN, g_hInst, NULL);
    g_hBrowseTagsBtn = CreateWindowExA(0, "BUTTON", "Browse tags", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        690, 8, 140, 26, hwnd, (HMENU)IDC_BROWSE_TAGS_BTN, g_hInst, NULL);
    g_hMonitorBtn = CreateWindowExA(0, "BUTTON", "Start monitoring", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        840, 8, 160, 26, hwnd, (HMENU)IDC_MONITOR_BTN, g_hInst, NULL);
    g_hAreaMapBtn = CreateWindowExA(0, "BUTTON", "Area Map", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        1010, 8, 140, 26, hwnd, (HMENU)IDC_AREA_MAP_BTN, g_hInst, NULL);

    g_hComLabel = CreateWindowExA(0, "STATIC", "COM port:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 42, 70, 20, hwnd, NULL, g_hInst, NULL);
    g_hComCombo = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        90, 40, 100, 200, hwnd, (HMENU)IDC_COM_PORT_COMBO, g_hInst, NULL);
    g_hBaudLabel = CreateWindowExA(0, "STATIC", "Baud:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        200, 42, 40, 20, hwnd, NULL, g_hInst, NULL);
    g_hBaudEdit = CreateWindowExA(0, "EDIT", "9600", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        250, 38, 70, 22, hwnd, (HMENU)IDC_BAUD_EDIT, g_hInst, NULL);
    g_hDataLabel = CreateWindowExA(0, "STATIC", "Data:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        330, 42, 40, 20, hwnd, NULL, g_hInst, NULL);
    g_hDataEdit = CreateWindowExA(0, "EDIT", "8", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        380, 38, 40, 22, hwnd, (HMENU)IDC_DATABITS_EDIT, g_hInst, NULL);
    g_hStopLabel = CreateWindowExA(0, "STATIC", "Stop:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        430, 42, 40, 20, hwnd, NULL, g_hInst, NULL);
    g_hStopEdit = CreateWindowExA(0, "EDIT", "1", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        480, 38, 40, 22, hwnd, (HMENU)IDC_STOPBITS_EDIT, g_hInst, NULL);
    g_hParityLabel = CreateWindowExA(0, "STATIC", "Parity:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        530, 42, 50, 20, hwnd, NULL, g_hInst, NULL);
    g_hParityCombo = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWN,
        590, 38, 70, 120, hwnd, (HMENU)IDC_PARITY_COMBO, g_hInst, NULL);
    SendMessageA(g_hParityCombo, CB_ADDSTRING, 0, (LPARAM)"N");
    SendMessageA(g_hParityCombo, CB_ADDSTRING, 0, (LPARAM)"E");
    SendMessageA(g_hParityCombo, CB_ADDSTRING, 0, (LPARAM)"O");
    SendMessageA(g_hParityCombo, CB_SETCURSEL, 0, 0);

    g_hSlaveLabel = CreateWindowExA(0, "STATIC", "Slave ID:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 74, 70, 20, hwnd, NULL, g_hInst, NULL);
    g_hSlaveEdit = CreateWindowExA(0, "EDIT", "1", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        90, 72, 60, 22, hwnd, (HMENU)IDC_SLAVEID_EDIT, g_hInst, NULL);
    g_hPollLabel = CreateWindowExA(0, "STATIC", "Poll interval (ms):", WS_CHILD | WS_VISIBLE | SS_LEFT,
        170, 74, 130, 20, hwnd, NULL, g_hInst, NULL);
    g_hPollEdit = CreateWindowExA(0, "EDIT", "1000", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        310, 72, 100, 22, hwnd, (HMENU)IDC_POLL_EDIT, g_hInst, NULL);
    g_hTestBtn = CreateWindowExA(0, "BUTTON", "Test connection", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        430, 68, 160, 30, hwnd, (HMENU)IDC_TEST_CONN_BTN, g_hInst, NULL);

    g_hTagsLabel = CreateWindowExA(0, "STATIC", "Tags:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 108, 120, 20, hwnd, NULL, g_hInst, NULL);
    // No LVS_SORTASCENDING: rows keep config/CSV order and row indexes stay
    // stable when subitems are written after insertion.
    g_hTagList = CreateWindowExA(0, "SysListView32", "", WS_CHILD | WS_VISIBLE | WS_BORDER |
        LVS_REPORT | LVS_SHOWSELALWAYS,
        10, 128, 1180, 260, hwnd, (HMENU)IDC_TAG_LISTVIEW, g_hInst, NULL);

    LVCOLUMN col;
    memset(&col, 0, sizeof(col));
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;

    col.cx = 55; col.pszText = (LPSTR)"Address"; col.iSubItem = 0;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 0, (LPARAM)&col);
    col.cx = 70; col.pszText = (LPSTR)"Type"; col.iSubItem = 1;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 1, (LPARAM)&col);
    col.cx = 55; col.pszText = (LPSTR)"Area"; col.iSubItem = 2;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 2, (LPARAM)&col);
    col.cx = 45; col.pszText = (LPSTR)"Regs"; col.iSubItem = 3;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 3, (LPARAM)&col);
    col.cx = 35; col.pszText = (LPSTR)"RO"; col.iSubItem = 4;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 4, (LPARAM)&col);
    col.cx = 75; col.pszText = (LPSTR)"Max"; col.iSubItem = 5;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 5, (LPARAM)&col);
    col.cx = 95; col.pszText = (LPSTR)"Fault mode"; col.iSubItem = 6;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 6, (LPARAM)&col);
    col.cx = 85; col.pszText = (LPSTR)"Fault value"; col.iSubItem = 7;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 7, (LPARAM)&col);
    col.cx = 210; col.pszText = (LPSTR)"OPC Item"; col.iSubItem = 8;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 8, (LPARAM)&col);
    col.cx = 190; col.pszText = (LPSTR)"Description"; col.iSubItem = 9;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 9, (LPARAM)&col);
    col.cx = 35; col.pszText = (LPSTR)"En"; col.iSubItem = 10;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 10, (LPARAM)&col);
    col.cx = 90; col.pszText = (LPSTR)"OPC Value"; col.iSubItem = 11;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 11, (LPARAM)&col);
    col.cx = 170; col.pszText = (LPSTR)"Quality / Status"; col.iSubItem = 12;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 12, (LPARAM)&col);
    col.cx = 160; col.pszText = (LPSTR)"Protection"; col.iSubItem = 13;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 13, (LPARAM)&col);
    col.cx = 100; col.pszText = (LPSTR)"Modbus Value"; col.iSubItem = 14;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 14, (LPARAM)&col);

    g_hTagAdd = CreateWindowExA(0, "BUTTON", "Add tag", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        10, 380, 85, 28, hwnd, (HMENU)IDC_TAG_ADD_BTN, g_hInst, NULL);
    g_hTagEdit = CreateWindowExA(0, "BUTTON", "Edit tag", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        100, 380, 85, 28, hwnd, (HMENU)IDC_TAG_EDIT_BTN, g_hInst, NULL);
    g_hTagRemove = CreateWindowExA(0, "BUTTON", "Remove tag", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        190, 380, 95, 28, hwnd, (HMENU)IDC_TAG_REMOVE_BTN, g_hInst, NULL);
    g_hTagLoad = CreateWindowExA(0, "BUTTON", "Load CSV", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        290, 380, 95, 28, hwnd, (HMENU)IDC_TAG_LOAD_CSV_BTN, g_hInst, NULL);
    g_hTagExport = CreateWindowExA(0, "BUTTON", "Export CSV", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        390, 380, 105, 28, hwnd, (HMENU)IDC_TAG_EXPORT_CSV_BTN, g_hInst, NULL);
    g_hSaveCfg = CreateWindowExA(0, "BUTTON", "Save config", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        500, 380, 125, 28, hwnd, (HMENU)IDC_SAVE_CONFIG_BTN, g_hInst, NULL);

    g_hServiceLabel = CreateWindowExA(0, "STATIC", "Service:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 420, 120, 20, hwnd, NULL, g_hInst, NULL);
    g_hInstall = CreateWindowExA(0, "BUTTON", "Install service", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        10, 445, 140, 28, hwnd, (HMENU)IDC_INSTALL_SVC_BTN, g_hInst, NULL);
    g_hStart = CreateWindowExA(0, "BUTTON", "Start service", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        160, 445, 120, 28, hwnd, (HMENU)IDC_START_SVC_BTN, g_hInst, NULL);
    g_hStop = CreateWindowExA(0, "BUTTON", "Stop service", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        290, 445, 120, 28, hwnd, (HMENU)IDC_STOP_SVC_BTN, g_hInst, NULL);
    g_hStatus = CreateWindowExA(0, "BUTTON", "Status", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        420, 445, 90, 28, hwnd, (HMENU)IDC_STATUS_SVC_BTN, g_hInst, NULL);
    g_hUninstall = CreateWindowExA(0, "BUTTON", "Uninstall service", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        520, 445, 160, 28, hwnd, (HMENU)IDC_UNINSTALL_SVC_BTN, g_hInst, NULL);

    g_hLog = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER |
        ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL,
        10, 490, 1180, 140, hwnd, (HMENU)IDC_LOG_STATIC, g_hInst, NULL);
    g_hCounter = CreateWindowExA(0, "STATIC", "", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 640, 1180, 20, hwnd, (HMENU)IDC_COUNTER_STATIC, g_hInst, NULL);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            CreateControls(hwnd);
            PopulateComPorts();

            if (g_cfg.load(g_cfgPath)) {
                ApplyConfigToControls(g_cfg);
                AppendLog("Config loaded: " + g_cfgPath);
            } else {
                AppendLog("No config found, using defaults.");
            }

            std::string state;
            if (GetServiceStateText(state)) AppendLog("Service status: " + state);
            else AppendLog("Service not installed (or not accessible).");
            RECT rc;
            GetClientRect(hwnd, &rc);
            LayoutMainWindow(hwnd, rc.right - rc.left, rc.bottom - rc.top);
            return 0;
        }
        case WM_SIZE: {
            if (wp == SIZE_MINIMIZED) return 0;
            // SIZE_RESTORED and SIZE_MAXIMIZED (and any other non-minimized
            // resize) use the same geometry function; all child positions are
            // computed from the current client size and font metrics.
            LayoutMainWindow(hwnd, (int)LOWORD(lp), (int)HIWORD(lp));
            return 0;
        }
        case WM_GETMINMAXINFO: {
            MINMAXINFO* mmi = (MINMAXINFO*)lp;
            if (mmi) {
                int minW = 0, minH = 0;
                GetMinClientSize(hwnd, minW, minH);
                RECT r;
                r.left = 0; r.top = 0; r.right = minW; r.bottom = minH;
                AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
                mmi->ptMinTrackSize.x = r.right - r.left;
                mmi->ptMinTrackSize.y = r.bottom - r.top;
            }
            return 0;
        }
        case WM_APP_BROWSE_TREE_DONE: {
            SetBrowseButtonsEnabled(TRUE);
            InterlockedExchange(&g_browseRunning, 0);
            UpdateCounter(g_cfg);
            int purpose = g_browsePurpose;
            g_browsePurpose = 0;
            OpcTreeBrowseResult* res = (OpcTreeBrowseResult*)lp;
            if (res) {
                HandleTreeBrowseResult(*res, purpose);
                delete res;
            }
            return 0;
        }
        case WM_APP_BROWSE_TAGS_DONE: {
            SetBrowseButtonsEnabled(TRUE);
            InterlockedExchange(&g_browseRunning, 0);
            UpdateCounter(g_cfg);
            int purpose = g_browsePurpose;
            g_browsePurpose = 0;
            OpcBrowseResult* res = (OpcBrowseResult*)lp;
            if (res) {
                if (purpose == 1) HandleAddTagBrowseResult(*res);
                else HandleBrowseResult(*res);
                delete res;
            }
            return 0;
        }
        case WM_NOTIFY: {
            NMHDR* hdr = (NMHDR*)lp;
            if (hdr && hdr->idFrom == IDC_TAG_LISTVIEW && hdr->code == NM_DBLCLK) {
                NMITEMACTIVATE* nm = (NMITEMACTIVATE*)lp;
                if (nm->iItem >= 0) OnEditTagAt(nm->iItem);
                return 0;
            }
            break;
        }
        case WM_COMMAND: {
            WORD id = LOWORD(wp);
            WORD code = HIWORD(wp);
            if (id == IDC_OPC_PROGID_EDIT && code == CBN_SELCHANGE) {
                OnOpcServerSelected();
                return 0;
            }
            if (id == IDC_OPC_PROGID_EDIT && code == CBN_EDITCHANGE) {
                std::string progId = GetOpcComboText();
                g_cfg.opc_prog_id = progId;
                ResetStaleBrowseCaches(progId);
                return 0;
            }
            switch (id) {
                case IDC_LIST_SERVERS_BTN: PopulateOpcServers(); break;
                case IDC_BROWSE_TAGS_BTN: OnBrowseTags(); break;
                case IDC_MONITOR_BTN: OnToggleMonitoring(); break;
                case IDC_AREA_MAP_BTN: OnAreaMap(); break;
                case IDC_TEST_CONN_BTN: OnTestConnection(); break;
                case IDC_TAG_ADD_BTN: OnAddTag(); break;
                case IDC_TAG_EDIT_BTN: OnEditTag(); break;
                case IDC_TAG_REMOVE_BTN: OnRemoveTag(); break;
                case IDC_TAG_LOAD_CSV_BTN: OnLoadCsv(); break;
                case IDC_TAG_EXPORT_CSV_BTN: OnExportCsv(); break;
                case IDC_SAVE_CONFIG_BTN: OnSaveConfig(); break;
                case IDC_INSTALL_SVC_BTN: OnInstallService(); break;
                case IDC_START_SVC_BTN: OnStartService(); break;
                case IDC_STOP_SVC_BTN: OnStopService(); break;
                case IDC_STATUS_SVC_BTN: OnStatusService(); break;
                case IDC_UNINSTALL_SVC_BTN: OnUninstallService(); break;
                default: return 0;
            }
            return 0;
        }
        case WM_TIMER:
            if (wp == IDC_MONITOR_TIMER) RefreshLiveColumns();
            return 0;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

void GuiInit(HINSTANCE hInst, const std::string& configPath) {
    g_hInst = hInst;
    g_cfgPath = configPath;
}

HWND GuiGetMainHwnd() {
    return g_hwnd;
}

int GuiMessageLoop() {
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}

int GuiCreateAndRun(HINSTANCE hInst, int nCmdShow) {
    g_hInst = hInst;

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icc);

    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "OpcModbusXP";
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);

    if (!RegisterClassA(&wc)) {
        MessageBoxA(NULL, "RegisterClassA failed", "Error", MB_OK);
        return 1;
    }

    // Pick a window size that fits the current work area (SPI_GETWORKAREA),
    // respecting the minimum size derived from the UI font, and center it.
    RECT work;
    work.left = 0; work.top = 0; work.right = 1024; work.bottom = 768;
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    int workW = work.right - work.left;
    int workH = work.bottom - work.top;
    if (workW <= 0) workW = 1024;
    if (workH <= 0) workH = 768;

    int minClientW = 640, minClientH = 480;
    {
        // Measure with the default GUI font (same font child controls use
        // before any custom font is selected). GetMinClientSize tolerates a
        // window handle without child controls.
        UiMetrics probe;
        memset(&probe, 0, sizeof(probe));
        HDC dc = GetDC(NULL);
        TEXTMETRICA tm;
        memset(&tm, 0, sizeof(tm));
        if (dc) {
            HFONT f = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
            HGDIOBJ old = SelectObject(dc, f);
            GetTextMetricsA(dc, &tm);
            SelectObject(dc, old);
            ReleaseDC(NULL, dc);
        }
        int lineH = tm.tmHeight > 0 ? (int)tm.tmHeight : 13;
        int aveW = tm.tmAveCharWidth > 0 ? (int)tm.tmAveCharWidth : 6;
        probe.lineH = lineH;
        probe.editH = (lineH + 10 < 22) ? 22 : lineH + 10;
        probe.btnH = (lineH + 14 < 28) ? 28 : lineH + 14;
        probe.gap = (lineH / 3 < 4) ? 4 : ((lineH / 3 > 8) ? 8 : lineH / 3);
        probe.margin = (aveW + 2 < 8) ? 8 : ((aveW + 2 > 12) ? 12 : aveW + 2);
        probe.logH = (lineH * 10 < 100) ? 100 : ((lineH * 10 > 180) ? 180 : lineH * 10);
        probe.counterH = lineH + 6;
        probe.padX = (lineH < 10) ? 10 : ((lineH > 16) ? 16 : lineH);
        // Approximate minimum client sizes using average text width for text
        // that is not measured here; the exact values are enforced at runtime
        // through WM_GETMINMAXINFO once the real window exists.
        minClientW = 640;
        minClientH = probe.margin + probe.btnH + probe.gap + probe.editH + probe.gap +
                     probe.btnH + probe.gap + probe.lineH + probe.gap + probe.lineH * 6 +
                     probe.gap + probe.btnH + probe.gap + probe.btnH + probe.gap +
                     probe.logH + probe.gap + probe.counterH + probe.margin;
        if (minClientH < 420) minClientH = 420;
    }
    RECT adj;
    adj.left = 0; adj.top = 0; adj.right = minClientW; adj.bottom = minClientH;
    AdjustWindowRectEx(&adj, WS_OVERLAPPEDWINDOW, FALSE, 0);
    int minWinW = adj.right - adj.left;
    int minWinH = adj.bottom - adj.top;

    int winW = 1220, winH = 700;
    if (winW > workW) winW = workW;
    if (winH > workH) winH = workH;
    if (winW < minWinW) winW = minWinW;
    if (winH < minWinH) winH = minWinH;
    int winX = work.left + (workW - winW) / 2;
    int winY = work.top + (workH - winH) / 2;
    if (winX < work.left) winX = work.left;
    if (winY < work.top) winY = work.top;

    HWND hwnd = CreateWindowExA(0, "OpcModbusXP", "opcda-to-modbus-rtu-XP-only",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, winX, winY, winW, winH,
        NULL, NULL, hInst, NULL);
    if (!hwnd) {
        MessageBoxA(NULL, "CreateWindowExA failed", "Error", MB_OK);
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);
    return GuiMessageLoop();
}