#include "tag_automap.h"
#include "tag_validate.h"
#include <windows.h>
#include <stdio.h>

int MappingTypeSpan(const std::string& type) {
    if (type == "32-bit" || type == "FLOAT") return 2;
    if (type == "64-bit" || type == "DOUBLE") return 4;
    return 1;
}

std::string VartypeName(unsigned short vt) {
    if (vt & 0x2000) {
        char buf[48];
        sprintf(buf, "VT_ARRAY|0x%04X", (unsigned)(vt & 0x0FFF));
        return buf;
    }
    switch (vt) {
        case VT_EMPTY: return "VT_EMPTY";
        case VT_NULL: return "VT_NULL";
        case VT_I2: return "VT_I2";
        case VT_I4: return "VT_I4";
        case VT_R4: return "VT_R4";
        case VT_R8: return "VT_R8";
        case VT_CY: return "VT_CY";
        case VT_DATE: return "VT_DATE";
        case VT_BSTR: return "VT_BSTR";
        case VT_BOOL: return "VT_BOOL";
        case VT_I1: return "VT_I1";
        case VT_UI1: return "VT_UI1";
        case VT_UI2: return "VT_UI2";
        case VT_UI4: return "VT_UI4";
        case VT_I8: return "VT_I8";
        case VT_UI8: return "VT_UI8";
        case VT_INT: return "VT_INT";
        case VT_UINT: return "VT_UINT";
        default: {
            char buf[32];
            sprintf(buf, "VT_0x%04X", (unsigned)vt);
            return buf;
        }
    }
}

bool VartypeToMapping(unsigned short vt, std::string& type, int& span,
                      std::string& reason) {
    type.clear();
    span = 0;
    reason.clear();

    if (vt & 0x2000) {
        reason = "array datatypes are not supported";
        return false;
    }
    switch (vt) {
        case VT_BOOL:
            type = "BOOL";
            span = 1;
            return true;
        case VT_I2:
        case VT_UI2:
        case VT_I1:
        case VT_UI1:
            type = "16-bit";
            span = 1;
            return true;
        case VT_I4:
        case VT_UI4:
        case VT_INT:
        case VT_UINT:
            type = "32-bit";
            span = 2;
            return true;
        case VT_R4:
            type = "FLOAT";
            span = 2;
            return true;
        case VT_R8:
            type = "64-bit";
            span = 4;
            return true;
        case VT_EMPTY:
            reason = "OPC datatype is unknown (VT_EMPTY)";
            return false;
        case VT_BSTR:
            reason = "string tags cannot be mapped to Modbus registers";
            return false;
        case VT_I8:
        case VT_UI8:
        case VT_CY:
        case VT_DATE:
            reason = "64-bit/date types cannot be represented by the project register types";
            return false;
        default: {
            char buf[96];
            sprintf(buf, "unsupported OPC datatype 0x%04X", (unsigned)vt);
            reason = buf;
            return false;
        }
    }
}

static int FindFreeRangeIn(const unsigned char* occupied,
                           int start, int span) {
    if (start < 0) start = 0;
    int limit = 65536 - span;
    if (limit < 0) return -1;
    int a = start;
    while (a <= limit) {
        bool ok = true;
        for (int j = 0; j < span; ++j) {
            if (occupied[a + j]) {
                a += j;
                ok = false;
                break;
            }
        }
        if (ok) return a;
        ++a;
    }
    return -1;
}

static int AreaIndex(const std::string& area) {
    std::string a = NormalizeTagArea(area);
    if (a == "IR") return 1;
    if (a == "Coil") return 2;
    if (a == "Discrete") return 3;
    return 0; // HR
}

static bool SameItemId(const std::string& a, const std::string& b) {
    return a == b;
}

static std::string TagLabel(const AutoMapTag& t) {
    if (!t.name.empty()) return t.name;
    return t.itemId;
}

bool BuildAutoMapArea(const std::vector<TagMapping>& existing,
                  const std::vector<AutoMapTag>& selected,
                  const char* boolArea,
                  AutoMapResult& out,
                  std::string& err) {
    err.clear();
    out = AutoMapResult();
    std::string boolAreaNorm = NormalizeTagArea(boolArea ? boolArea : "HR");
    if (boolAreaNorm.empty()) boolAreaNorm = "HR";

    unsigned char occ[4][65536];
    int cur[4];
    for (int a = 0; a < 4; ++a) {
        for (int j = 0; j < 65536; ++j) occ[a][j] = 0;
        cur[a] = 0;
    }
    for (size_t i = 0; i < existing.size(); ++i) {
        int span = MappingTypeSpan(existing[i].type);
        int addr = existing[i].address;
        if (addr < 0) continue;
        int ai = AreaIndex(existing[i].area);
        for (int j = 0; j < span; ++j) {
            if (addr + j < 65536) occ[ai][addr + j] = 1;
        }
    }

    bool needsWordOrderNote = false;
    bool needsWordOrderNote4 = false;

    for (size_t i = 0; i < selected.size(); ++i) {
        const AutoMapTag& tag = selected[i];
        if (tag.itemId.empty()) {
            out.skipped++;
            out.warnings.push_back("Tag with empty OPC Item ID skipped");
            continue;
        }

        bool duplicate = false;
        for (size_t k = 0; k < existing.size(); ++k) {
            if (SameItemId(existing[k].opc_item, tag.itemId)) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            for (size_t k = 0; k < out.additions.size(); ++k) {
                if (SameItemId(out.additions[k].opc_item, tag.itemId)) {
                    duplicate = true;
                    break;
                }
            }
        }
        if (duplicate) {
            out.skipped++;
            out.warnings.push_back("Tag '" + TagLabel(tag) + "' is already mapped; skipped");
            continue;
        }

        std::string mapType;
        int span = 0;
        std::string reason;
        if (!VartypeToMapping(tag.vt, mapType, span, reason)) {
            out.skipped++;
            out.warnings.push_back("Tag '" + TagLabel(tag) + "' (" +
                                   VartypeName(tag.vt) + ") skipped: " + reason);
            continue;
        }

        // BOOL tags follow the selected preview area; other types go to HR.
        std::string targetArea = (mapType == "BOOL") ? boolAreaNorm : "HR";
        int ai = AreaIndex(targetArea);
        int addr = FindFreeRangeIn(occ[ai], cur[ai], span);
        if (addr < 0) addr = FindFreeRangeIn(occ[ai], 0, span);
        if (addr < 0) {
            out.skipped++;
            char buf[128];
            sprintf(buf, "Tag '%s' skipped: no free register range for %d register(s) in area %s",
                    TagLabel(tag).c_str(), span, targetArea.c_str());
            out.warnings.push_back(buf);
            continue;
        }

        for (int j = 0; j < span; ++j) occ[ai][addr + j] = 1;
        cur[ai] = addr + span;
        if (cur[ai] >= 65536) cur[ai] = 0;

        TagMapping m;
        m.address = addr;
        m.type = mapType;
        m.area = (mapType == "BOOL") ? boolAreaNorm : "HR";
        m.readonly = false;
        if (mapType == "BOOL") {
            m.max_limit = "1";
        } else if (mapType == "16-bit") {
            m.max_limit = "65535";
        } else if (mapType == "32-bit") {
            m.max_limit = "4294967295";
        } else if (mapType == "64-bit") {
            m.max_limit = "1.7976931348623157e+308";
        } else {
            m.max_limit = "3.402823e+38";
        }
        m.fault_mode = "hold_last";
        m.fault_value = "0";
        m.opc_item = tag.itemId;
        m.description = tag.name.empty() ? tag.itemId : tag.name;
        m.enabled = true;
        out.additions.push_back(m);

        if (span == 2) needsWordOrderNote = true;
        if (span == 4) needsWordOrderNote4 = true;
    }

    if (needsWordOrderNote) {
        out.notes.push_back(
            "32-bit/FLOAT: low 16-bit word at base address, high 16-bit word at base+1 (low word first)");
    }
    if (needsWordOrderNote4) {
        out.notes.push_back(
            "64-bit/DOUBLE: words w0..w3 low word first (w0=base low, w1=base+1, w2=base+2, w3=base+3)");
    }
    return true;
}

// BOOL tags go to HR (default behaviour, kept for backward compatibility/tests).
bool BuildAutoMap(const std::vector<TagMapping>& existing,
                  const std::vector<AutoMapTag>& selected,
                  AutoMapResult& out,
                  std::string& err) {
    return BuildAutoMapArea(existing, selected, "HR", out, err);
}
