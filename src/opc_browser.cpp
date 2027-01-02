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

// ---------------------------------------------------------------------------
// Hierarchical tree browsing (lazy branch expansion) and metadata lookup
// ---------------------------------------------------------------------------

static bool CreateBrowseSession(const std::string& progId,
                               ComPtr<IUnknown>& pUnk,
                               ComPtr<IOPCBrowseServerAddressSpace>& pBrowse,
                               std::string& err, unsigned long& hr, std::string& stage) {
    CLSID clsid;
    hr = 0;
    hr = CLSIDFromProgID(ToWide(progId).c_str(), &clsid);
    if (FAILED(hr)) {
        stage = "CLSIDFromProgID";
        err = HrText(stage.c_str(), hr);
        hr = (unsigned long)hr;
        return false;
    }
    hr = CoCreateInstance(clsid, NULL, CLSCTX_LOCAL_SERVER, IID_IUnknown,
                          (void**)pUnk.put());
    if (FAILED(hr)) {
        stage = "CoCreateInstance(OPC server)";
        err = HrText(stage.c_str(), hr);
        return false;
    }
    hr = pUnk->QueryInterface(IID_IOPCBrowseServerAddressSpace,
                              (void**)pBrowse.put());
    if (FAILED(hr) || !pBrowse.get()) {
        stage = "QueryInterface(IOPCBrowseServerAddressSpace)";
        err = HrText(stage.c_str(), hr);
        return false;
    }
    return true;
}

static const char kTreePathSep = '\x1f';

static std::string TreePathJoin(const std::string& parent, const std::string& child) {
    if (parent.empty()) return child;
    return parent + std::string(1, kTreePathSep) + child;
}

// Browse the direct children (branches and leaves) at the current position.
// parentPath is the encoded browse path of the current branch ("" at root).
// Branch nodes store their full encoded path in itemId so they can be
// navigated later; leaf nodes store the real OPC item ID returned by GetItemID.
static bool BrowseChildrenAt(IOPCBrowseServerAddressSpace* browse,
                            std::vector<BrowseTreeNode>& out,
                            size_t maxItems, bool& truncated,
                            std::string& stage, unsigned long& hrOut,
                            const std::string& parentPath) {
    out.clear();
    truncated = false;
    std::vector<std::wstring> branches;
    std::vector<std::wstring> leaves;
    HRESULT hr = S_OK;

    {
        ComPtr<IEnumStringX> pEnum;
        hr = browse->BrowseOPCItemIDs(OPC_BRANCH, L"", VT_EMPTY, 0, pEnum.put());
        if (FAILED(hr)) {
            stage = "BrowseOPCItemIDs(OPC_BRANCH)";
            hrOut = (unsigned long)hr;
            return false;
        }
        HRESULT ehr = S_OK;
        if (!ReadAllStrings(pEnum.get(), branches, maxItems + 1, ehr)) {
            stage = "IEnumString::Next(branches)";
            hrOut = (unsigned long)ehr;
            return false;
        }
        if (branches.size() > maxItems) truncated = true;
    }
    {
        ComPtr<IEnumStringX> pEnum;
        hr = browse->BrowseOPCItemIDs(OPC_LEAF, L"", VT_EMPTY, 0, pEnum.put());
        if (FAILED(hr)) {
            stage = "BrowseOPCItemIDs(OPC_LEAF)";
            hrOut = (unsigned long)hr;
            return false;
        }
        HRESULT ehr = S_OK;
        if (!ReadAllStrings(pEnum.get(), leaves, maxItems + 1, ehr)) {
            stage = "IEnumString::Next(leaves)";
            hrOut = (unsigned long)ehr;
            return false;
        }
        if (leaves.size() > maxItems) truncated = true;
    }

    for (size_t i = 0; i < branches.size(); ++i) {
        BrowseTreeNode n;
        std::string localName = WideToAnsi(branches[i]);
        n.name = localName;
        n.itemId = TreePathJoin(parentPath, localName);
        n.isLeaf = false;
        out.push_back(n);
    }
    for (size_t i = 0; i < leaves.size(); ++i) {
        BrowseTreeNode n;
        std::string localName = WideToAnsi(leaves[i]);
        n.name = localName;
        n.isLeaf = true;
        // In hierarchical mode browsing returns names relative to the
        // current branch; GetItemID resolves the fully qualified OPC item ID
        // needed for AddItems/monitoring.
        LPOLESTR pItemId = NULL;
        HRESULT idHr = browse->GetItemID(const_cast<LPWSTR>(leaves[i].c_str()), &pItemId);
        if (SUCCEEDED(idHr) && pItemId && *pItemId) {
            n.itemId = WideToAnsi(std::wstring(pItemId));
        } else {
            n.itemId = localName;
        }
        if (pItemId) CoTaskMemFree(pItemId);
        out.push_back(n);
    }
    return true;
}

// Flat namespace: OPC_FLAT with OPC_LEAF fallback (same tolerance as the
// legacy flat browse). Every enumerated item is treated as a leaf.
static bool BrowseFlatList(IOPCBrowseServerAddressSpace* browse,
                          std::vector<BrowseTreeNode>& out,
                          size_t maxItems, bool& truncated,
                          std::string& stage, unsigned long& hrOut) {
    out.clear();
    truncated = false;
    std::vector<std::wstring> names;
    HRESULT hr = S_OK;
    ComPtr<IEnumStringX> pEnum;
    hr = browse->BrowseOPCItemIDs(OPC_FLAT, L"", VT_EMPTY, 0, pEnum.put());
    if (FAILED(hr)) {
        hr = browse->BrowseOPCItemIDs(OPC_LEAF, L"", VT_EMPTY, 0, pEnum.put());
        if (FAILED(hr)) {
            stage = "BrowseOPCItemIDs(OPC_FLAT/OPC_LEAF)";
            hrOut = (unsigned long)hr;
            return false;
        }
    }
    HRESULT ehr = S_OK;
    if (!ReadAllStrings(pEnum.get(), names, maxItems + 1, ehr)) {
        stage = "IEnumString::Next(flat)";
        hrOut = (unsigned long)ehr;
        return false;
    }
    if (names.size() > maxItems) truncated = true;
    for (size_t i = 0; i < names.size(); ++i) {
        BrowseTreeNode n;
        n.itemId = WideToAnsi(names[i]);
        n.name = n.itemId;
        n.isLeaf = true;
        out.push_back(n);
    }
    return true;
}

// Resolve canonical datatypes and access rights for nodes using an inactive
// IOPCItemMgt group (items are added and removed immediately, no subscription).
static bool ResolveNodesMetadata(IUnknown* pUnk,
                                std::vector<BrowseTreeNode>& nodes,
                                std::vector<std::string>& notes,
                                const char* stage) {
    if (nodes.empty()) return true;
    ComPtr<IOPCServer> pServer;
    HRESULT hr = pUnk->QueryInterface(IID_IOPCServer, (void**)pServer.put());
    if (FAILED(hr)) {
        notes.push_back(std::string(stage) + ": IOPCServer unavailable: " +
                        HrText("QueryInterface(IOPCServer)", hr));
        return false;
    }

    OPCHANDLE hGroup = 0;
    DWORD revised = 0;
    ComPtr<IOPCItemMgt> pItemMgt;
    hr = pServer->AddGroup(L"opcda-modbus-browse-meta", FALSE, 1000, 0, NULL, NULL,
                           (DWORD)LOCALE_SYSTEM_DEFAULT, &hGroup, &revised,
                           IID_IOPCItemMgt, (LPUNKNOWN*)pItemMgt.put());
    if (FAILED(hr) || !pItemMgt.get()) {
        notes.push_back(std::string(stage) + ": AddGroup for metadata failed: " +
                        HrText("AddGroup", hr));
        if (SUCCEEDED(hr) && hGroup != 0) pServer->RemoveGroup(hGroup, TRUE);
        return false;
    }

    const DWORD BATCH = 100;
    int failedBatches = 0;
    HRESULT firstHr = S_OK;
    for (size_t base = 0; base < nodes.size(); base += BATCH) {
        DWORD n = (DWORD)((nodes.size() - base < BATCH) ? (nodes.size() - base) : BATCH);
        std::vector<std::wstring> wids(n);
        std::vector<OPCITEMDEF> defs(n);
        memset(&defs[0], 0, sizeof(OPCITEMDEF) * n);
        for (DWORD i = 0; i < n; ++i) {
            wids[i] = ToWide(nodes[base + i].itemId);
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
            if (failedBatches == 0) firstHr = hr;
            failedBatches++;
            if (pResults) CoTaskMemFree(pResults);
            if (pErrors) CoTaskMemFree(pErrors);
            continue;
        }
        for (DWORD i = 0; i < n; ++i) {
            if (SUCCEEDED(pErrors[i])) {
                if (pResults[i].vtCanonicalDataType != VT_EMPTY)
                    nodes[base + i].vt = (unsigned short)pResults[i].vtCanonicalDataType;
                nodes[base + i].accessRights = pResults[i].dwAccessRights;
            }
            if (pResults[i].pBlob) CoTaskMemFree(pResults[i].pBlob);
        }
        CoTaskMemFree(pResults);
        CoTaskMemFree(pErrors);
    }

    if (failedBatches > 0) {
        char buf[224];
        sprintf(buf, "%s: IOPCItemMgt::AddItems failed for %d batch(es), HRESULT=0x%08lX",
                stage, failedBatches, (unsigned long)firstHr);
        notes.push_back(buf);
    }
    pItemMgt.reset();
    pServer->RemoveGroup(hGroup, TRUE);
    return failedBatches == 0;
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
        // Per OPC DA IDL szString is [in, string]; pass L"" instead of NULL.
        // Some servers (for example Matrikon.OPC.Simulation.1) return
        // RPC_S_NULL_REF_POINTER (0x800706F4) for a NULL pointer here.
        // Moving up is best-effort: log a warning and keep traversing.
        hr = ctx.browse->ChangeBrowsePosition(OPC_BROWSE_UP, L"");
        if (FAILED(hr)) {
            char buf[224];
            sprintf(buf, "WARNING: ChangeBrowsePosition(OPC_BROWSE_UP, L\"\") failed (HRESULT=0x%08lX); continuing hierarchical browse",
                    (unsigned long)hr);
            AddNote(*ctx.result, buf);
        }
    }
    return true;
}

static bool BrowseServerAddressSpace(BrowseCtx& ctx, int nsType) {
    OpcBrowseResult& result = *ctx.result;

    if (nsType == OPC_NS_FLAT) {
        // Flat namespace: never call ChangeBrowsePosition, browse directly.
        return BrowseFlat(ctx);
    }

    // Hierarchical namespace: first try to move to the root. The OPC DA IDL
    // declares szString as [in, string]; L"" is a valid empty string while
    // NULL causes RPC_S_NULL_REF_POINTER (0x800706F4) on some servers.
    // This is best-effort: log a warning on failure and continue.
    HRESULT upHr = ctx.browse->ChangeBrowsePosition(OPC_BROWSE_UP, L"");
    if (FAILED(upHr)) {
        char buf[224];
        sprintf(buf, "WARNING: initial ChangeBrowsePosition(OPC_BROWSE_UP, L\"\") failed (HRESULT=0x%08lX); continuing hierarchical browse",
                (unsigned long)upHr);
        AddNote(result, buf);
    }

    bool hOk = BrowseHierarchical(ctx, 0);
    if (hOk && !result.tags.empty()) return true;

    // Hierarchical browse returned no tags or an error: fall back to flat.
    std::string hReason;
    if (hOk) {
        hReason = "0 tags";
    } else {
        char buf[256];
        sprintf(buf, "stage=%s, HRESULT=0x%08lX",
                result.stage.empty() ? "unknown" : result.stage.c_str(),
                (unsigned long)result.hr);
        hReason = buf;
    }
    AddNote(result, "WARNING: hierarchical browse returned " + hReason +
                    "; falling back to BrowseOPCItemIDs(OPC_FLAT, L\"\")");

    result.tags.clear();
    result.error.clear();
    result.stage.clear();
    result.hr = 0;
    result.truncated = false;
    ctx.seen.clear();
    ctx.getItemIdFailures = 0;
    ctx.lastGetItemIdHr = S_OK;
    return BrowseFlat(ctx);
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
                ok = BrowseServerAddressSpace(ctx, nsType);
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

// ---------------------------------------------------------------------------
// Public hierarchical tree API (used by the GUI Browse/Add tag dialogs)
// ---------------------------------------------------------------------------

bool BrowseOpcTree(const std::string& progId, OpcTreeBrowseResult& result) {
    result = OpcTreeBrowseResult();
    result.progId = progId;
    if (progId.empty()) {
        result.stage = "Input";
        result.error = "OPC ProgID is empty";
        return false;
    }

    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    bool weInitialized = (hr == S_OK || hr == S_FALSE);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        result.stage = "CoInitializeEx";
        result.hr = (unsigned long)hr;
        result.error = HrText("CoInitializeEx", hr);
        return false;
    }
    if (hr == RPC_E_CHANGED_MODE) {
        result.stage = "CoInitializeEx(COINIT_APARTMENTTHREADED)";
        result.hr = (unsigned long)hr;
        result.error = HrText(result.stage.c_str(), hr);
        if (weInitialized) CoUninitialize();
        return false;
    }
    CoInitializeSecurity(NULL, -1, NULL, NULL, RPC_C_AUTHN_LEVEL_CONNECT,
                         RPC_C_IMP_LEVEL_IMPERSONATE, NULL, EOAC_NONE, NULL);

    bool ok = false;
    {
        ComPtr<IUnknown> pUnk;
        ComPtr<IOPCBrowseServerAddressSpace> pBrowse;
        std::string err;
        unsigned long hr2 = 0;
        std::string stage;
        if (!CreateBrowseSession(progId, pUnk, pBrowse, err, hr2, stage)) {
            result.stage = stage;
            result.hr = hr2;
            result.error = err;
        } else {
            int nsType = 0;
            hr = pBrowse->QueryOrganization(&nsType);
            if (FAILED(hr)) {
                result.stage = "IOPCBrowseServerAddressSpace::QueryOrganization";
                result.hr = (unsigned long)hr;
                result.error = HrText(result.stage.c_str(), hr);
            } else if (nsType == OPC_NS_FLAT) {
                result.flat = true;
                result.hierarchical = false;
                std::vector<BrowseTreeNode> flat;
                std::string stage2;
                unsigned long hr3 = 0;
                bool trunc = false;
                if (BrowseFlatList(pBrowse.get(), flat, 10000, trunc, stage2, hr3)) {
                    result.flatTags = flat;
                    result.truncated = trunc;
                    std::vector<std::string> notes;
                    ResolveNodesMetadata(pUnk.get(), result.flatTags, notes, "flat tags");
                    for (size_t i = 0; i < notes.size(); ++i) result.notes.push_back(notes[i]);
                    ok = !result.flatTags.empty();
                    if (!ok) {
                        result.stage = "Browse";
                        result.hr = 0;
                        result.error = "No tags found on OPC server";
                    }
                } else {
                    result.stage = stage2;
                    result.hr = hr3;
                    result.error = HrText(stage2.c_str(), hr3);
                }
            } else {
                HRESULT upHr = pBrowse->ChangeBrowsePosition(OPC_BROWSE_UP, L"");
                bool upOk = SUCCEEDED(upHr);
                std::vector<BrowseTreeNode> roots;
                std::string stage2;
                unsigned long hr3 = 0;
                bool trunc = false;
                if (!BrowseChildrenAt(pBrowse.get(), roots, 10000, trunc, stage2, hr3, "")) {
                    result.stage = stage2;
                    result.hr = hr3;
                    result.error = HrText(stage2.c_str(), hr3);
                } else {
                    result.roots = roots;
                    result.truncated = trunc;

                    // Full flat leaf list for the "Flat list" toggle.
                    std::vector<BrowseTreeNode> flat;
                    std::string stage3;
                    unsigned long hr4 = 0;
                    bool trunc2 = false;
                    pBrowse->ChangeBrowsePosition(OPC_BROWSE_UP, L"");
                    if (BrowseFlatList(pBrowse.get(), flat, 10000, trunc2, stage3, hr4)) {
                        result.flatTags = flat;
                        result.truncated = result.truncated || trunc2;
                    } else {
                        result.notes.push_back(std::string("INFO: flat list unavailable: ") +
                                               HrText(stage3.c_str(), hr4));
                    }

                    std::vector<std::string> notes;
                    ResolveNodesMetadata(pUnk.get(), result.roots, notes, "root nodes");
                    for (size_t i = 0; i < notes.size(); ++i) result.notes.push_back(notes[i]);
                    notes.clear();
                    ResolveNodesMetadata(pUnk.get(), result.flatTags, notes, "flat tags");
                    for (size_t i = 0; i < notes.size(); ++i) result.notes.push_back(notes[i]);

                    // The initial UP call is best-effort: some servers return
                    // 0x80004005 for it. If traversal succeeded, this is an
                    // INFO, not a WARNING.
                    if (!upOk) {
                        char buf[256];
                        sprintf(buf, "INFO: initial ChangeBrowsePosition(OPC_BROWSE_UP, L\"\") failed (HRESULT=0x%08lX); hierarchical traversal succeeded",
                                (unsigned long)upHr);
                        result.notes.push_back(buf);
                    }
                    ok = !result.roots.empty();
                    if (!ok) {
                        result.stage = "Browse";
                        result.hr = 0;
                        result.error = "No tags found on OPC server";
                    }
                }
            }

            int resolved = 0;
            for (size_t i = 0; i < result.roots.size(); ++i)
                if (result.roots[i].vt != VT_EMPTY) resolved++;
            for (size_t i = 0; i < result.flatTags.size(); ++i)
                if (result.flatTags[i].vt != VT_EMPTY) resolved++;
            result.typeResolved = resolved;
            result.branchCount = result.flat ? (int)result.flatTags.size()
                                            : (int)result.roots.size();
        }
    }

    if (weInitialized) CoUninitialize();
    if (!ok && result.error.empty()) {
        result.stage = "Browse";
        result.hr = 0;
        result.error = "Browse failed";
    }
    return ok;
}

bool BrowseOpcBranch(const std::string& progId, const std::string& branchItemId,
                     std::vector<BrowseTreeNode>& children, std::string& err,
                     unsigned long& hr) {
    children.clear();
    err.clear();
    hr = S_OK;
    if (progId.empty() || branchItemId.empty()) {
        err = "ProgID/branch item is empty";
        hr = E_INVALIDARG;
        return false;
    }

    HRESULT hrInit = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    bool weInitialized = (hrInit == S_OK || hrInit == S_FALSE);
    if (FAILED(hrInit) && hrInit != RPC_E_CHANGED_MODE) {
        err = HrText("CoInitializeEx", hrInit);
        hr = (unsigned long)hrInit;
        return false;
    }
    if (hrInit == RPC_E_CHANGED_MODE) {
        err = HrText("CoInitializeEx(COINIT_APARTMENTTHREADED)", hrInit);
        hr = (unsigned long)hrInit;
        if (weInitialized) CoUninitialize();
        return false;
    }
    CoInitializeSecurity(NULL, -1, NULL, NULL, RPC_C_AUTHN_LEVEL_CONNECT,
                         RPC_C_IMP_LEVEL_IMPERSONATE, NULL, EOAC_NONE, NULL);

    bool ok = false;
    {
        ComPtr<IUnknown> pUnk;
        ComPtr<IOPCBrowseServerAddressSpace> pBrowse;
        std::string sessErr;
        unsigned long sessHr = 0;
        std::string stage;
        if (!CreateBrowseSession(progId, pUnk, pBrowse, sessErr, sessHr, stage)) {
            err = sessErr;
            hr = sessHr;
        } else {
            // branchItemId is the encoded browse path (components separated
            // by kTreePathSep, single root branch has no separator). Reset to
            // root best-effort, then move down one component at a time.
            HRESULT move = pBrowse->ChangeBrowsePosition(OPC_BROWSE_UP, L"");
            (void)move;
            std::vector<std::string> segments;
            {
                size_t pos = 0;
                while (pos <= branchItemId.size()) {
                    size_t sep = branchItemId.find(kTreePathSep, pos);
                    std::string seg = (sep == std::string::npos)
                        ? branchItemId.substr(pos)
                        : branchItemId.substr(pos, sep - pos);
                    if (!seg.empty()) segments.push_back(seg);
                    if (sep == std::string::npos) break;
                    pos = sep + 1;
                }
            }
            HRESULT firstFail = S_OK;
            bool navOk = !segments.empty();
            for (size_t si = 0; si < segments.size(); ++si) {
                std::wstring wseg = ToWide(segments[si]);
                HRESULT down = pBrowse->ChangeBrowsePosition(OPC_BROWSE_DOWN, wseg.c_str());
                if (FAILED(down)) {
                    // Fallback for servers that only support OPC_BROWSE_TO
                    // from the root.
                    HRESULT to = pBrowse->ChangeBrowsePosition(OPC_BROWSE_TO, wseg.c_str());
                    if (FAILED(to)) {
                        firstFail = down;
                        navOk = false;
                        break;
                    }
                }
            }
            if (!navOk) {
                err = HrText("ChangeBrowsePosition(branch)", firstFail);
                hr = (unsigned long)firstFail;
            } else {
                std::vector<BrowseTreeNode> tmp;
                std::string stage2;
                unsigned long hr2 = 0;
                bool trunc = false;
                if (BrowseChildrenAt(pBrowse.get(), tmp, 10000, trunc, stage2, hr2,
                                     branchItemId)) {
                    children.swap(tmp);
                    std::vector<std::string> notes;
                    ResolveNodesMetadata(pUnk.get(), children, notes, "branch children");
                    ok = true;
                } else {
                    err = HrText(stage2.c_str(), hr2);
                    hr = hr2;
                }
            }
        }
    }
    if (weInitialized) CoUninitialize();
    return ok;
}
