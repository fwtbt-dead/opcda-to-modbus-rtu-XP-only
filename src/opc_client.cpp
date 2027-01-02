#include "opc_client.h"
#include <objbase.h>
#include <oleauto.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Minimal OPC DA read path (XP-compatible, C++98, no WDK/SDK headers).
// Method order and struct layouts follow the OPC Foundation opcda.idl.
// The read path is best-effort: any COM failure is logged and polling continues
// (or disconnects) instead of crashing the GUI/service.
// ---------------------------------------------------------------------------

static const IID IID_IOPCServer =
    { 0x39c13a4d, 0x011e, 0x11d0, { 0x96, 0x75, 0x00, 0x20, 0xaf, 0xd8, 0xad, 0xb3 } };
// OPC DA 2.0 group interfaces. AddItems lives on IOPCItemMgt (39c13a54),
// synchronous Read lives on IOPCSyncIO (39c13a52). IOPCGroupStateMgt
// (39c13a50) is the group interface returned by IOPCServer::AddGroup.
static const IID IID_IOPCGroupStateMgt =
    { 0x39c13a50, 0x011e, 0x11d0, { 0x96, 0x75, 0x00, 0x20, 0xaf, 0xd8, 0xad, 0xb3 } };
static const IID IID_IOPCSyncIO =
    { 0x39c13a52, 0x011e, 0x11d0, { 0x96, 0x75, 0x00, 0x20, 0xaf, 0xd8, 0xad, 0xb3 } };
static const IID IID_IOPCItemMgt =
    { 0x39c13a54, 0x011e, 0x11d0, { 0x96, 0x75, 0x00, 0x20, 0xaf, 0xd8, 0xad, 0xb3 } };

typedef DWORD OPCHANDLE;
typedef long long LONGLONG;
typedef enum tagOPCDATASOURCE {
    OPC_DS_CACHE = 1,
    OPC_DS_DEVICE = OPC_DS_CACHE + 1
} OPCDATASOURCE;

struct IEnumStringX : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Next(ULONG celt, LPOLESTR* rgelt,
                                           ULONG* pceltFetched) = 0;
    virtual HRESULT STDMETHODCALLTYPE Skip(ULONG celt) = 0;
    virtual HRESULT STDMETHODCALLTYPE Reset(void) = 0;
    virtual HRESULT STDMETHODCALLTYPE Clone(IEnumStringX** ppenum) = 0;
};

struct IOPCServer : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE AddGroup(
        LPCWSTR szName, BOOL bActive, DWORD dwRequestedUpdateRate,
        OPCHANDLE hClientGroup, LONG* pTimeBias, FLOAT* pPercentDeadband,
        DWORD dwLCID, OPCHANDLE* phServerGroup, DWORD* pRevisedUpdateRate,
        REFIID riid, LPUNKNOWN* ppUnk) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetErrorString(
        HRESULT dwError, LCID dwLocale, LPWSTR* ppString) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetGroupByName(
        LPCWSTR szName, REFIID riid, LPUNKNOWN* ppUnk) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetStatus(void** ppServerStatus) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveGroup(
        OPCHANDLE hServerGroup, BOOL bForce) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateGroupEnumerator(
        DWORD dwScope, REFIID riid, LPUNKNOWN* ppUnk) = 0;
};

struct OPCITEMDEF {
    LPWSTR szAccessPath;
    LPWSTR szItemID;
    BOOL bActive;
    OPCHANDLE hClient;
    DWORD dwBlobSize;
    BYTE* pBlob;
    VARTYPE vtRequestedDataType;
    WORD wReserved;
};

struct OPCITEMRESULT {
    OPCHANDLE hServer;
    VARTYPE vtCanonicalDataType;
    WORD wReserved;
    DWORD dwAccessRights;
    DWORD dwBlobSize;
    BYTE* pBlob;
};

struct OPCITEMSTATE {
    OPCHANDLE hClient;
    FILETIME ftTimeStamp;
    WORD wQuality;
    WORD wReserved;
    VARIANT vDataValue;
};

// Group interface returned by IOPCServer::AddGroup. Full vtable matches
// opcda.idl; this module only uses it for QueryInterface().
struct IOPCGroupStateMgt : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetState(
        DWORD* pUpdateRate, BOOL* pActive, LPWSTR* ppName, LONG* pTimeBias,
        FLOAT* pPercentDeadband, DWORD* pLCID, OPCHANDLE* phClientGroup,
        OPCHANDLE* phServerGroup) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetState(
        DWORD* pRequestedUpdateRate, DWORD* pRevisedUpdateRate, BOOL* pActive,
        LONG* pTimeBias, FLOAT* pPercentDeadband, DWORD* pLCID,
        OPCHANDLE* phClientGroup) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetName(LPCWSTR szName) = 0;
    virtual HRESULT STDMETHODCALLTYPE CloneGroup(
        LPCWSTR szName, REFIID riid, LPUNKNOWN* ppUnk) = 0;
};

// IOPCItemMgt: AddItems is slot 0; all slots match opcda.idl so the vtable
// layout is exact.
struct IOPCItemMgt : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE AddItems(
        DWORD dwCount, OPCITEMDEF* pItemArray,
        OPCITEMRESULT** ppAddResults, HRESULT** ppErrors) = 0;
    virtual HRESULT STDMETHODCALLTYPE ValidateItems(
        DWORD dwCount, OPCITEMDEF* pItemArray, BOOL bBlobUpdate,
        OPCITEMRESULT** ppValidationResults, HRESULT** ppErrors) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveItems(
        DWORD dwCount, OPCHANDLE* phServer, HRESULT** ppErrors) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetActiveState(
        DWORD dwCount, OPCHANDLE* phServer, BOOL bActive,
        HRESULT** ppErrors) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetClientHandles(
        DWORD dwCount, OPCHANDLE* phServer, OPCHANDLE* phClient,
        HRESULT** ppErrors) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDatatypes(
        DWORD dwCount, OPCHANDLE* phServer, VARTYPE* pRequestedDatatypes,
        HRESULT** ppErrors) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateEnumerator(
        REFIID riid, LPUNKNOWN* ppUnk) = 0;
};

// IOPCSyncIO: synchronous read of server item handles (slot 0 = Read).
struct IOPCSyncIO : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Read(
        OPCDATASOURCE dwSource, DWORD dwCount, OPCHANDLE* phServer,
        OPCITEMSTATE** ppItemValues, HRESULT** ppErrors) = 0;
    virtual HRESULT STDMETHODCALLTYPE Write(
        DWORD dwCount, OPCHANDLE* phServer, VARIANT* pItemValues,
        HRESULT** ppErrors) = 0;
};

template <class T>
class ComPtr {
public:
    ComPtr() : p_(NULL) {}
    ~ComPtr() { if (p_) p_->Release(); }
    T* get() const { return p_; }
    T* operator->() const { return p_; }
    T** put() {
        if (p_) { p_->Release(); p_ = NULL; }
        return &p_;
    }
    void reset() { if (p_) { p_->Release(); p_ = NULL; } }
private:
    ComPtr(const ComPtr&);
    ComPtr& operator=(const ComPtr&);
    T* p_;
};

static std::wstring ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, NULL, 0);
    if (n <= 0) return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, &w[0], n);
    if (!w.empty() && w[w.size() - 1] == L'\0') w.resize(w.size() - 1);
    return w;
}

static std::string HrText(const char* where, HRESULT hr) {
    char buf[256];
    sprintf(buf, "%s failed (HRESULT=0x%08lX)", where, (unsigned long)hr);
    return buf;
}

static std::string NumText(double v) {
    char buf[64];
    sprintf(buf, "%.6g", v);
    return buf;
}

static std::string QualityText(unsigned long q) {
    if (q == OPC_QUALITY_GOOD) return "GOOD";
    if ((q & OPC_QUALITY_BAD) != 0) return "BAD";
    if ((q & OPC_QUALITY_UNCERTAIN) != 0) return "UNCERTAIN";
    return "QUALITY=0x" + NumText((double)q);
}

static bool QualityIsBad(unsigned long q) { return (q & OPC_QUALITY_BAD) != 0; }
static bool QualityIsUncertain(unsigned long q) {
    return !QualityIsBad(q) && (q & OPC_QUALITY_UNCERTAIN) != 0;
}

struct OpcTagSnapshot {
    std::string opcItem;
    std::wstring itemId;
};

static bool IsBlankText(const std::string& s) {
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') return false;
    }
    return true;
}

// OPC DA returns quality as a 16-bit value: top two bits 0xC0=GOOD,
// 0x40=UNCERTAIN, 0x00=BAD. Map it to the extended flags used by OpcTagState
// and the tests so that live protection reacts to BAD/UNCERTAIN correctly.
static unsigned long NormalizeOpcQuality(WORD raw) {
    WORD base = (WORD)(raw & 0x00C0);
    if (base == 0x00C0) return OPC_QUALITY_GOOD;
    if (base == 0x0040) return OPC_QUALITY_UNCERTAIN;
    return OPC_QUALITY_BAD;
}

static bool VariantToDouble(const VARIANT& v, double& out) {
    switch (v.vt) {
        case VT_BOOL: out = (v.boolVal != VARIANT_FALSE) ? 1.0 : 0.0; return true;
        case VT_I1:   out = (double)v.cVal; return true;
        case VT_UI1:  out = (double)v.bVal; return true;
        case VT_I2:   out = (double)v.iVal; return true;
        case VT_UI2:  out = (double)v.uiVal; return true;
        case VT_I4:   out = (double)v.lVal; return true;
        case VT_UI4:  out = (double)v.ulVal; return true;
        case VT_INT:  out = (double)v.intVal; return true;
        case VT_UINT: out = (double)v.uintVal; return true;
        case VT_I8:   out = (double)v.llVal; return true;
        case VT_UI8:  out = (double)v.ullVal; return true;
        case VT_R4:   out = (double)v.fltVal; return true;
        case VT_R8:   out = v.dblVal; return true;
        default:      return false;
    }
}

class CoInitScope {
public:
    CoInitScope() : result_(E_FAIL), needUninit_(false) {
        result_ = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
        if (SUCCEEDED(result_)) needUninit_ = true;
    }
    ~CoInitScope() {
        if (needUninit_) CoUninitialize();
    }
    bool ok() const { return SUCCEEDED(result_) || result_ == RPC_E_CHANGED_MODE; }
    HRESULT result() const { return result_; }
private:
    HRESULT result_;
    bool needUninit_;
    CoInitScope(const CoInitScope&);
    CoInitScope& operator=(const CoInitScope&);
};

// ---------------------------------------------------------------------------
// Logging
// ---------------------------------------------------------------------------
static std::string g_logPath;

static void InitLogPath() {
    char path[MAX_PATH];
    if (GetModuleFileNameA(NULL, path, MAX_PATH) > 0) {
        std::string p(path);
        size_t pos = p.find_last_of("\\/");
        if (pos != std::string::npos) p = p.substr(0, pos + 1);
        g_logPath = p + "opcda_modbus.log";
    } else {
        g_logPath = "opcda_modbus.log";
    }
}

static void LogToFile(const std::string& msg) {
    if (g_logPath.empty()) InitLogPath();
    FILE* f = fopen(g_logPath.c_str(), "a");
    if (!f) f = fopen("opcda_modbus.log", "a");
    if (f) {
        SYSTEMTIME st;
        GetLocalTime(&st);
        char ts[32];
        sprintf(ts, "%04u-%02u-%02u %02u:%02u:%02u",
                st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        std::string line = std::string("[") + ts + "] " + msg + "\n";
        fwrite(line.data(), 1, line.size(), f);
        fclose(f);
    }
}

void OpcClient::LogLine(const std::string& msg) { LogToFile(msg); }

// ---------------------------------------------------------------------------
// Fault / quality helpers
// ---------------------------------------------------------------------------
bool OpcClient::ValidateFaultValue(const RegisterEntry& e, std::string& err) {
    err.clear();
    if (!std::isfinite(e.fault_value)) {
        err = "fault_value is NaN or infinite";
        return false;
    }
    double lo = 0.0, hi = 0.0;
    switch (e.type) {
        case RT_BOOL:  lo = 0.0; hi = 1.0; break;
        case RT_16:    lo = 0.0; hi = 65535.0; break;
        case RT_32:    lo = 0.0; hi = 4294967295.0; break;
        case RT_FLOAT: lo = -3.402823466e+38; hi = 3.402823466e+38; break;
        case RT_DOUBLE: lo = -1.7976931348623157e308; hi = 1.7976931348623157e308; break;
        default:       err = "unknown type"; return false;
    }
    if (e.fault_value < lo || e.fault_value > hi) {
        char buf[160];
        sprintf(buf, "fault_value=%g out of range for type %s (%g..%g)",
                e.fault_value, RegisterMap::typeToString(e.type).c_str(), lo, hi);
        err = buf;
        return false;
    }
    return true;
}

double OpcClient::ClampToType(RegisterType t, double v) {
    if (!std::isfinite(v)) return 0.0;
    switch (t) {
        case RT_BOOL: return (v != 0.0) ? 1.0 : 0.0;
        case RT_16:   if (v < 0) v = 0; if (v > 65535) v = 65535; return v;
        case RT_32:   if (v < 0) v = 0; if (v > 4294967295.0) v = 4294967295.0; return v;
        case RT_FLOAT:
        case RT_DOUBLE: return v;
    }
    return v;
}

RegisterEntry* OpcClient::findEntryLocked(const std::string& opcItem) {
    for (size_t i = 0; i < rm_.entries().size(); ++i) {
        if (rm_.entries()[i].opc_item == opcItem) return &rm_.entries()[i];
    }
    return NULL;
}

// ---------------------------------------------------------------------------
// Unified BAD / UNCERTAIN / above-Max protection
// ---------------------------------------------------------------------------
bool OpcClient::applyValue(const std::string& opcItem, double value, unsigned long quality,
                           const FILETIME* timestamp, HRESULT errorCode) {
    EnterCriticalSection(&cs_);

    RegisterEntry* e = findEntryLocked(opcItem);
    if (!e) {
        LeaveCriticalSection(&cs_);
        return false;
    }

    OpcTagState st;
    st.opcItem = opcItem;
    st.value = value;
    st.quality = quality;
    st.badQuality = QualityIsBad(quality);
    st.uncertainQuality = QualityIsUncertain(quality);
    st.aboveMax = (value > e->max_limit);
    st.errorCode = (errorCode == S_OK) ? S_OK : errorCode;
    st.haveTimestamp = (timestamp != NULL &&
                        (timestamp->dwHighDateTime != 0 || timestamp->dwLowDateTime != 0));
    if (st.haveTimestamp) st.timestamp = *timestamp;
    else st.timestamp = FILETIME();
    st.hasValue = true;
    st.tick = GetTickCount();

    std::string ferr;
    if (!ValidateFaultValue(*e, ferr)) {
        st.protection = "INVALID_FAULT_VALUE";
        st.effective = 0.0;
        states_[opcItem] = st;
        rm_.setValue(e->address, 0.0);
        std::string prev = lastProtection_[opcItem];
        if (prev != st.protection) {
            LogLine("FAULT_VALUE_INVALID item=" + opcItem + " (" + ferr +
                    "); writing safe 0, raw value NOT passed to Modbus");
            lastProtection_[opcItem] = st.protection;
        }
        LeaveCriticalSection(&cs_);
        return false;
    }

    bool bad = st.badQuality;
    bool unc = st.uncertainQuality;
    bool above = st.aboveMax;
    bool needFault = bad || unc || above;

    if (!needFault) {
        st.protection = "";
        st.effective = value;
        states_[opcItem] = st;
        rm_.setValue(e->address, value);
        lastValid_[opcItem] = value;
        lastQuality_[opcItem] = quality;
        std::string prev = lastProtection_[opcItem];
        if (!prev.empty()) {
            LogLine("RECOVERED item=" + opcItem + " quality=" + QualityText(quality) +
                    " value=" + NumText(value) + " (was " + prev + ")");
        }
        lastProtection_[opcItem] = "";
        LeaveCriticalSection(&cs_);
        return true;
    }

    double out;
    const char* reason = bad ? "BAD" : (unc ? "UNCERTAIN" : "above_max");
    st.protection = reason;
    if (e->fault_mode == "zero") {
        out = 0.0;
    } else if (e->fault_mode == "hold_last") {
        std::map<std::string, double>::iterator it = lastValid_.find(opcItem);
        out = (it == lastValid_.end()) ? 0.0 : it->second;
    } else {
        // "above_max" and "fault_value": substitute the configured fault value.
        out = e->fault_value;
    }
    out = ClampToType(e->type, out);
    st.effective = out;
    states_[opcItem] = st;
    rm_.setValue(e->address, out);
    lastQuality_[opcItem] = quality;

    // Log only state transitions (plus a one-time invalid-fault-value notice),
    // never every poll tick. A protection that stays active is silent.
    std::string prev = lastProtection_[opcItem];
    if (prev != st.protection) {
        char buf[320];
        sprintf(buf, "PROTECTION item=%s quality=%s reason=%s value=%s max=%s mode=%s -> %s",
                opcItem.c_str(), QualityText(quality).c_str(), reason, NumText(value).c_str(),
                NumText(e->max_limit).c_str(), e->fault_mode.c_str(), NumText(out).c_str());
        LogLine(buf);
        lastProtection_[opcItem] = st.protection;
    }
    LeaveCriticalSection(&cs_);
    return true;
}

void OpcClient::getTagStates(std::vector<OpcTagState>& out) {
    EnterCriticalSection(&cs_);
    out.clear();
    out.reserve(states_.size());
    std::map<std::string, OpcTagState>::const_iterator it;
    for (it = states_.begin(); it != states_.end(); ++it) out.push_back(it->second);
    LeaveCriticalSection(&cs_);
}

void OpcClient::readBuffer(std::vector<std::pair<std::string, double> >& out) {
    EnterCriticalSection(&cs_);
    out = buffer_;
    LeaveCriticalSection(&cs_);
}

// ---------------------------------------------------------------------------
// COM connection / real OPC DA reads
// ---------------------------------------------------------------------------
bool OpcClient::connect(const std::string& progId, std::string& err) {
    err.clear();
    if (IsBlankText(progId)) { err = "OPC ProgID is empty"; return false; }
    InitLogPath();

    // COM apartment initialization happens on the polling thread (threadProc)
    // and in readOnce(); connect() itself must not leak a CoInitializeEx refcount
    // on the GUI thread.
    EnterCriticalSection(&cs_);
    progId_ = progId;
    lastReadFailure_.clear();
    lastReadFailureTick_ = 0;
    LeaveCriticalSection(&cs_);
    connected_ = true;
    LogLine("OPC connected ProgID=" + progId + " (polling via IOPCItemMgt/IOPCSyncIO in readOnce)");
    return true;
}

bool OpcClient::addTag(const std::string& itemId, const std::string& opcItem, std::string& err) {
    err.clear();
    if (IsBlankText(itemId) || IsBlankText(opcItem)) {
        err = "tag item id / opc item must not be empty";
        return false;
    }
    EnterCriticalSection(&cs_);
    bool exists = false;
    for (size_t i = 0; i < tags_.size(); ++i)
        if (tags_[i].opcItem == opcItem) { exists = true; break; }
    if (!exists) {
        OpcTag t;
        t.itemId = itemId;
        t.opcItem = opcItem;
        tags_.push_back(t);
    }
    LeaveCriticalSection(&cs_);
    return true;
}

void OpcClient::removeTag(const std::string& opcItem) {
    EnterCriticalSection(&cs_);
    for (size_t i = 0; i < tags_.size();) {
        if (tags_[i].opcItem == opcItem) tags_.erase(tags_.begin() + i);
        else ++i;
    }
    LeaveCriticalSection(&cs_);
}

void OpcClient::LogReadFailureThrottled(const std::string& msg) {
    DWORD now = GetTickCount();
    if (!lastReadFailure_.empty() && lastReadFailure_ == msg &&
        lastReadFailureTick_ != 0 && (now - lastReadFailureTick_) < 30000) {
        return;
    }
    lastReadFailure_ = msg;
    lastReadFailureTick_ = (now != 0) ? now : 1;
    LogLine(msg);
}

bool OpcClient::readOnce() {
    // Real OPC DA read via IOPCSyncIO. Best-effort: if the COM surface is
    // unavailable or any call fails, log (throttled) and return false. Polling
    // continues and existing register values stay untouched until a good read.
    if (!connected_) return false;

    std::vector<OpcTagSnapshot> items;
    std::string progIdCopy;
    EnterCriticalSection(&cs_);
    progIdCopy = progId_;
    for (size_t i = 0; i < tags_.size(); ++i) {
        if (IsBlankText(tags_[i].opcItem) || IsBlankText(tags_[i].itemId)) continue;
        OpcTagSnapshot s;
        s.opcItem = tags_[i].opcItem;
        s.itemId = ToWide(tags_[i].itemId);
        if (s.itemId.empty()) continue;
        items.push_back(s);
    }
    LeaveCriticalSection(&cs_);

    if (items.empty()) {
        LogReadFailureThrottled("READ skipped: no valid non-empty OPC items");
        return false;
    }
    if (IsBlankText(progIdCopy)) {
        LogReadFailureThrottled("READ skipped: OPC ProgID is empty");
        return false;
    }

    // Balance COM initialization even when called outside the polling thread.
    // The STA COM objects below are created and released on this same thread.
    CoInitScope co;
    if (!co.ok()) {
        LogReadFailureThrottled("READ " + HrText("CoInitializeEx", co.result()));
        return false;
    }

    std::wstring wprog = ToWide(progIdCopy);
    if (wprog.empty()) {
        LogReadFailureThrottled("READ skipped: cannot convert OPC ProgID");
        return false;
    }
    CLSID clsid;
    HRESULT hr = CLSIDFromProgID(wprog.c_str(), &clsid);
    if (FAILED(hr)) {
        LogReadFailureThrottled("READ CLSIDFromProgID failed for " + progIdCopy +
                                ": " + HrText("CLSIDFromProgID", hr));
        return false;
    }

    ComPtr<IUnknown> pUnk;
    hr = CoCreateInstance(clsid, NULL, CLSCTX_LOCAL_SERVER, IID_IUnknown,
                          (void**)pUnk.put());
    if (FAILED(hr) || !pUnk.get()) {
        LogReadFailureThrottled("READ " + HrText("CoCreateInstance", hr));
        return false;
    }
    ComPtr<IOPCServer> pServer;
    hr = pUnk->QueryInterface(IID_IOPCServer, (void**)pServer.put());
    if (FAILED(hr) || !pServer.get()) {
        LogReadFailureThrottled("READ " + HrText("QueryInterface(IOPCServer)", hr));
        return false;
    }

    OPCHANDLE hGroup = 0;
    DWORD revised = 0;
    ComPtr<IOPCGroupStateMgt> pGroupState;
    hr = pServer->AddGroup(L"opcda-modbus-runtime", TRUE, 1000, 0, NULL, NULL,
                           (DWORD)LOCALE_SYSTEM_DEFAULT, &hGroup, &revised,
                           IID_IOPCGroupStateMgt, (LPUNKNOWN*)pGroupState.put());
    if (FAILED(hr) || !pGroupState.get() || hGroup == 0) {
        LogReadFailureThrottled("READ " + HrText("AddGroup(IOPCGroupStateMgt)", hr));
        pGroupState.reset();
        if (hGroup != 0) pServer->RemoveGroup(hGroup, TRUE);
        return false;
    }

    ComPtr<IOPCItemMgt> pItemMgt;
    hr = pGroupState->QueryInterface(IID_IOPCItemMgt, (void**)pItemMgt.put());
    if (FAILED(hr) || !pItemMgt.get()) {
        LogReadFailureThrottled("READ " + HrText("QueryInterface(IOPCItemMgt)", hr));
        pGroupState.reset();
        pServer->RemoveGroup(hGroup, TRUE);
        return false;
    }
    ComPtr<IOPCSyncIO> pSyncIO;
    hr = pGroupState->QueryInterface(IID_IOPCSyncIO, (void**)pSyncIO.put());
    if (FAILED(hr) || !pSyncIO.get()) {
        LogReadFailureThrottled("READ " + HrText("QueryInterface(IOPCSyncIO)", hr));
        pItemMgt.reset();
        pGroupState.reset();
        pServer->RemoveGroup(hGroup, TRUE);
        return false;
    }

    const size_t nItems = items.size();
    std::vector<OPCITEMDEF> defs(nItems);
    bool defsValid = (nItems > 0 && nItems <= 0x7FFFFFFFUL);
    for (size_t i = 0; i < nItems; ++i) {
        OPCITEMDEF& d = defs[i];
        memset(&d, 0, sizeof(d));
        d.szAccessPath = NULL;
        d.szItemID = const_cast<LPWSTR>(items[i].itemId.c_str());
        d.bActive = TRUE;
        d.hClient = (OPCHANDLE)i;
        d.dwBlobSize = 0;
        d.pBlob = NULL;
        d.vtRequestedDataType = VT_EMPTY;
        d.wReserved = 0;
        if (d.szItemID == NULL || items[i].itemId.empty()) defsValid = false;
    }
    if (!defsValid) {
        LogReadFailureThrottled("READ skipped: invalid/empty OPCITEMDEF entry");
        pSyncIO.reset();
        pItemMgt.reset();
        pGroupState.reset();
        pServer->RemoveGroup(hGroup, TRUE);
        return false;
    }

    OPCITEMRESULT* pResults = NULL;
    HRESULT* pErrors = NULL;
    hr = pItemMgt->AddItems((DWORD)defs.size(), &defs[0], &pResults, &pErrors);
    if (FAILED(hr) || !pResults || !pErrors) {
        std::string msg = "READ IOPCItemMgt::AddItems failed: " + HrText("AddItems", hr);
        if (SUCCEEDED(hr) && (!pResults || !pErrors)) msg += " (null result arrays)";
        LogReadFailureThrottled(msg);
        if (pResults) {
            if (pErrors) {
                for (size_t i = 0; i < nItems; ++i)
                    if (pResults[i].pBlob) CoTaskMemFree(pResults[i].pBlob);
            }
            CoTaskMemFree(pResults);
        }
        if (pErrors) CoTaskMemFree(pErrors);
        pSyncIO.reset();
        pItemMgt.reset();
        pGroupState.reset();
        pServer->RemoveGroup(hGroup, TRUE);
        return false;
    }

    std::vector<OPCHANDLE> serverHandles;
    std::vector<std::string> handleItems;
    serverHandles.reserve(nItems);
    handleItems.reserve(nItems);
    size_t failedItems = 0;
    HRESULT firstItemErr = S_OK;
    for (size_t i = 0; i < nItems; ++i) {
        if (FAILED(pErrors[i]) || pResults[i].hServer == 0) {
            if (failedItems == 0) firstItemErr = pErrors[i];
            ++failedItems;
        } else {
            serverHandles.push_back(pResults[i].hServer);
            handleItems.push_back(items[i].opcItem);
        }
        if (pResults[i].pBlob) CoTaskMemFree(pResults[i].pBlob);
    }
    CoTaskMemFree(pResults);
    CoTaskMemFree(pErrors);
    pResults = NULL;
    pErrors = NULL;

    if (failedItems > 0) {
        char buf[192];
        sprintf(buf, "READ IOPCItemMgt::AddItems: %u of %u item(s) failed (first HRESULT=0x%08lX)",
                (unsigned)failedItems, (unsigned)nItems, (unsigned long)firstItemErr);
        LogReadFailureThrottled(buf);
    }
    if (serverHandles.empty()) {
        LogReadFailureThrottled("READ IOPCItemMgt::AddItems rejected all items");
        pSyncIO.reset();
        pItemMgt.reset();
        pGroupState.reset();
        pServer->RemoveGroup(hGroup, TRUE);
        return false;
    }

    const size_t nRead = serverHandles.size();
    OPCITEMSTATE* pStates = NULL;
    HRESULT* pReadErrors = NULL;
    hr = pSyncIO->Read(OPC_DS_CACHE, (DWORD)nRead, &serverHandles[0],
                       &pStates, &pReadErrors);
    if (FAILED(hr) || !pStates || !pReadErrors) {
        std::string msg = "READ IOPCSyncIO::Read failed: " + HrText("Read", hr);
        if (SUCCEEDED(hr) && (!pStates || !pReadErrors)) msg += " (null result arrays)";
        LogReadFailureThrottled(msg);
        if (pStates) {
            if (pReadErrors) {
                for (size_t i = 0; i < nRead; ++i)
                    VariantClear(&pStates[i].vDataValue);
            }
            CoTaskMemFree(pStates);
        }
        if (pReadErrors) CoTaskMemFree(pReadErrors);
        pSyncIO.reset();
        pItemMgt.reset();
        pGroupState.reset();
        pServer->RemoveGroup(hGroup, TRUE);
        return false;
    }

    size_t readFailed = 0;
    HRESULT firstReadErr = S_OK;
    for (size_t i = 0; i < nRead; ++i) {
        if (FAILED(pReadErrors[i])) {
            if (readFailed == 0) firstReadErr = pReadErrors[i];
            ++readFailed;
        } else {
            double val = 0.0;
            if (VariantToDouble(pStates[i].vDataValue, val)) {
                FILETIME ts = pStates[i].ftTimeStamp;
                bool haveTs = (ts.dwHighDateTime != 0 || ts.dwLowDateTime != 0);
                unsigned long q = NormalizeOpcQuality(pStates[i].wQuality);
                applyValue(handleItems[i], val, q, haveTs ? &ts : NULL, pReadErrors[i]);
            }
        }
        VariantClear(&pStates[i].vDataValue);
    }
    CoTaskMemFree(pStates);
    CoTaskMemFree(pReadErrors);

    if (readFailed > 0) {
        char buf[192];
        sprintf(buf, "READ IOPCSyncIO::Read: %u of %u item(s) failed (first HRESULT=0x%08lX)",
                (unsigned)readFailed, (unsigned)nRead, (unsigned long)firstReadErr);
        LogReadFailureThrottled(buf);
    }

    pSyncIO.reset();
    pItemMgt.reset();
    pGroupState.reset();
    pServer->RemoveGroup(hGroup, TRUE);
    return readFailed < nRead;
}

// ---------------------------------------------------------------------------
// Worker thread
// ---------------------------------------------------------------------------
DWORD WINAPI OpcClient::threadProc(LPVOID p) {
    OpcClient* self = (OpcClient*)p;
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        LogLine("OPC polling thread: " + HrText("CoInitializeEx", hr));
        self->running_ = false;
        return 0;
    }
    self->runLoop();
    if (SUCCEEDED(hr)) CoUninitialize();
    return 0;
}

void OpcClient::runLoop() {
    running_ = true;
    int intervalMs = (int)pollIntervalMs_;
    if (intervalMs <= 0) intervalMs = 1000;

    while (running_) {
        if (connected_) {
            bool ok = readOnce();
            if (!ok) {
                // Transient COM failure: keep polling, but log at most once
                // per 30 seconds instead of every tick.
                DWORD now = GetTickCount();
                if (lastFailureLogTick_ == 0 ||
                    (now - lastFailureLogTick_) > 30000) {
                    LogLine("POLL read failed (server may be down or COM unavailable)");
                    lastFailureLogTick_ = now;
                }
            }
        } else {
            Sleep(1000);
            continue;
        }
        Sleep(intervalMs > 0 ? intervalMs : 1000);
    }
    running_ = false;
}

void OpcClient::startThread() {
    if (running_) return;
    running_ = true;
    hThread_ = CreateThread(NULL, 0, threadProc, this, 0, NULL);
}

void OpcClient::stopThread() {
    running_ = false;
    if (hThread_) {
        WaitForSingleObject(hThread_, 2000);
        CloseHandle(hThread_);
        hThread_ = NULL;
    }
}

OpcClient::OpcClient(RegisterMap& rm)
    : rm_(rm), connected_(false), running_(false), hThread_(NULL),
      lastFailureLogTick_(0), lastReadFailureTick_(0), pollIntervalMs_(1000) {
    InitializeCriticalSection(&cs_);
}

OpcClient::~OpcClient() {
    stopThread();
    disconnect();
    DeleteCriticalSection(&cs_);
}

void OpcClient::disconnect() {
    connected_ = false;
}