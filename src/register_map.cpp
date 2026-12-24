#include "register_map.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstring>

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

RegisterMap::RegisterMap() {
    regs_.assign(65536, 0);
    InitializeCriticalSection(&cs_);
}

RegisterMap::~RegisterMap() {
    DeleteCriticalSection(&cs_);
}

unsigned int RegisterMap::span(RegisterType t) const {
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
    ok = false;
    return RT_16;
}

std::string RegisterMap::typeToString(RegisterType t) {
    switch (t) {
        case RT_BOOL: return "BOOL";
        case RT_16: return "16-bit";
        case RT_32: return "32-bit";
        case RT_FLOAT: return "FLOAT";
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
    } else if (t == RT_FLOAT) {
        // keep finite; no hard clamp beyond float range
        if (v != v) v = 0.0; // nan guard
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
    if (e.address > 65535) { err = "address out of range"; return false; }
    unsigned int sp = span(e.type);
    if (e.address + sp > 65536) { err = "address span out of range"; return false; }
    if (e.fault_mode != "above_max" && e.fault_mode != "hold_last") {
        err = "invalid fault_mode"; return false;
    }
    return true;
}

bool RegisterMap::hasCollision(const RegisterEntry& e) const {
    unsigned int sp = span(e.type);
    for (size_t i = 0; i < entries_.size(); ++i) {
        unsigned int sp2 = span(entries_[i].type);
        unsigned int a1 = e.address, b1 = e.address + sp;
        unsigned int a2 = entries_[i].address, b2 = entries_[i].address + sp2;
        if (a1 < b2 && a2 < b1) return true;
    }
    return false;
}

bool RegisterMap::addEntry(const RegisterEntry& e, std::string& err) {
    if (!validateEntry(e, err)) return false;
    if (hasCollision(e)) { err = "address collision"; return false; }
    EnterCriticalSection(&cs_);
    entries_.push_back(e);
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
        if (cols.size() < 6) { err = "line " + std::to_string? no; // avoid C++11? use ostringstream
            std::ostringstream o; o << "line " << lineno << ": too few columns"; err = o.str(); return false; }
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