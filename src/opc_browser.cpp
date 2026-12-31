#include "opc_browser.h"
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <set>

// ---------------------------------------------------------------------------
// Minimal OPC DA client interfaces (XP-compatible, C++98, no WDK headers).
// Method order and struct layouts follow OPC Foundation opcda.idl.
// ---------------------------------------------------------------------------

static const IID IID_IOPCServer =
    { 0x39c13a4d, 0x011e, 0x11d0, { 0x96, 0x75, 0x00, 0x20, 0xaf, 0xd8, 0xad, 0xb3 } };
static const IID IID_IOPCBrowseServerAddressSpace =
    { 0x39c13a4f, 0x011e, 0x11d0, { 0x96, 0x75, 0x00, 0x20, 0xaf, 0xd8, 0xad, 0xb3 } };
static const IID IID_IOPCItemMgt =
    { 0x39c13a54, 0x011e, 0x11d0, { 0x96, 0x75, 0x00, 0x20, 0xaf, 0xd8, 0xad, 0xb3 } };
static const IID IID_IOPCItemProperties =
    { 0x39c13a72, 0x011e, 0x11d0, { 0x96, 0x75, 0x00, 0x20, 0xaf, 0xd8, 0xad, 0xb3 } };

enum {
    OPC_BRANCH = 1,
    OPC_LEAF = 2,
    OPC_FLAT = 3
};
enum {
    OPC_NS_HIERARCHIAL = 1,
    OPC_NS_FLAT = 2
};
enum {
    OPC_BROWSE_UP = 1,
    OPC_BROWSE_DOWN = 2,
    OPC_BROWSE_TO = 3
};

typedef DWORD OPCHANDLE;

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

struct IOPCBrowseServerAddressSpace : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE QueryOrganization(
        int* pNameSpaceType) = 0;
    virtual HRESULT STDMETHODCALLTYPE ChangeBrowsePosition(
        int dwBrowseDirection, LPCWSTR szString) = 0;
    virtual HRESULT STDMETHODCALLTYPE BrowseOPCItemIDs(
        int dwBrowseFilterType, LPCWSTR szFilterCriteria,
        VARTYPE vtDataTypeFilter, DWORD dwAccessRightsFilter,
        IEnumStringX** ppIEnumString) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetItemID(
        LPWSTR szItemDataID, LPWSTR* szItemID) = 0;
    virtual HRESULT STDMETHODCALLTYPE BrowseAccessPaths(
        LPCWSTR szItemID, IEnumStringX** ppIEnumString) = 0;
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

struct IOPCItemProperties : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE QueryAvailableProperties(
        LPWSTR szItemID, DWORD* pdwCount, DWORD** ppPropertyIDs,
        LPWSTR** ppDescriptions, VARTYPE** ppvtDataTypes) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetItemProperties(
        LPWSTR szItemID, DWORD dwCount, DWORD* pdwPropertyIDs,
        VARIANT** ppvData, HRESULT** ppErrors) = 0;
    virtual HRESULT STDMETHODCALLTYPE LookupItemIDs(
        LPWSTR szItemID, DWORD dwCount, DWORD* pdwPropertyIDs,
        LPWSTR** ppszNewItemIDs, HRESULT** ppErrors) = 0;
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
    void reset() {
        if (p_) { p_->Release(); p_ = NULL; }
    }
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

static std::string WideToAnsi(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, NULL, 0, NULL, NULL);
    if (n <= 0) return std::string();
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, &s[0], n, NULL, NULL);
    if (!s.empty() && s[s.size() - 1] == '\0') s.resize(s.size() - 1);
    return s;
}

static std::string HrText(const char* where, HRESULT hr) {
    char buf[256];
    sprintf(buf, "%s failed (HRESULT=0x%08lX)", where, (unsigned long)hr);
    return buf;
}

static void AddNote(OpcBrowseResult& res, const std::string& note) {
    // Keep notes bounded; normally there are only a few.
    if (res.notes.size() < 32) res.notes.push_back(note);
}

static bool SetBrowseError(OpcBrowseResult& res, const char* stage, HRESULT hr) {
    res.stage = stage;
    res.hr = (unsigned long)hr;
    res.error = HrText(stage, hr);
    return false;
}

static bool ReadAllStrings(IEnumStringX* pEnum, std::vector<std::wstring>& out,
                           size_t limit, HRESULT& hrOut) {
    out.clear();
    hrOut = S_OK;
    for (;;) {
        LPOLESTR s = NULL;
        ULONG fetched = 0;
        HRESULT hr = pEnum->Next(1, &s, &fetched);
        if (hr == S_FALSE || fetched == 0) {
            if (s) CoTaskMemFree(s);
            return true;
        }
        if (FAILED(hr)) {
            if (s) CoTaskMemFree(s);
            hrOut = hr;
            return false;
        }
        if (s) {
            if (out.size() >= limit) {
                CoTaskMemFree(s);
                return true;
            }
            out.push_back(std::wstring(s));
            CoTaskMemFree(s);
        }
    }
}

struct BrowseCtx {
    IOPCBrowseServerAddressSpace* browse;
    OpcBrowseResult* result;
    std::set<std::string> seen;
    size_t maxTags;
    int branchCount;
    int getItemIdFailures;
    HRESULT lastGetItemIdHr;

    BrowseCtx() : browse(NULL), result(NULL), maxTags(10000), branchCount(0),
                  getItemIdFailures(0), lastGetItemIdHr(S_OK) {}
};

static void AddDiscoveredTag(BrowseCtx& ctx, const std::string& name,
                             const std::string& itemId) {
    if (itemId.empty()) return;
    if (ctx.result->tags.size() >= ctx.maxTags) {
        ctx.result->truncated = true;
        return;
    }
    if (!ctx.seen.insert(itemId).second) return;
    AutoMapTag tag;
    tag.name = name;
    tag.itemId = itemId;
    tag.vt = VT_EMPTY;
    ctx.result->tags.push_back(tag);
}

static bool BrowseFlat(BrowseCtx& ctx) {
    ComPtr<IEnumStringX> pEnum;
    HRESULT hr = ctx.browse->BrowseOPCItemIDs(OPC_FLAT, L"", VT_EMPTY, 0, pEnum.put());
    if (FAILED(hr)) {
        // Some old servers report a flat namespace but accept OPC_LEAF.
        hr = ctx.browse->BrowseOPCItemIDs(OPC_LEAF, L"", VT_EMPTY, 0, pEnum.put());
        if (FAILED(hr)) return SetBrowseError(*ctx.result, "BrowseOPCItemIDs(OPC_FLAT)", hr);
    }
    std::vector<std::wstring> names;
    HRESULT ehr = S_OK;
    if (!ReadAllStrings(pEnum.get(), names, ctx.maxTags + 1, ehr)) {
        return SetBrowseError(*ctx.result, "IEnumString::Next", ehr);
    }
    for (size_t i = 0; i < names.size(); ++i) {
        std::string id = WideToAnsi(names[i]);
        AddDiscoveredTag(ctx, id, id);
    }
    if (names.size() > ctx.maxTags) ctx.result->truncated = true;
    return true;
}

static bool BrowseHierarchical(BrowseCtx& ctx, int depth) {
    if (ctx.result->tags.size() >= ctx.maxTags) {
        ctx.result->truncated = true;
        return true;
    }
    if (depth > 32) {
        ctx.result->truncated = true;
        return true;
    }
    ctx.branchCount++;

    std::vector<std::wstring> branches;
    std::vector<std::wstring> leaves;
    HRESULT hr = S_OK;
    {
        ComPtr<IEnumStringX> pEnum;
        hr = ctx.browse->BrowseOPCItemIDs(OPC_BRANCH, L"", VT_EMPTY, 0, pEnum.put());
        if (FAILED(hr)) {
            return SetBrowseError(*ctx.result, "BrowseOPCItemIDs(OPC_BRANCH)", hr);
        }
        HRESULT ehr = S_OK;
        if (!ReadAllStrings(pEnum.get(), branches, ctx.maxTags + 1, ehr)) {
            return SetBrowseError(*ctx.result, "IEnumString::Next(branches)", ehr);
        }
        if (branches.size() > ctx.maxTags) ctx.result->truncated = true;
    }
    {
        ComPtr<IEnumStringX> pEnum;
        hr = ctx.browse->BrowseOPCItemIDs(OPC_LEAF, L"", VT_EMPTY, 0, pEnum.put());
        if (FAILED(hr)) {
            return SetBrowseError(*ctx.result, "BrowseOPCItemIDs(OPC_LEAF)", hr);
        }
        HRESULT ehr = S_OK;
        if (!ReadAllStrings(pEnum.get(), leaves, ctx.maxTags + 1, ehr)) {
            return SetBrowseError(*ctx.result, "IEnumString::Next(leaves)", ehr);
        }
    }

    for (size_t i = 0; i < leaves.size(); ++i) {
        if (ctx.result->tags.size() >= ctx.maxTags) {
            ctx.result->truncated = true;
            break;
        }
        std::wstring leaf = leaves[i];
        LPOLESTR pItemId = NULL;
        hr = ctx.browse->GetItemID(const_cast<LPWSTR>(leaf.c_str()), &pItemId);
        if (SUCCEEDED(hr) && pItemId && *pItemId) {
            AddDiscoveredTag(ctx, WideToAnsi(leaf), WideToAnsi(std::wstring(pItemId)));
        } else {
            ctx.getItemIdFailures++;
            ctx.lastGetItemIdHr = hr;
        }
        if (pItemId) CoTaskMemFree(pItemId);
    }

    for (size_t i = 0; i < branches.size(); ++i) {
        if (ctx.result->tags.size() >= ctx.maxTags) {
            ctx.result->truncated = true;
            break;
        }
        hr = ctx.browse->ChangeBrowsePosition(OPC_BROWSE_DOWN, branches[i].c_str());
        if (FAILED(hr)) {
            return SetBrowseError(*ctx.result, "ChangeBrowsePosition(OPC_BROWSE_DOWN)", hr);
        }
        bool ok = BrowseHierarchical(ctx, depth + 1);
        if (!ok) return false;
        hr = ctx.browse->ChangeBrowsePosition(OPC_BROWSE_UP, NULL);
        if (FAILED(hr)) {
            return SetBrowseError(*ctx.result, "ChangeBrowsePosition(OPC_BROWSE_UP)", hr);
        }
    }
    return true;
}

// Resolve canonical data types efficiently through IOPCServer::AddGroup and
// IOPCItemMgt::AddItems/RemoveItems (items are added inactive and removed
// immediately, so no subscription is left behind on the server).
static void ResolveTypesViaItemMgt(IUnknown* pUnk, OpcBrowseResult& res) {
    ComPtr<IOPCServer> pServer;
    HRESULT hr = pUnk->QueryInterface(IID_IOPCServer, (void**)pServer.put());
    if (FAILED(hr)) {
        AddNote(res, "Browse tags: IOPCServer unavailable for type lookup: " +
                     std::string(HrText("QueryInterface(IOPCServer)", hr)));
        return;
    }

    OPCHANDLE hGroup = 0;
    DWORD revised = 0;
    ComPtr<IOPCItemMgt> pItemMgt;
    hr = pServer->AddGroup(L"opcda-modbus-browse", FALSE, 1000, 0, NULL, NULL,
                           (DWORD)LOCALE_SYSTEM_DEFAULT, &hGroup, &revised,
                           IID_IOPCItemMgt, (LPUNKNOWN*)pItemMgt.put());
    if (FAILED(hr) || !pItemMgt.get()) {
        AddNote(res, "Browse tags: IOPCServer::AddGroup failed for type lookup: " +
                     std::string(HrText("AddGroup", hr)));
        if (SUCCEEDED(hr) && hGroup != 0) pServer->RemoveGroup(hGroup, TRUE);
        return;
    }

    const DWORD BATCH = 100;
    int failedBatches = 0;
    HRESULT firstBatchHr = S_OK;
    int failedRemove = 0;

    for (size_t base = 0; base < res.tags.size(); base += BATCH) {
        DWORD n = (DWORD)((res.tags.size() - base < BATCH) ? (res.tags.size() - base) : BATCH);
        std::vector<std::wstring> wids(n);
        std::vector<OPCITEMDEF> defs(n);
        memset(&defs[0], 0, sizeof(OPCITEMDEF) * n);
        for (DWORD i = 0; i < n; ++i) {
            wids[i] = ToWide(res.tags[base + i].itemId);
            defs[i].szAccessPath = NULL;
            defs[i].szItemID = wids[i].empty() ? NULL : const_cast<LPWSTR>(wids[i].c_str());
            defs[i].bActive = FALSE;
            defs[i].hClient = i;
            defs[i].dwBlobSize = 0;
            defs[i].pBlob = NULL;
            defs[i].vtRequestedDataType = VT_EMPTY;
            defs[i].wReserved = 0;
        }

        OPCITEMRESULT* pResults = NULL;
        HRESULT* pErrors = NULL;
        hr = pItemMgt->AddItems(n, &defs[0], &pResults, &pErrors);
        if (FAILED(hr) || !pResults || !pErrors) {
            if (failedBatches == 0) firstBatchHr = hr;
            failedBatches++;
            if (pResults) CoTaskMemFree(pResults);
            if (pErrors) CoTaskMemFree(pErrors);
            continue;
        }

        std::vector<OPCHANDLE> handles;
        for (DWORD i = 0; i < n; ++i) {
            HRESULT itemHr = pErrors[i];
            if (SUCCEEDED(itemHr)) {
                if (pResults[i].vtCanonicalDataType != VT_EMPTY) {
                    res.tags[base + i].vt = (unsigned short)pResults[i].vtCanonicalDataType;
                }
                handles.push_back(pResults[i].hServer);
            }
            if (pResults[i].pBlob) CoTaskMemFree(pResults[i].pBlob);
        }
        CoTaskMemFree(pResults);
        CoTaskMemFree(pErrors);

        if (!handles.empty()) {
            HRESULT* pRemoveErrors = NULL;
            hr = pItemMgt->RemoveItems((DWORD)handles.size(), &handles[0], &pRemoveErrors);
            if (FAILED(hr)) failedRemove++;
            if (pRemoveErrors) CoTaskMemFree(pRemoveErrors);
        }
    }

    if (failedBatches > 0) {
        char buf[192];
        sprintf(buf, "Browse tags: IOPCItemMgt::AddItems failed for %d batch(es), HRESULT=0x%08lX",
                failedBatches, (unsigned long)firstBatchHr);
        AddNote(res, buf);
    }
    if (failedRemove > 0) {
        char buf[160];
        sprintf(buf, "Browse tags: IOPCItemMgt::RemoveItems failed for %d batch(es)", failedRemove);
        AddNote(res, buf);
    }

    pItemMgt.reset();
    pServer->RemoveGroup(hGroup, TRUE);
}

static unsigned short VariantToDataType(const VARIANT& v) {
    switch (v.vt) {
        case VT_I2: return (unsigned short)v.iVal;
        case VT_UI2: return (unsigned short)v.uiVal;
        case VT_I4: return (unsigned short)v.lVal;
        case VT_UI4: return (unsigned short)v.ulVal;
        default: return VT_EMPTY;
    }
}

// Fallback: ask IOPCItemProperties for OPC_PROPERTY_DATATYPE (property id 1)
// for tags whose type was not reported by IOPCItemMgt.
static void ResolveTypesViaProperties(IUnknown* pUnk, OpcBrowseResult& res) {
    int unknown = 0;
    for (size_t i = 0; i < res.tags.size(); ++i) {
        if (res.tags[i].vt == VT_EMPTY) unknown++;
    }
    if (unknown == 0) return;

    ComPtr<IOPCItemProperties> pProps;
    HRESULT hr = pUnk->QueryInterface(IID_IOPCItemProperties, (void**)pProps.put());
    if (FAILED(hr) || !pProps.get()) {
        char buf[192];
        sprintf(buf, "Browse tags: IOPCItemProperties unavailable for %d tag(s): HRESULT=0x%08lX",
                unknown, (unsigned long)hr);
        AddNote(res, buf);
        return;
    }

    int stillUnknown = 0;
    int propFailures = 0;
    HRESULT firstPropHr = S_OK;
    for (size_t i = 0; i < res.tags.size(); ++i) {
        if (res.tags[i].vt != VT_EMPTY) continue;
        std::wstring w = ToWide(res.tags[i].itemId);
        if (w.empty()) { stillUnknown++; continue; }
        LPWSTR item = const_cast<LPWSTR>(w.c_str());

        DWORD count = 0;
        DWORD* ids = NULL;
        LPWSTR* descs = NULL;
        VARTYPE* vts = NULL;
        hr = pProps->QueryAvailableProperties(item, &count, &ids, &descs, &vts);
        bool hasTypeProp = false;
        if (SUCCEEDED(hr) && ids) {
            for (DWORD k = 0; k < count; ++k) {
                if (ids[k] == 1) { hasTypeProp = true; break; }
            }
        }
        if (descs) {
            for (DWORD k = 0; k < count; ++k) {
                if (descs[k]) CoTaskMemFree(descs[k]);
            }
            CoTaskMemFree(descs);
        }
        if (ids) CoTaskMemFree(ids);
        if (vts) CoTaskMemFree(vts);

        if (FAILED(hr) || !hasTypeProp) {
            propFailures++;
            if (propFailures == 1) firstPropHr = SUCCEEDED(hr) ? E_FAIL : hr;
            stillUnknown++;
            continue;
        }

        DWORD propId = 1;
        VARIANT* values = NULL;
        HRESULT* pErrors = NULL;
        hr = pProps->GetItemProperties(item, 1, &propId, &values, &pErrors);
        if (SUCCEEDED(hr) && values && pErrors && SUCCEEDED(pErrors[0])) {
            unsigned short vt = VariantToDataType(values[0]);
            if (vt != VT_EMPTY) res.tags[i].vt = vt;
            else stillUnknown++;
        } else {
            propFailures++;
            if (propFailures == 1) firstPropHr = FAILED(hr) ? hr : (pErrors ? pErrors[0] : E_FAIL);
            stillUnknown++;
        }
        if (values) {
            VariantClear(&values[0]);
            CoTaskMemFree(values);
        }
        if (pErrors) CoTaskMemFree(pErrors);
    }

    if (propFailures > 0) {
        char buf[192];
        sprintf(buf, "Browse tags: IOPCItemProperties datatype lookup failed for %d tag(s), HRESULT=0x%08lX",
                stillUnknown, (unsigned long)firstPropHr);
        AddNote(res, buf);
    }
}

bool BrowseOpcServerTags(const std::string& progId, OpcBrowseResult& result) {
    result = OpcBrowseResult();
    result.progId = progId;
    if (progId.empty()) {
        result.stage = "Input";
        result.error = "OPC ProgID is empty";
        return false;
    }

    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    bool weInitialized = (hr == S_OK || hr == S_FALSE);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        return SetBrowseError(result, "CoInitializeEx", hr);
    }
    if (hr == RPC_E_CHANGED_MODE) {
        // OPC DA browsing requires an STA; a fresh worker thread starts as STA.
        return SetBrowseError(result, "CoInitializeEx(COINIT_APARTMENTTHREADED)", hr);
    }

    // Best-effort local COM security; RPC_E_TOO_LATE is harmless.
    CoInitializeSecurity(NULL, -1, NULL, NULL, RPC_C_AUTHN_LEVEL_CONNECT,
                         RPC_C_IMP_LEVEL_IMPERSONATE, NULL, EOAC_NONE, NULL);

    bool ok = false;
    {
        std::wstring wprog = ToWide(progId);
        CLSID clsid;
        hr = CLSIDFromProgID(wprog.c_str(), &clsid);
        if (FAILED(hr)) {
            ok = SetBrowseError(result, "CLSIDFromProgID", hr);
        }

        ComPtr<IUnknown> pUnk;
        ComPtr<IOPCBrowseServerAddressSpace> pBrowse;
        if (ok || result.error.empty()) {
            if (FAILED(hr)) {
                // handled above
            } else {
                hr = CoCreateInstance(clsid, NULL, CLSCTX_LOCAL_SERVER,
                                      IID_IUnknown, (void**)pUnk.put());
                if (FAILED(hr)) {
                    ok = SetBrowseError(result, "CoCreateInstance(OPC server)", hr);
                } else {
                    hr = pUnk->QueryInterface(IID_IOPCBrowseServerAddressSpace,
                                              (void**)pBrowse.put());
                    if (FAILED(hr) || !pBrowse.get()) {
                        ok = SetBrowseError(result,
                            "QueryInterface(IOPCBrowseServerAddressSpace)", hr);
                    } else {
                        ok = true;
                    }
                }
            }
        }

        if (ok) {
            int nsType = 0;
            hr = pBrowse->QueryOrganization(&nsType);
            if (FAILED(hr)) {
                ok = SetBrowseError(result, "IOPCBrowseServerAddressSpace::QueryOrganization", hr);
            } else {
                BrowseCtx ctx;
                ctx.browse = pBrowse.get();
                ctx.result = &result;
                if (nsType == OPC_NS_FLAT) {
                    ok = BrowseFlat(ctx);
                } else {
                    ok = BrowseHierarchical(ctx, 0);
                }
                result.branchCount = ctx.branchCount;
                if (ok && result.tags.empty() && ctx.getItemIdFailures > 0) {
                    char stage[128];
                    sprintf(stage, "GetItemID (%d failure(s))", ctx.getItemIdFailures);
                    ok = SetBrowseError(result, stage, ctx.lastGetItemIdHr);
                }
            }
        }

        if (ok && result.tags.empty()) {
            result.stage = "Browse";
            result.error = "No tags found on OPC server";
            result.hr = 0;
            ok = false;
        }

        if (ok) {
            ResolveTypesViaItemMgt(pUnk.get(), result);
            ResolveTypesViaProperties(pUnk.get(), result);
            for (size_t i = 0; i < result.tags.size(); ++i) {
                if (result.tags[i].vt != VT_EMPTY) result.typeResolved++;
            }
        }
    }

    if (weInitialized) CoUninitialize();
    return ok;
}
