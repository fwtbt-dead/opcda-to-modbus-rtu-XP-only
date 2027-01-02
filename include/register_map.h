#ifndef REGISTER_MAP_H
#define REGISTER_MAP_H

#include <string>
#include <vector>
#include <windows.h>
#include "config.h"

enum RegisterType {
    RT_BOOL = 0,
    RT_16 = 1,
    RT_32 = 2,
    RT_FLOAT = 3,
    RT_DOUBLE = 4
};

struct RegisterEntry {
    unsigned int address;
    RegisterType type;
    std::string area;       // HR (default), IR, Coil, Discrete
    bool readonly;
    double max_limit;
    std::string fault_mode;
    double fault_value;
    std::string opc_item;
    std::string description;
    int row_index;          // 1-based source row for diagnostics (0 = unknown)

    RegisterEntry()
        : address(0), type(RT_16), area("HR"), readonly(false),
          max_limit(0.0), fault_mode("hold_last"), fault_value(0.0),
          row_index(0) {}
};

class RegisterMap {
public:
    RegisterMap();
    ~RegisterMap();

    bool addEntry(const RegisterEntry& e, std::string& err);
    void clear();

    bool importFromCsv(const std::string& path, std::string& err);
    bool exportToCsv(const std::string& path, std::string& err) const;

    // Value operations (thread-safe)
    void setValue(unsigned int address, double value);
    void setFaultAboveMax(unsigned int address);
    bool isReadonly(unsigned int address) const;
    unsigned int registerCount(unsigned int address) const; // 1..4

    // Atomic snapshot of whole register space
    void snapshot(std::vector<unsigned short>& out) const;

    const std::vector<RegisterEntry>& entries() const { return entries_; }
    std::vector<RegisterEntry>& entries() { return entries_; }

    static RegisterType parseType(const std::string& s, bool& ok);
    static std::string typeToString(RegisterType t);
    static double clampAboveMax(RegisterType t, double max_limit);

private:
    bool validateEntry(const RegisterEntry& e, std::string& err) const;
    bool hasCollision(const RegisterEntry& e, const RegisterEntry*& conflict) const;
    void writeRegisters(unsigned int address, RegisterType type, double value);
    unsigned int span(RegisterType t) const;

    std::vector<RegisterEntry> entries_;
    std::vector<unsigned short> regs_;
    CRITICAL_SECTION cs_;
};

// Build a monitoring RegisterMap from GUI/config tag rows. Validation is
// strict per data area (HR/IR/Coil/Discrete): types, address bounds, spans
// (1/2/4) and collisions are checked exactly like BuildTagRangeReport().
// Diagnostics name the row, area, range and conflicting row/OPC item.
bool BuildRegisterMapFromTags(const std::vector<TagMapping>& rows,
                              RegisterMap& rm,
                              std::string& err);

#endif // REGISTER_MAP_H