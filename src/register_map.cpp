#include "register_map.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <cstdio>

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static std::string LowerAsciiLocal(const std::string& s) {
    std::string out = s;
    for (size_t i = 0; i < out.size(); ++i) {
        if (out[i] >= 'A' && out[i] <= 'Z') out[i] = (char)(out[i] - 'A' + 'a');
    }
    return out;
}

// Returns canonical "HR", "IR", "Coil" or "Discrete"; empty input maps to
// "HR" (legacy configs/entries without area); unknown values return "".
static std::string CanonicalAreaLocal(const std::string& area) {
    std::string t = trim(area);
    if (t.empty()) return "HR";
    std::string lower = LowerAsciiLocal(t);
    if (lower == "hr" || lower == "holding" || lower == "holding register" ||
        lower == "holding registers") return "HR";
    if (lower == "ir" || lower == "input" || lower == "input register" ||
        lower == "input registers") return "IR";
    if (lower == "coil" || lower == "coils") return "Coil";
    if (lower == "discrete" || lower == "discrete input" ||
        lower == "discrete inputs") return "Discrete";
    return "";
}

static std::string IntTextLocal(int v) {
    char buf[32];
    sprintf(buf, "%d", v);
    return buf;
}

static std::string RangeTextLocal(unsigned int address, unsigned int span) {
    if (span <= 1) return IntTextLocal((int)address);
    return IntTextLocal((int)address) + "-" + IntTextLocal((int)(address + span - 1));
}

static bool ParseDoubleStrictLocal(const std::string& s, double& out) {
    std::string v = trim(s);
    if (v.empty()) return false;
    char* end = NULL;
    out = strtod(v.c_str(), &end);
    if (end == v.c_str() || !end || *end != '\0') return false;
    if (out != out) return false;
    return true;
}

static unsigned int TypeSpanLocal(RegisterType t) {
    if (t == RT_DOUBLE) return 4;
    if (t == RT_32 || t == RT_FLOAT) return 2;
    return 1;
}

static std::string EntryConflictText(const RegisterEntry& e, const std::string& area,
                                     const RegisterEntry& other, int otherRow) {
    unsigned int sp = TypeSpanLocal(e.type);
    unsigned int sp2 = TypeSpanLocal(other.type);
    std::string otherArea = CanonicalAreaLocal(other.area);
    if (otherArea.empty()) otherArea = "HR";
    return area + " address range " + RangeTextLocal(e.address, sp) +
           " (" + RegisterMap::typeToString(e.type) + ", " + IntTextLocal((int)sp) +
           " register(s)) overlaps row " + IntTextLocal(otherRow) + ": " +
           otherArea + " " + RangeTextLocal(other.address, sp2) +
           " (" + RegisterMap::typeToString(other.type) + ", " +
           IntTextLocal((int)sp2) + " register(s)), OPC Item '" +
           other.opc_item + "'";
}

RegisterMap::RegisterMap() {
    regs_.assign(65536, 0);
    InitializeCriticalSection(&cs_);
}

RegisterMap::~RegisterMap() {
    DeleteCriticalSection(&cs_);
}

unsigned int RegisterMap::span(RegisterType t) const {
    if (t == RT_DOUBLE) return 4;
    if (t == RT_32 || t == RT_FLOAT) return 2;
    return 1;
}

RegisterType RegisterMap::parseType(const std::string& s, bool& ok) {
    std::string v = trim(s);
    ok = true;
    if (v == "BOOL") return RT_BOOL;
    if (v == "16-bit") return RT_16;
    if (v == "32-bit") return RT_32;
    if (v == "FLOAT") return RT_FLOAT;
    if (v == "DOUBLE" || v == "64-bit") return RT_DOUBLE;
    ok = false;
    return RT_16;
}

std::string RegisterMap::typeToString(RegisterType t) {
    switch (t) {
        case RT_BOOL: return "BOOL";
        case RT_16: return "16-bit";
        case RT_32: return "32-bit";
        case RT_FLOAT: return "FLOAT";
        case RT_DOUBLE: return "64-bit";
    }
    return "16-bit";
}

double RegisterMap::clampAboveMax(RegisterType t, double max_limit) {
    // value strictly greater than max, clamped to type max
    double v = max_limit + 1.0;
    if (t == RT_BOOL) {
        // bool max is 1; above max => 1 (clamp)
        if (v > 1.0) v = 1.0;
        if (v < 0.0) v = 0.0;
    } else if (t == RT_16) {
        if (v > 65535.0) v = 65535.0;
        if (v < 0.0) v = 0.0;
    } else if (t == RT_32) {
        if (v > 4294967295.0) v = 4294967295.0;
        if (v < 0.0) v = 0.0;
    } else if (t == RT_FLOAT || t == RT_DOUBLE) {
        // keep finite; no hard clamp beyond double range
        if (v != v) v = 0.0; // nan guard
        if (v > 1.7976931348623157e308) v = 1.7976931348623157e308;
        if (v < -1.7976931348623157e308) v = -1.7976931348623157e308;
    }
    // ensure strictly above if possible
    if (v <= max_limit) {
        // bump
        if (t == RT_BOOL) v = (max_limit >= 1.0) ? 1.0 : (max_limit + 1.0);
        else v = max_limit + 1.0;
    }
    return v;
}

bool RegisterMap::validateEntry(const RegisterEntry& e, std::string& err) const {
    std::string area = CanonicalAreaLocal(e.area);
    if (area.empty()) {
        err = "unsupported data area '" + e.area + "' (allowed: HR, IR, Coil, Discrete)";
        return false;
    }
    if (e.type < RT_BOOL || e.type > RT_DOUBLE) {
        err = area + ": invalid register type";
        return false;
    }
    unsigned int sp = span(e.type);
    if (e.address > 65535) {
        err = area + " address " + IntTextLocal((int)e.address) +
              " is out of range 0..65535";
        return false;
    }
    if (e.address + sp > 65536) {
        err = area + " address range " + RangeTextLocal(e.address, sp) +
              " (" + typeToString(e.type) + ", " + IntTextLocal((int)sp) +
              " register(s)) exceeds 65535; maximum start address is " +
              IntTextLocal((int)(65536 - sp));
        return false;
    }
    if (e.fault_mode != "above_max" && e.fault_mode != "fault_value" &&
        e.fault_mode != "zero" && e.fault_mode != "hold_last") {
        err = area + ": invalid fault_mode '" + e.fault_mode +
              "' (allowed: above_max, fault_value, zero, hold_last)";
        return false;
    }
    return true;
}

bool RegisterMap::hasCollision(const RegisterEntry& e,
                               const RegisterEntry*& conflict) const {
    conflict = NULL;
    std::string area = CanonicalAreaLocal(e.area);
    if (area.empty()) area = "HR";
    unsigned int sp = span(e.type);
    for (size_t i = 0; i < entries_.size(); ++i) {
        std::string otherArea = CanonicalAreaLocal(entries_[i].area);
        if (otherArea.empty()) otherArea = "HR";
        // Data areas are independent address spaces: HR 0 and Coil 0 never
        // collide. Only overlap within the same area is a conflict.
        if (area != otherArea) continue;
        unsigned int sp2 = span(entries_[i].type);
        unsigned int a1 = e.address, b1 = e.address + sp;
        unsigned int a2 = entries_[i].address, b2 = entries_[i].address + sp2;
        if (a1 < b2 && a2 < b1) {
            conflict = &entries_[i];
            return true;
        }
    }
    return false;
}

bool RegisterMap::addEntry(const RegisterEntry& e, std::string& err) {
    if (!validateEntry(e, err)) return false;
    EnterCriticalSection(&cs_);
    const RegisterEntry* conflict = NULL;
    if (hasCollision(e, conflict) && conflict != NULL) {
        int otherRow = conflict->row_index;
        if (otherRow <= 0) {
            otherRow = (int)(conflict - &entries_[0]) + 1;
        }
        err = EntryConflictText(e, CanonicalAreaLocal(e.area), *conflict, otherRow);
        LeaveCriticalSection(&cs_);
        return false;
    }
    RegisterEntry stored = e;
    stored.area = CanonicalAreaLocal(e.area);
    if (stored.row_index <= 0) stored.row_index = (int)entries_.size() + 1;
    entries_.push_back(stored);
    LeaveCriticalSection(&cs_);
    return true;
}

void RegisterMap::clear() {
    EnterCriticalSection(&cs_);
    entries_.clear();
    std::fill(regs_.begin(), regs_.end(), (unsigned short)0);
    LeaveCriticalSection(&cs_);
}

void RegisterMap::writeRegisters(unsigned int address, RegisterType type, double value) {
    if (type == RT_BOOL) {
        regs_[address] = (value != 0.0) ? 1 : 0;
    } else if (type == RT_16) {
        if (value < 0) value = 0;
        if (value > 65535) value = 65535;
        regs_[address] = (unsigned short)value;
    } else if (type == RT_32) {
        unsigned int v = (unsigned int)value;
        regs_[address] = (unsigned short)(v & 0xFFFF);
        regs_[address+1] = (unsigned short)((v >> 16) & 0xFFFF);
    } else if (type == RT_FLOAT) {
        float f = (float)value;
        unsigned int bits;
        memcpy(&bits, &f, sizeof(bits));
        regs_[address] = (unsigned short)(bits & 0xFFFF);
        regs_[address+1] = (unsigned short)((bits >> 16) & 0xFFFF);
    } else if (type == RT_DOUBLE) {
        double d = value;
        unsigned int bits[4];
        memcpy(bits, &d, sizeof(bits));
        // low word first: w0 = bits[0] low, w1 = bits[0] high, w2 = bits[1] low, w3 = bits[1] high
        regs_[address]     = (unsigned short)(bits[0] & 0xFFFF);
        regs_[address + 1] = (unsigned short)((bits[0] >> 16) & 0xFFFF);
        regs_[address + 2] = (unsigned short)(bits[1] & 0xFFFF);
        regs_[address + 3] = (unsigned short)((bits[1] >> 16) & 0xFFFF);
    }
}

void RegisterMap::setValue(unsigned int address, double value) {
    // find entry covering address
    EnterCriticalSection(&cs_);
    for (size_t i = 0; i < entries_.size(); ++i) {
        unsigned int sp = span(entries_[i].type);
        if (address >= entries_[i].address && address < entries_[i].address + sp) {
            writeRegisters(entries_[i].address, entries_[i].type, value);
            break;
        }
    }
    LeaveCriticalSection(&cs_);
}

void RegisterMap::setFaultAboveMax(unsigned int address) {
    EnterCriticalSection(&cs_);
    for (size_t i = 0; i < entries_.size(); ++i) {
        unsigned int sp = span(entries_[i].type);
        if (address >= entries_[i].address && address < entries_[i].address + sp) {
            if (entries_[i].fault_mode == "above_max") {
                double v = clampAboveMax(entries_[i].type, entries_[i].max_limit);
                writeRegisters(entries_[i].address, entries_[i].type, v);
            }
            break;
        }
    }
    LeaveCriticalSection(&cs_);
}

bool RegisterMap::isReadonly(unsigned int address) const {
    EnterCriticalSection(&((RegisterMap*)this)->cs_);
    bool r = false;
    for (size_t i = 0; i < entries_.size(); ++i) {
        unsigned int sp = span(entries_[i].type);
        if (address >= entries_[i].address && address < entries_[i].address + sp) {
            r = entries_[i].readonly;
            break;
        }
    }
    LeaveCriticalSection(&((RegisterMap*)this)->cs_);
    return r;
}

unsigned int RegisterMap::registerCount(unsigned int address) const {
    // not critical
    for (size_t i = 0; i < entries_.size(); ++i) {
        unsigned int sp = span(entries_[i].type);
        if (address == entries_[i].address) return sp;
    }
    return 1;
}

void RegisterMap::snapshot(std::vector<unsigned short>& out) const {
    EnterCriticalSection(&((RegisterMap*)this)->cs_);
    out = regs_;
    LeaveCriticalSection(&((RegisterMap*)this)->cs_);
}

bool RegisterMap::importFromCsv(const std::string& path, std::string& err) {
    std::ifstream in(path.c_str());
    if (!in) { err = "cannot open file"; return false; }
    std::string line;
    // skip header
    std::getline(in, line);
    clear();
    int lineno = 1;
    while (std::getline(in, line)) {
        lineno++;
        if (trim(line).empty()) continue;
        // split by ;
        std::vector<std::string> cols;
        std::string cur;
        for (size_t i = 0; i < line.size(); ++i) {
            if (line[i] == ';') { cols.push_back(cur); cur.clear(); }
            else cur += line[i];
        }
        cols.push_back(cur);
        if (cols.size() < 6) {
            std::ostringstream o; o << "line " << lineno << ": too few columns"; err = o.str(); return false;
        }
        // parse
        RegisterEntry e;
        // address
        {
            std::istringstream iss(trim(cols[0]));
            unsigned int a; 
            if (!(iss >> a)) { std::ostringstream o; o<<"line "<<lineno<<": bad address"; err=o.str(); return false; }
            e.address = a;
        }
        bool ok;
        e.type = parseType(cols[1], ok);
        if (!ok) { std::ostringstream o; o<<"line "<<lineno<<": bad type"; err=o.str(); return false; }
        // readonly
        {
            std::string v = trim(cols[2]);
            e.readonly = (v == "1" || v == "true" || v == "TRUE");
        }
        {
            std::istringstream iss(trim(cols[3]));
            if (!(iss >> e.max_limit)) { std::ostringstream o; o<<"line "<<lineno<<": bad max_limit"; err=o.str(); return false; }
        }
        e.fault_mode = trim(cols[4]);
        {
            std::istringstream iss(trim(cols[5]));
            if (!(iss >> e.fault_value)) { /* allow empty */ e.fault_value = 0; }
        }
        if (cols.size() > 6) e.opc_item = trim(cols[6]);
        if (cols.size() > 7) e.description = trim(cols[7]);

        std::string verr;
        if (!addEntry(e, verr)) {
            std::ostringstream o; o<<"line "<<lineno<<": "<<verr; err=o.str(); return false;
        }
    }
    return true;
}

bool RegisterMap::exportToCsv(const std::string& path, std::string& err) const {
    std::ofstream out(path.c_str());
    if (!out) { err = "cannot open file"; return false; }
    out << "address;type;readonly;max_limit;fault_mode;fault_value;opc_item;description\n";
    for (size_t i = 0; i < entries_.size(); ++i) {
        const RegisterEntry& e = entries_[i];
        out << e.address << ";" << typeToString(e.type) << ";" << (e.readonly?1:0) << ";" << e.max_limit << ";" << e.fault_mode << ";" << e.fault_value << ";" << e.opc_item << ";" << e.description << "\n";
    }
    return true;
}

bool BuildRegisterMapFromTags(const std::vector<TagMapping>& rows,
                              RegisterMap& rm, std::string& err) {
    err.clear();
    rm.clear();
    int monitored = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        const TagMapping& t = rows[i];
        if (!t.enabled) continue;
        std::string rowPrefix = "Row " + IntTextLocal((int)i + 1) + ": ";

        bool typeOk = false;
        RegisterType rt = RegisterMap::parseType(t.type, typeOk);
        if (!typeOk) {
            err = rowPrefix + "unsupported type '" + t.type +
                  "' (allowed: BOOL, 16-bit, 32-bit, FLOAT, 64-bit, DOUBLE)";
            return false;
        }

        std::string area = CanonicalAreaLocal(t.area);
        if (area.empty()) {
            err = rowPrefix + "unsupported data area '" + t.area +
                  "' (allowed: HR, IR, Coil, Discrete)";
            return false;
        }

        if (t.address < 0 || t.address > 65535) {
            err = rowPrefix + area + " address " + IntTextLocal(t.address) +
                  " is out of range 0..65535";
            return false;
        }
        unsigned int sp = TypeSpanLocal(rt);
        if ((unsigned long)t.address + sp - 1 > 65535UL) {
            err = rowPrefix + area + " address range " +
                  RangeTextLocal((unsigned int)t.address, sp) + " (" + t.type +
                  ", " + IntTextLocal((int)sp) +
                  " register(s)) exceeds 65535; maximum start address is " +
                  IntTextLocal((int)(65536 - sp));
            return false;
        }

        RegisterEntry e;
        e.type = rt;
        e.area = area;
        e.row_index = (int)i + 1;
        e.address = (unsigned int)t.address;
        e.readonly = t.readonly;
        if (!ParseDoubleStrictLocal(t.max_limit, e.max_limit)) {
            err = rowPrefix + "invalid Max value '" + t.max_limit + "'";
            return false;
        }
        e.fault_mode = t.fault_mode;
        if (!ParseDoubleStrictLocal(t.fault_value, e.fault_value)) {
            err = rowPrefix + "invalid fault value '" + t.fault_value + "'";
            return false;
        }
        e.opc_item = t.opc_item;
        e.description = t.description;

        std::string addErr;
        if (!rm.addEntry(e, addErr)) {
            err = rowPrefix + addErr;
            return false;
        }
        monitored++;
    }
    if (monitored == 0) {
        err = "no enabled tags to monitor";
        return false;
    }
    return true;
}