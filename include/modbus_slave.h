#ifndef MODBUS_SLAVE_H
#define MODBUS_SLAVE_H

#include <string>
#include <windows.h>
#include "register_map.h"

struct ModbusCounters {
    unsigned long crcErrors;
    unsigned long timeouts;
    unsigned long faults;
    unsigned long fc06Writes;
};

class ModbusSlave {
public:
    ModbusSlave(RegisterMap& rm);
    ~ModbusSlave();

    bool open(const std::string& port, int baud, char parity, int stopBits, int slaveId, std::string& err);
    void close();
    bool isOpen() const { return hPort_ != INVALID_HANDLE_VALUE; }

    // Process one request (blocking with timeout). Returns true if a frame handled.
    bool processOnce(int timeoutMs);

    const ModbusCounters& counters() const { return counters_; }
    void resetCounters() { memset(&counters_, 0, sizeof(counters_)); }

private:
    bool readFrame(unsigned char* buf, int& len, int timeoutMs);
    void writeFrame(const unsigned char* buf, int len);
    unsigned short crc16(const unsigned char* data, int len);
    void handleRequest(const unsigned char* req, int len);

    RegisterMap& rm_;
    HANDLE hPort_;
    int slaveId_;
    ModbusCounters counters_;
};

#endif // MODBUS_SLAVE_H