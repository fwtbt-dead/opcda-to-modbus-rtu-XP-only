#include "tag_validate.h"
#include <stdio.h>

static std::string Trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool IsKnownMappingType(const std::string& type, int& span) {
    std::string t = Trim(type);
    if (t == "BOOL" || t == "16-bit") {
        span = 1;
        return true;
    }
    if (t == "32-bit" || t == "FLOAT") {
        span = 2;
        return true;
    }
    if (t == "64-bit" || t == "DOUBLE") {
        span = 4;
        return true;
    }
    span = 0;
    return false;
}

static std::string LowerAscii(const std::string& s) {
    std::string out = s;
    for (size_t i = 0; i < out.size(); ++i) {
        if (out[i] >= 'A' && out[i] <= 'Z') out[i] = (char)(out[i] - 'A' + 'a');
    }
    return out;
}

const char* DefaultTagArea() {
    return "HR";
}

std::string NormalizeTagArea(const std::string& area) {
    std::string t = Trim(area);
    if (t.empty()) return "HR";
    std::string lower = LowerAscii(t);
    if (lower == "hr" || lower == "holding" || lower == "holding register" ||
        lower == "holding registers") return "HR";
    if (lower == "ir" || lower == "input" || lower == "input register" ||
        lower == "input registers") return "IR";
    if (lower == "coil" || lower == "coils") return "Coil";
    if (lower == "discrete" || lower == "discrete input" ||
        lower == "discrete inputs") return "Discrete";
    return "";
}

std::string EffectiveTagArea(const std::string& area) {
    std::string norm = NormalizeTagArea(area);
    return norm.empty() ? std::string("HR") : norm;
}

static std::string RangeText(int address, int span) {
    char buf[48];
    if (span <= 1) sprintf(buf, "%d", address);
    else sprintf(buf, "%d-%d", address, address + span - 1);
    return buf;
}

bool ValidateTagMappingEdit(const std::vector<TagMapping>& rows,
                            int editedIndex,
                            const TagMapping& candidate,
                            std::string& err) {
    err.clear();
    int span = 0;
    if (!IsKnownMappingType(candidate.type, span)) {
        err = "Unsupported tag type '" + candidate.type +
              "' (allowed: BOOL, 16-bit, 32-bit, FLOAT, 64-bit, DOUBLE)";
        return false;
    }
    if (candidate.address < 0 || candidate.address > 65535) {
        char buf[160];
        sprintf(buf, "Address %d is out of range 0..65535", candidate.address);
        err = buf;
        return false;
    }
    if (candidate.address + span - 1 > 65535) {
        char buf[224];
        sprintf(buf, "Address %d with type %s needs %d register(s) (range %s) and exceeds 65535; maximum start address is %d",
                candidate.address, candidate.type.c_str(), span,
                RangeText(candidate.address, span).c_str(), 65536 - span);
        err = buf;
        return false;
    }
    if (candidate.fault_mode != "above_max" && candidate.fault_mode != "fault_value" &&
        candidate.fault_mode != "zero" && candidate.fault_mode != "hold_last") {
        err = "Invalid fault mode '" + candidate.fault_mode +
              "' (allowed: above_max, fault_value, zero, hold_last)";
        return false;
    }
    if (NormalizeTagArea(candidate.area).empty()) {
        err = "Unsupported data area '" + candidate.area +
              "' (allowed: HR, IR, Coil, Discrete)";
        return false;
    }

    int candEnd = candidate.address + span - 1;
    std::string candArea = NormalizeTagArea(candidate.area);
    for (size_t i = 0; i < rows.size(); ++i) {
        if ((int)i == editedIndex) continue;
        int otherSpan = 0;
        if (!IsKnownMappingType(rows[i].type, otherSpan)) {
            char buf[192];
            sprintf(buf, "Row %d has unsupported type '%s'; cannot verify address range",
                    (int)i + 1, rows[i].type.c_str());
            err = buf;
            return false;
        }
        if (rows[i].address < 0 || rows[i].address > 65535) continue;
        // Different data areas are independent address spaces (Holding 0 vs
        // Coil 0 do not collide). Only overlap within the same area is a conflict.
        if (candArea != NormalizeTagArea(rows[i].area)) continue;
        int otherStart = rows[i].address;
        int otherEnd = rows[i].address + otherSpan - 1;
        if (candidate.address <= otherEnd && otherStart <= candEnd) {
            char buf[320];
            sprintf(buf, "Address range %s (%s, %d register(s)) overlaps row %d: %s (%s, %d register(s)), OPC Item '%s'",
                    RangeText(candidate.address, span).c_str(),
                    candidate.type.c_str(), span,
                    (int)i + 1,
                    RangeText(otherStart, otherSpan).c_str(),
                    rows[i].type.c_str(), otherSpan,
                    rows[i].opc_item.c_str());
            err = buf;
            return false;
        }
    }
    return true;
}

bool ValidateTagMappings(const std::vector<TagMapping>& rows, std::string& err) {
    err.clear();
    for (size_t i = 0; i < rows.size(); ++i) {
        std::string one;
        if (!ValidateTagMappingEdit(rows, (int)i, rows[i], one)) {
            char prefix[64];
            sprintf(prefix, "Row %d: ", (int)i + 1);
            err = std::string(prefix) + one;
            return false;
        }
    }
    return true;
}

namespace {

std::string IntText(int v) {
    char buf[32];
    sprintf(buf, "%d", v);
    return buf;
}

std::string RangeTextFor(int address, int span) {
    if (span <= 1) return IntText(address);
    return IntText(address) + "-" + IntText(address + span - 1);
}

void AppendOverlap(TagRangeIssue& iss, int otherIndex, const TagRangeIssue& other) {
    std::string add = "Overlap with row " + IntText(otherIndex + 1) +
                      " (" + other.area + " " +
                      RangeTextFor(other.address, other.span) + ")";
    if (iss.status == "OK") iss.status = add;
    else iss.status += "; " + add;
    iss.error = true;
}

} // namespace

struct ValidRange {
    int index;
    std::string area;
    int start;
    int end;
};

bool BuildTagRangeReport(const std::vector<TagMapping>& rows,
                        std::vector<TagRangeIssue>& issues) {
    issues.clear();
    issues.reserve(rows.size());

    std::vector<ValidRange> valid;

    for (size_t i = 0; i < rows.size(); ++i) {
        TagRangeIssue iss;
        iss.index = (int)i;
        iss.address = rows[i].address;
        iss.area = EffectiveTagArea(rows[i].area);

        int span = 0;
        if (!IsKnownMappingType(rows[i].type, span)) {
            iss.span = 0;
            iss.end = rows[i].address;
            iss.status = "Invalid type '" + rows[i].type + "'";
            iss.error = true;
            issues.push_back(iss);
            continue;
        }
        iss.span = span;
        if (rows[i].address < 0) {
            iss.end = rows[i].address + span - 1;
            iss.status = "Address is negative";
            iss.error = true;
            issues.push_back(iss);
            continue;
        }
        if (rows[i].address + span - 1 > 65535) {
            iss.end = rows[i].address + span - 1;
            iss.status = "Range " + RangeTextFor(rows[i].address, span) +
                         " exceeds 65535 (max start " + IntText(65536 - span) + ")";
            iss.error = true;
            issues.push_back(iss);
            continue;
        }
        iss.end = rows[i].address + span - 1;
        iss.status = "OK";
        issues.push_back(iss);

        ValidRange v;
        v.index = (int)i;
        v.area = iss.area;
        v.start = rows[i].address;
        v.end = iss.end;
        valid.push_back(v);
    }

    for (size_t i = 0; i < valid.size(); ++i) {
        for (size_t j = i + 1; j < valid.size(); ++j) {
            if (valid[i].area != valid[j].area) continue; // areas are independent
            if (valid[i].start <= valid[j].end && valid[j].start <= valid[i].end) {
                AppendOverlap(issues[valid[i].index], valid[j].index, issues[valid[j].index]);
                AppendOverlap(issues[valid[j].index], valid[i].index, issues[valid[i].index]);
            }
        }
    }
    return true;
}
