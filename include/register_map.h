#ifndef REGISTER_MAP_H
#define REGISTER_MAP_H

#include <string>
#include <vector>
#include <windows.h>

enum RegisterType {
    RT_BOOL = 0,
    RT_16 = 1,
    RT_32 = 2,
    RT_FLOAT = 3
};

struct RegisterEntry {
    unsigned int address;
    RegisterType type;
    bool readonly;
    double max_limit;
    std::string fault_mode;
    double fault_value;
    std::string opc_item;
    std::string description;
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
    unsigned int registerCount(unsigned int address) const; // 1 or 2

    // Atomic snapshot of whole register space
    void snapshot(std::vector<unsigned short>& out) const;

    const std::vector<RegisterEntry>& entries() const { return entries_; }
    std::vector<RegisterEntry>& entries() { return entries_; }

    static RegisterType parseType(const std::string& s, bool& ok);
    static std::string typeToString(RegisterType t);
    static double clampAboveMax(RegisterType t, double max_limit);

private:
    bool validateEntry(const RegisterEntry& e, std::string& err) const;
    bool hasCollision(const RegisterEntry& e) const;
    void writeRegisters(unsigned int address, RegisterType type, double value);
    unsigned int span(RegisterType t) const;

    std::vector<RegisterEntry> entries_;
    std::vector<unsigned short> regs_;
    CRITICAL_SECTION cs_;
};

#endif // REGISTER_MAP_H