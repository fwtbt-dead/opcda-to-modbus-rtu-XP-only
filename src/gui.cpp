#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <objbase.h>
#include <combaseapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include <map>
#include <utility>
#include "config.h"
#include "service.h"
#include "gui.h"
#include "register_map.h"
#include "opc_browser.h"
#include "tag_automap.h"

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
    IDC_TAG_REMOVE_BTN,
    IDC_TAG_LOAD_CSV_BTN,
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

static HWND g_hOpcCombo = NULL, g_hListBtn = NULL, g_hBrowseTagsBtn = NULL;
static volatile LONG g_browseRunning = 0;
#define WM_APP_BROWSE_TAGS_DONE (WM_APP + 1)
static HWND g_hComCombo = NULL, g_hBaudEdit = NULL, g_hDataEdit = NULL;
static HWND g_hStopEdit = NULL, g_hParityCombo = NULL, g_hSlaveEdit = NULL, g_hPollEdit = NULL;
static HWND g_hTestBtn = NULL, g_hTagList = NULL, g_hTagAdd = NULL, g_hTagRemove = NULL;
static HWND g_hTagLoad = NULL, g_hSaveCfg = NULL, g_hInstall = NULL, g_hStart = NULL;
static HWND g_hStop = NULL, g_hStatus = NULL, g_hUninstall = NULL;
static HWND g_hLog = NULL, g_hCounter = NULL;

static void CollectConfigFromControls(AppConfig& cfg);

static std::string Itos(int n) {
    char buf[32];
    sprintf(buf, "%d", n);
    return buf;
}

static std::string Dtos(double v) {
    char buf[64];
    sprintf(buf, "%g", v);
    return buf;
}

static std::string ResolveLogPath(const std::string& logFile) {
    if (logFile.empty()) return GetExeDir() + "\\opcda_modbus.log";
    if (logFile.size() >= 2 && logFile[1] == ':') return logFile;
    if (logFile.size() >= 2 && logFile[0] == '\\' && logFile[1] == '\\') return logFile;
    return GetExeDir() + "\\" + logFile;
}

static void AppendLog(const std::string& msg) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    char ts[32];
    sprintf(ts, "%04u-%02u-%02u %02u:%02u:%02u",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::string line = std::string("[") + ts + "] " + msg;

    if (g_hLog) {
        int len = GetWindowTextLengthA(g_hLog);
        std::string cur;
        cur.resize(len + 1);
        GetWindowTextA(g_hLog, &cur[0], len + 1);
        cur.resize(len);
        if (cur.size() > 300000) cur = cur.substr(cur.size() - 200000);
        std::string combined = cur;
        combined += "\n";
        combined += line;
        SetWindowTextA(g_hLog, combined.c_str());
        int newLen = GetWindowTextLengthA(g_hLog);
        SendMessageA(g_hLog, EM_SETSEL, newLen, newLen);
        SendMessageA(g_hLog, EM_SCROLLCARET, 0, 0);
    }

    FILE* f = fopen(ResolveLogPath(g_cfg.log_file).c_str(), "a");
    if (f) {
        fprintf(f, "%s\n", line.c_str());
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

static bool AddTagRow(const TagMapping& t) {
    if (!g_hTagList) return false;
    int idx = (int)SendMessageA(g_hTagList, LVM_GETITEMCOUNT, 0, 0);
    LVITEM item;
    memset(&item, 0, sizeof(item));
    item.mask = LVIF_TEXT;
    item.iItem = idx;
    item.iSubItem = 0;
    char buf[256];
    sprintf(buf, "%d", t.address);
    item.pszText = buf;
    SendMessageA(g_hTagList, LVM_INSERTITEM, 0, (LPARAM)&item);

    item.iSubItem = 1; item.pszText = (LPSTR)t.type.c_str();
    SendMessageA(g_hTagList, LVM_SETITEM, 0, (LPARAM)&item);
    item.iSubItem = 2; item.pszText = (LPSTR)(t.readonly ? "1" : "0");
    SendMessageA(g_hTagList, LVM_SETITEM, 0, (LPARAM)&item);
    item.iSubItem = 3; item.pszText = (LPSTR)t.max_limit.c_str();
    SendMessageA(g_hTagList, LVM_SETITEM, 0, (LPARAM)&item);
    item.iSubItem = 4; item.pszText = (LPSTR)t.fault_mode.c_str();
    SendMessageA(g_hTagList, LVM_SETITEM, 0, (LPARAM)&item);
    item.iSubItem = 5; item.pszText = (LPSTR)t.fault_value.c_str();
    SendMessageA(g_hTagList, LVM_SETITEM, 0, (LPARAM)&item);
    item.iSubItem = 6; item.pszText = (LPSTR)t.opc_item.c_str();
    SendMessageA(g_hTagList, LVM_SETITEM, 0, (LPARAM)&item);
    item.iSubItem = 7; item.pszText = (LPSTR)t.description.c_str();
    SendMessageA(g_hTagList, LVM_SETITEM, 0, (LPARAM)&item);
    item.iSubItem = 8; item.pszText = (LPSTR)(t.enabled ? "1" : "0");
    SendMessageA(g_hTagList, LVM_SETITEM, 0, (LPARAM)&item);
    return true;
}

static void LoadTagsToListView(const AppConfig& cfg) {
    if (!g_hTagList) return;
    SendMessageA(g_hTagList, LVM_DELETEALLITEMS, 0, 0);
    for (size_t i = 0; i < cfg.tags.size(); ++i) {
        TagMapping t = cfg.tags[i];
        AddTagRow(t);
    }
}

static bool ParseDouble(const char* s, double& out) {
    if (!s || !*s) return false;
    char* end = NULL;
    out = strtod(s, &end);
    return end != s && *end == '\0';
}

static bool AddressExists(int address) {
    if (!g_hTagList) return false;
    int count = (int)SendMessageA(g_hTagList, LVM_GETITEMCOUNT, 0, 0);
    for (int i = 0; i < count; ++i) {
        char buf[64] = {0};
        LVITEM item;
        memset(&item, 0, sizeof(item));
        item.mask = LVIF_TEXT;
        item.iItem = i;
        item.iSubItem = 0;
        item.pszText = buf;
        SendMessageA(g_hTagList, LVM_GETITEMTEXT, i, (LPARAM)&item);
        if (atoi(buf) == address) return true;
    }
    return false;
}

struct TagDialogState {
    TagMapping tag;
    bool ok;
};

static TagDialogState g_tagDlg;
static HWND g_tagDlgHwnd = NULL;

static LRESULT CALLBACK TagDialogProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HWND c;
            c = CreateWindowExA(0, "STATIC", "Address:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 12, 80, 20, hwnd, NULL, g_hInst, NULL);
            (void)c;
            CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                100, 10, 100, 22, hwnd, (HMENU)3001, g_hInst, NULL);
            CreateWindowExA(0, "STATIC", "Type:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                220, 12, 60, 20, hwnd, NULL, g_hInst, NULL);
            c = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                280, 8, 130, 200, hwnd, (HMENU)3002, g_hInst, NULL);
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"BOOL");
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"16-bit");
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"32-bit");
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"FLOAT");
            SendMessageA(c, CB_SETCURSEL, 1, 0);

            CreateWindowExA(0, "STATIC", "OPC Item:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 48, 90, 20, hwnd, NULL, g_hInst, NULL);
            CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                100, 46, 310, 22, hwnd, (HMENU)3003, g_hInst, NULL);

            CreateWindowExA(0, "STATIC", "Max:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 84, 60, 20, hwnd, NULL, g_hInst, NULL);
            CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                100, 82, 100, 22, hwnd, (HMENU)3004, g_hInst, NULL);
            CreateWindowExA(0, "STATIC", "Fault value:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                220, 84, 110, 20, hwnd, NULL, g_hInst, NULL);
            CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                340, 82, 100, 22, hwnd, (HMENU)3005, g_hInst, NULL);

            CreateWindowExA(0, "STATIC", "Fault mode:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 118, 100, 20, hwnd, NULL, g_hInst, NULL);
            c = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
                120, 116, 160, 200, hwnd, (HMENU)3006, g_hInst, NULL);
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"above_max");
            SendMessageA(c, CB_ADDSTRING, 0, (LPARAM)"hold_last");
            SendMessageA(c, CB_SETCURSEL, 0, 0);

            c = CreateWindowExA(0, "BUTTON", "Read-only", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                10, 155, 120, 24, hwnd, (HMENU)3007, g_hInst, NULL);
            (void)c;
            c = CreateWindowExA(0, "BUTTON", "Enabled", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                160, 155, 120, 24, hwnd, (HMENU)3008, g_hInst, NULL);
            SendMessageA(c, BM_SETCHECK, BST_CHECKED, 0);
            (void)c;

            CreateWindowExA(0, "BUTTON", "OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                230, 210, 90, 28, hwnd, (HMENU)3009, g_hInst, NULL);
            CreateWindowExA(0, "BUTTON", "Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                330, 210, 90, 28, hwnd, (HMENU)3010, g_hInst, NULL);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == 3009) { // OK
                TagMapping t;
                char b[256];
                char type[64] = {0};
                char fmode[64] = {0};
                double maxVal = 0, faultVal = 0;

                GetWindowTextA(GetDlgItem(hwnd, 3001), b, sizeof(b));
                t.address = atoi(b);
                GetWindowTextA(GetDlgItem(hwnd, 3003), b, sizeof(b));
                t.opc_item = b;

                HWND typeCombo = GetDlgItem(hwnd, 3002);
                int sel = (int)SendMessageA(typeCombo, CB_GETCURSEL, 0, 0);
                if (sel == CB_ERR) sel = 1;
                SendMessageA(typeCombo, CB_GETLBTEXT, sel, (LPARAM)type);
                t.type = type;

                GetWindowTextA(GetDlgItem(hwnd, 3004), b, sizeof(b));
                if (!ParseDouble(b, maxVal)) {
                    MessageBoxA(hwnd, "Max must be a number.", "Add tag", MB_OK | MB_ICONERROR);
                    return 0;
                }
                t.max_limit = Dtos(maxVal);

                GetWindowTextA(GetDlgItem(hwnd, 3005), b, sizeof(b));
                if (!ParseDouble(b, faultVal)) {
                    MessageBoxA(hwnd, "Fault value must be a number.", "Add tag", MB_OK | MB_ICONERROR);
                    return 0;
                }
                t.fault_value = Dtos(faultVal);

                HWND modeCombo = GetDlgItem(hwnd, 3006);
                sel = (int)SendMessageA(modeCombo, CB_GETCURSEL, 0, 0);
                if (sel == CB_ERR) sel = 0;
                SendMessageA(modeCombo, CB_GETLBTEXT, sel, (LPARAM)fmode);
                t.fault_mode = fmode;

                t.readonly = (SendMessageA(GetDlgItem(hwnd, 3007), BM_GETCHECK, 0, 0) == BST_CHECKED);
                t.enabled = (SendMessageA(GetDlgItem(hwnd, 3008), BM_GETCHECK, 0, 0) == BST_CHECKED);
                t.description = "";

                if (t.address < 0) {
                    MessageBoxA(hwnd, "Address must be >= 0.", "Add tag", MB_OK | MB_ICONERROR);
                    return 0;
                }
                if (t.opc_item.empty()) {
                    MessageBoxA(hwnd, "OPC Item must not be empty.", "Add tag", MB_OK | MB_ICONERROR);
                    return 0;
                }
                if (AddressExists(t.address)) {
                    MessageBoxA(hwnd, "Address already exists.", "Add tag", MB_OK | MB_ICONERROR);
                    return 0;
                }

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

static bool ShowAddTagDialog(TagMapping& out) {
    if (!RegisterTagDialogClass()) return false;
    g_tagDlg.ok = false;
    EnableWindow(g_hwnd, FALSE);

    HWND dlg = CreateWindowExA(0, "OpcModbusTagDialog", "Add tag",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 440, 280, g_hwnd, NULL, g_hInst, NULL);
    if (!dlg) {
        EnableWindow(g_hwnd, TRUE);
        return false;
    }
    g_tagDlgHwnd = dlg;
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
    g_tagDlgHwnd = NULL;
    if (g_tagDlg.ok) out = g_tagDlg.tag;
    return g_tagDlg.ok;
}

static void OnAddTag() {
    TagMapping t;
    if (ShowAddTagDialog(t)) {
        AddTagRow(t);
        AppendLog("Tag added: address " + Itos(t.address) + ", item " + t.opc_item);
    }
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
    if (!GetOpenFileNameA(&ofn)) return;

    RegisterMap rm;
    std::string err;
    if (!rm.importFromCsv(file, err)) {
        AppendLog("CSV load failed: " + err);
        return;
    }

    CollectConfigFromControls(g_cfg);
    g_cfg.tags.clear();
    for (size_t i = 0; i < rm.entries().size(); ++i) {
        const RegisterEntry& e = rm.entries()[i];
        TagMapping t;
        t.address = (int)e.address;
        t.type = RegisterMap::typeToString(e.type);
        t.readonly = e.readonly;
        t.max_limit = Dtos(e.max_limit);
        t.fault_mode = e.fault_mode;
        t.fault_value = Dtos(e.fault_value);
        t.opc_item = e.opc_item;
        t.description = e.description;
        t.enabled = true;
        g_cfg.tags.push_back(t);
    }
    LoadTagsToListView(g_cfg);
    AppendLog("Loaded " + Itos((int)rm.entries().size()) + " tag(s) from " + file);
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
        AppendLog("Validation failed: " + err);
        return;
    }
    if (!g_cfg.save(g_cfgPath)) {
        AppendLog("Failed to save config: " + g_cfgPath);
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
    if (InstallService(g_cfgPath)) {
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

    cfg.tags.clear();
    if (g_hTagList) {
        int count = (int)SendMessageA(g_hTagList, LVM_GETITEMCOUNT, 0, 0);
        for (int i = 0; i < count; ++i) {
            TagMapping t;
            char b0[128], b1[128], b2[32], b3[128], b4[128], b5[128], b6[512], b7[512], b8[32];
            LVITEM item;
            memset(&item, 0, sizeof(item));
            item.mask = LVIF_TEXT;
            item.iItem = i;

            item.iSubItem = 0; item.pszText = b0;
            SendMessageA(g_hTagList, LVM_GETITEMTEXT, i, (LPARAM)&item);
            t.address = atoi(b0);

            item.iSubItem = 1; item.pszText = b1;
            SendMessageA(g_hTagList, LVM_GETITEMTEXT, i, (LPARAM)&item);
            t.type = b1;

            item.iSubItem = 2; item.pszText = b2;
            SendMessageA(g_hTagList, LVM_GETITEMTEXT, i, (LPARAM)&item);
            t.readonly = (atoi(b2) != 0);

            item.iSubItem = 3; item.pszText = b3;
            SendMessageA(g_hTagList, LVM_GETITEMTEXT, i, (LPARAM)&item);
            t.max_limit = b3;

            item.iSubItem = 4; item.pszText = b4;
            SendMessageA(g_hTagList, LVM_GETITEMTEXT, i, (LPARAM)&item);
            t.fault_mode = b4;

            item.iSubItem = 5; item.pszText = b5;
            SendMessageA(g_hTagList, LVM_GETITEMTEXT, i, (LPARAM)&item);
            t.fault_value = b5;

            item.iSubItem = 6; item.pszText = b6;
            SendMessageA(g_hTagList, LVM_GETITEMTEXT, i, (LPARAM)&item);
            t.opc_item = b6;

            item.iSubItem = 7; item.pszText = b7;
            SendMessageA(g_hTagList, LVM_GETITEMTEXT, i, (LPARAM)&item);
            t.description = b7;

            item.iSubItem = 8; item.pszText = b8;
            SendMessageA(g_hTagList, LVM_GETITEMTEXT, i, (LPARAM)&item);
            t.enabled = (atoi(b8) != 0);

            cfg.tags.push_back(t);
        }
    }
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

    EnableWindow(g_hBrowseTagsBtn, FALSE);
    if (g_hCounter) SetWindowTextA(g_hCounter, "Browsing OPC tags...");
    AppendLog("Browse tags requested: server " + progId);

    BrowseThreadData* data = new BrowseThreadData();
    data->hwnd = g_hwnd;
    data->progId = progId;
    DWORD tid = 0;
    HANDLE hThread = CreateThread(NULL, 0, BrowseTagsThreadProc, data, 0, &tid);
    if (!hThread) {
        delete data;
        InterlockedExchange(&g_browseRunning, 0);
        EnableWindow(g_hBrowseTagsBtn, TRUE);
        UpdateCounter(g_cfg);
        AppendLog("Browse tags failed: CreateThread failed");
        MessageBoxA(g_hwnd, "Browse tags failed: cannot create worker thread.",
            "opcda-to-modbus-rtu-XP-only", MB_OK | MB_ICONERROR);
        return;
    }
    CloseHandle(hThread);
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

static bool ShowBrowseTagsDialog(const OpcBrowseResult& res, std::vector<AutoMapTag>& selected) {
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
    std::string title = "Browse tags - " + res.progId;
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

// Auto-map preview dialog.
struct PreviewDialogState {
    const AutoMapResult* result;
    bool apply;

    PreviewDialogState() : result(NULL), apply(false) {}
};
static PreviewDialogState g_previewDlg;

static LRESULT CALLBACK AutoMapPreviewProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            const AutoMapResult* r = g_previewDlg.result;
            int added = r ? (int)r->additions.size() : 0;
            int skipped = r ? r->skipped : 0;
            char title[160];
            sprintf(title, "Proposed Modbus mapping: %d tag(s) to add, %d skipped", added, skipped);
            CreateWindowExA(0, "STATIC", title, WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 10, 600, 20, hwnd, NULL, g_hInst, NULL);

            HWND list = CreateWindowExA(WS_EX_CLIENTEDGE, "SysListView32", "",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS,
                10, 34, 600, 220, hwnd, (HMENU)4103, g_hInst, NULL);
            SendMessageA(list, LVM_SETEXTENDEDLISTVIEWSTYLE,
                LVS_EX_FULLROWSELECT, LVS_EX_FULLROWSELECT);
            LVCOLUMN col;
            memset(&col, 0, sizeof(col));
            col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
            col.cx = 70; col.pszText = (LPSTR)"Address"; col.iSubItem = 0;
            SendMessageA(list, LVM_INSERTCOLUMN, 0, (LPARAM)&col);
            col.cx = 85; col.pszText = (LPSTR)"Type"; col.iSubItem = 1;
            SendMessageA(list, LVM_INSERTCOLUMN, 1, (LPARAM)&col);
            col.cx = 220; col.pszText = (LPSTR)"OPC Item"; col.iSubItem = 2;
            SendMessageA(list, LVM_INSERTCOLUMN, 2, (LPARAM)&col);
            col.cx = 205; col.pszText = (LPSTR)"Description"; col.iSubItem = 3;
            SendMessageA(list, LVM_INSERTCOLUMN, 3, (LPARAM)&col);

            if (r) {
                for (size_t i = 0; i < r->additions.size(); ++i) {
                    const TagMapping& t = r->additions[i];
                    char addr[32];
                    sprintf(addr, "%d", t.address);
                    LVITEM item;
                    memset(&item, 0, sizeof(item));
                    item.mask = LVIF_TEXT;
                    item.iItem = (int)i;
                    item.iSubItem = 0;
                    item.pszText = addr;
                    SendMessageA(list, LVM_INSERTITEM, 0, (LPARAM)&item);
                    item.mask = LVIF_TEXT;
                    item.iSubItem = 1; item.pszText = (LPSTR)t.type.c_str();
                    SendMessageA(list, LVM_SETITEM, 0, (LPARAM)&item);
                    item.iSubItem = 2; item.pszText = (LPSTR)t.opc_item.c_str();
                    SendMessageA(list, LVM_SETITEM, 0, (LPARAM)&item);
                    item.iSubItem = 3; item.pszText = (LPSTR)t.description.c_str();
                    SendMessageA(list, LVM_SETITEM, 0, (LPARAM)&item);
                }
            }

            CreateWindowExA(0, "STATIC",
                "Word order for 32-bit/FLOAT: base address = low 16-bit word, base+1 = high 16-bit word.",
                WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 262, 600, 20, hwnd, NULL, g_hInst, NULL);
            CreateWindowExA(0, "STATIC", "Skipped tags / warnings:", WS_CHILD | WS_VISIBLE | SS_LEFT,
                10, 288, 300, 18, hwnd, NULL, g_hInst, NULL);

            std::string warnText;
            if (r) {
                for (size_t i = 0; i < r->warnings.size(); ++i) {
                    if (!warnText.empty()) warnText += "\r\n";
                    warnText += r->warnings[i];
                }
            }
            if (warnText.empty()) warnText = "No skipped tags.";
            HWND warn = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", warnText.c_str(),
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                10, 308, 600, 110, hwnd, (HMENU)4104, g_hInst, NULL);
            SendMessageA(warn, EM_SETSEL, 0, 0);

            CreateWindowExA(0, "BUTTON", added > 0 ? "Apply" : "Close",
                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                430, 438, 85, 28, hwnd, (HMENU)4101, g_hInst, NULL);
            CreateWindowExA(0, "BUTTON", "Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                525, 438, 85, 28, hwnd, (HMENU)4102, g_hInst, NULL);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == 4101) {
                g_previewDlg.apply = (g_previewDlg.result && !g_previewDlg.result->additions.empty());
                DestroyWindow(hwnd);
                return 0;
            }
            if (LOWORD(wp) == 4102) {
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

static bool ShowAutoMapPreview(const AutoMapResult& res) {
    if (!RegisterAutoMapPreviewClass()) return false;
    g_previewDlg.result = &res;
    g_previewDlg.apply = false;
    EnableWindow(g_hwnd, FALSE);
    HWND dlg = CreateWindowExA(0, "OpcModbusAutoMapPreview", "Auto-map preview",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 640, 520, g_hwnd, NULL, g_hInst, NULL);
    if (!dlg) {
        EnableWindow(g_hwnd, TRUE);
        g_previewDlg.result = NULL;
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
    bool apply = g_previewDlg.apply;
    g_previewDlg.result = NULL;
    return apply;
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
    if (!ShowBrowseTagsDialog(res, selected)) {
        AppendLog("Browse tags cancelled: no config/CSV changes");
        return;
    }
    if (selected.empty()) return;

    CollectConfigFromControls(g_cfg);
    AutoMapResult am;
    std::string aerr;
    if (!BuildAutoMap(g_cfg.tags, selected, am, aerr)) {
        AppendLog("Auto-map failed: " + aerr);
        MessageBoxA(g_hwnd, ("Auto-map failed: " + aerr).c_str(),
            "Browse tags", MB_OK | MB_ICONERROR);
        return;
    }

    bool apply = ShowAutoMapPreview(am);
    for (size_t i = 0; i < am.notes.size(); ++i) {
        AppendLog("Auto-map note: " + am.notes[i]);
    }
    for (size_t i = 0; i < am.warnings.size(); ++i) {
        AppendLog("Auto-map warning: " + am.warnings[i]);
    }

    if (!apply || am.additions.empty()) {
        if (am.additions.empty()) {
            AppendLog("Auto-map: server " + progId + ": added 0 tag(s), skipped " +
                      Itos(am.skipped) + "; no registers changed");
        } else {
            AppendLog("Auto-map cancelled: server " + progId + ": added 0 tag(s), skipped " +
                      Itos(am.skipped) + "; no registers changed");
        }
        return;
    }

    int minAddr = 65536;
    int maxAddr = -1;
    for (size_t i = 0; i < am.additions.size(); ++i) {
        TagMapping t = am.additions[i];
        AddTagRow(t);
        g_cfg.tags.push_back(t);
        int span = MappingTypeSpan(t.type);
        if (t.address < minAddr) minAddr = t.address;
        if (t.address + span - 1 > maxAddr) maxAddr = t.address + span - 1;
    }
    AppendLog("Auto-map: server " + progId + ": added " + Itos((int)am.additions.size()) +
              " tag(s), address range " + Itos(minAddr) + "-" + Itos(maxAddr) +
              " (inclusive), skipped " + Itos(am.skipped));
}

static void CreateControls(HWND hwnd) {
    g_hwnd = hwnd;

    CreateWindowExA(0, "STATIC", "OPC DA Server:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 10, 120, 20, hwnd, NULL, g_hInst, NULL);
    g_hOpcCombo = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP |
        CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL,
        140, 8, 380, 240, hwnd, (HMENU)IDC_OPC_PROGID_EDIT, g_hInst, NULL);
    g_hListBtn = CreateWindowExA(0, "BUTTON", "List servers", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        540, 8, 140, 26, hwnd, (HMENU)IDC_LIST_SERVERS_BTN, g_hInst, NULL);
    g_hBrowseTagsBtn = CreateWindowExA(0, "BUTTON", "Browse tags", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        690, 8, 140, 26, hwnd, (HMENU)IDC_BROWSE_TAGS_BTN, g_hInst, NULL);

    CreateWindowExA(0, "STATIC", "COM port:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 42, 70, 20, hwnd, NULL, g_hInst, NULL);
    g_hComCombo = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        90, 40, 100, 200, hwnd, (HMENU)IDC_COM_PORT_COMBO, g_hInst, NULL);
    CreateWindowExA(0, "STATIC", "Baud:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        200, 42, 40, 20, hwnd, NULL, g_hInst, NULL);
    g_hBaudEdit = CreateWindowExA(0, "EDIT", "9600", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        250, 38, 70, 22, hwnd, (HMENU)IDC_BAUD_EDIT, g_hInst, NULL);
    CreateWindowExA(0, "STATIC", "Data:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        330, 42, 40, 20, hwnd, NULL, g_hInst, NULL);
    g_hDataEdit = CreateWindowExA(0, "EDIT", "8", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        380, 38, 40, 22, hwnd, (HMENU)IDC_DATABITS_EDIT, g_hInst, NULL);
    CreateWindowExA(0, "STATIC", "Stop:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        430, 42, 40, 20, hwnd, NULL, g_hInst, NULL);
    g_hStopEdit = CreateWindowExA(0, "EDIT", "1", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        480, 38, 40, 22, hwnd, (HMENU)IDC_STOPBITS_EDIT, g_hInst, NULL);
    CreateWindowExA(0, "STATIC", "Parity:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        530, 42, 50, 20, hwnd, NULL, g_hInst, NULL);
    g_hParityCombo = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWN,
        590, 38, 70, 120, hwnd, (HMENU)IDC_PARITY_COMBO, g_hInst, NULL);
    SendMessageA(g_hParityCombo, CB_ADDSTRING, 0, (LPARAM)"N");
    SendMessageA(g_hParityCombo, CB_ADDSTRING, 0, (LPARAM)"E");
    SendMessageA(g_hParityCombo, CB_ADDSTRING, 0, (LPARAM)"O");
    SendMessageA(g_hParityCombo, CB_SETCURSEL, 0, 0);

    CreateWindowExA(0, "STATIC", "Slave ID:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 74, 70, 20, hwnd, NULL, g_hInst, NULL);
    g_hSlaveEdit = CreateWindowExA(0, "EDIT", "1", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        90, 72, 60, 22, hwnd, (HMENU)IDC_SLAVEID_EDIT, g_hInst, NULL);
    CreateWindowExA(0, "STATIC", "Poll interval (ms):", WS_CHILD | WS_VISIBLE | SS_LEFT,
        170, 74, 130, 20, hwnd, NULL, g_hInst, NULL);
    g_hPollEdit = CreateWindowExA(0, "EDIT", "1000", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        310, 72, 100, 22, hwnd, (HMENU)IDC_POLL_EDIT, g_hInst, NULL);
    g_hTestBtn = CreateWindowExA(0, "BUTTON", "Test connection", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        430, 68, 160, 30, hwnd, (HMENU)IDC_TEST_CONN_BTN, g_hInst, NULL);

    CreateWindowExA(0, "STATIC", "Tags:", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 108, 120, 20, hwnd, NULL, g_hInst, NULL);
    g_hTagList = CreateWindowExA(0, "SysListView32", "", WS_CHILD | WS_VISIBLE | WS_BORDER |
        LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SORTASCENDING,
        10, 128, 940, 240, hwnd, (HMENU)IDC_TAG_LISTVIEW, g_hInst, NULL);

    LVCOLUMN col;
    memset(&col, 0, sizeof(col));
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;

    col.cx = 60; col.pszText = "Address"; col.iSubItem = 0;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 0, (LPARAM)&col);
    col.cx = 80; col.pszText = "Type"; col.iSubItem = 1;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 1, (LPARAM)&col);
    col.cx = 40; col.pszText = "RO"; col.iSubItem = 2;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 2, (LPARAM)&col);
    col.cx = 80; col.pszText = "Max"; col.iSubItem = 3;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 3, (LPARAM)&col);
    col.cx = 110; col.pszText = "Fault mode"; col.iSubItem = 4;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 4, (LPARAM)&col);
    col.cx = 90; col.pszText = "Fault value"; col.iSubItem = 5;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 5, (LPARAM)&col);
    col.cx = 260; col.pszText = "OPC Item"; col.iSubItem = 6;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 6, (LPARAM)&col);
    col.cx = 240; col.pszText = "Description"; col.iSubItem = 7;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 7, (LPARAM)&col);
    col.cx = 70; col.pszText = "En"; col.iSubItem = 8;
    SendMessageA(g_hTagList, LVM_INSERTCOLUMN, 8, (LPARAM)&col);

    g_hTagAdd = CreateWindowExA(0, "BUTTON", "Add tag", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        10, 380, 90, 28, hwnd, (HMENU)IDC_TAG_ADD_BTN, g_hInst, NULL);
    g_hTagRemove = CreateWindowExA(0, "BUTTON", "Remove tag", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        110, 380, 110, 28, hwnd, (HMENU)IDC_TAG_REMOVE_BTN, g_hInst, NULL);
    g_hTagLoad = CreateWindowExA(0, "BUTTON", "Load CSV", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        230, 380, 110, 28, hwnd, (HMENU)IDC_TAG_LOAD_CSV_BTN, g_hInst, NULL);
    g_hSaveCfg = CreateWindowExA(0, "BUTTON", "Save config", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        350, 380, 130, 28, hwnd, (HMENU)IDC_SAVE_CONFIG_BTN, g_hInst, NULL);

    CreateWindowExA(0, "STATIC", "Service:", WS_CHILD | WS_VISIBLE | SS_LEFT,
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
        10, 490, 940, 140, hwnd, (HMENU)IDC_LOG_STATIC, g_hInst, NULL);
    g_hCounter = CreateWindowExA(0, "STATIC", "", WS_CHILD | WS_VISIBLE | SS_LEFT,
        10, 640, 940, 20, hwnd, (HMENU)IDC_COUNTER_STATIC, g_hInst, NULL);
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
            return 0;
        }
        case WM_APP_BROWSE_TAGS_DONE: {
            EnableWindow(g_hBrowseTagsBtn, TRUE);
            InterlockedExchange(&g_browseRunning, 0);
            UpdateCounter(g_cfg);
            OpcBrowseResult* res = (OpcBrowseResult*)lp;
            if (res) {
                HandleBrowseResult(*res);
                delete res;
            }
            return 0;
        }
        case WM_COMMAND: {
            WORD id = LOWORD(wp);
            WORD code = HIWORD(wp);
            if (id == IDC_OPC_PROGID_EDIT && code == CBN_SELCHANGE) {
                OnOpcServerSelected();
                return 0;
            }
            if (id == IDC_OPC_PROGID_EDIT && code == CBN_EDITCHANGE) {
                g_cfg.opc_prog_id = GetOpcComboText();
                return 0;
            }
            switch (id) {
                case IDC_LIST_SERVERS_BTN: PopulateOpcServers(); break;
                case IDC_BROWSE_TAGS_BTN: OnBrowseTags(); break;
                case IDC_TEST_CONN_BTN: OnTestConnection(); break;
                case IDC_TAG_ADD_BTN: OnAddTag(); break;
                case IDC_TAG_REMOVE_BTN: OnRemoveTag(); break;
                case IDC_TAG_LOAD_CSV_BTN: OnLoadCsv(); break;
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

    HWND hwnd = CreateWindowExA(0, "OpcModbusXP", "opcda-to-modbus-rtu-XP-only",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 980, 700,
        NULL, NULL, hInst, NULL);
    if (!hwnd) {
        MessageBoxA(NULL, "CreateWindowExA failed", "Error", MB_OK);
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);
    return GuiMessageLoop();
}