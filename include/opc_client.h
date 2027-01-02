#ifndef OPC_CLIENT_H
#define OPC_CLIENT_H

#include <string>
#include <windows.h>
#include <map>
#include <vector>
#include "register_map.h"

struct OpcTag {
    std::string itemId;
    std::string opcItem;
};

// OPC DA quality bit flags (the high bits carry the quality code in the
// commonly used OPC DA encoding): 0 = Good, 0x20000000 = Uncertain,
// 0x40000000 = Bad. A value may carry both Bad and Uncertain bits; Bad wins.
static const unsigned long OPC_QUALITY_GOOD      = 0x00000000UL;
static const unsigned long OPC_QUALITY_UNCERTAIN = 0x20000000UL;
static const unsigned long OPC_QUALITY_BAD       = 0x40000000UL;

// Live per-item state snapshot for the GUI table. `protection` is one of:
//   ""                     value is good and below Max
//   "BAD" / "UNCERTAIN"    quality fault (fault_mode applied to `effective`)
//   "above_max"            raw value above Max (fault_mode applied)
//   "INVALID_FAULT_VALUE"  fault_value rejected -> safe 0 written
struct OpcTagState {
    std::string opcItem;
    bool hasValue;
    double value;            // last raw OPC value
    unsigned long quality;
    FILETIME timestamp;      // zero when the server did not provide one
    bool haveTimestamp;
    HRESULT errorCode;       // S_OK when the read/quality had no error
    bool aboveMax;
    bool badQuality;
    bool uncertainQuality;
    std::string protection;
    double effective;        // value after Max/fault_mode (what the map holds)
    DWORD tick;              // GetTickCount() of the last applied value
};

class OpcClient {
public:
    OpcClient(RegisterMap& rm);
    ~OpcClient();

    bool connect(const std::string& progId, std::string& err);
    void disconnect();
    bool isConnected() const { return connected_; }

    bool addTag(const std::string& itemId, const std::string& opcItem, std::string& err);
    void removeTag(const std::string& opcItem);

    // STA thread
    void startThread();
    void stopThread();
    bool isRunning() const { return running_; }

    // Polling interval in milliseconds for the background thread (default 1000).
    void setPollInterval(unsigned int intervalMs) {
        pollIntervalMs_ = (intervalMs > 0 ? intervalMs : 1000);
    }
    unsigned int getPollInterval() const { return pollIntervalMs_; }

    // Apply one polled OPC value to the Modbus register map, applying the
    // unified BAD / UNCERTAIN / above-Max protection and the tag's fault_mode.
    // Returns true if a value was written (or protection fired), false if the
    // item has no mapping or fault_value is invalid (in which case a safe 0 is
    // written and a log line is emitted). Never passes a raw BAD/above-Max
    // value through to Modbus.
    bool applyValue(const std::string& opcItem, double value, unsigned long quality,
                    const FILETIME* timestamp = NULL, HRESULT errorCode = S_OK);

    // Thread-safe snapshot of the last applied value per OPC item.
    void getTagStates(std::vector<OpcTagState>& out);

    // thread-safe buffer access (last raw polled value per opc item + quality)
    void readBuffer(std::vector<std::pair<std::string,double> >& out);

    // Perform one synchronous OPC DA read cycle. Public so diagnostics/tests can
    // verify that empty/invalid items and unavailable servers fail safely
    // without crashing or logging on every tick.
    bool readOnce();

private:
    static DWORD WINAPI threadProc(LPVOID p);
    void runLoop();
    void LogReadFailureThrottled(const std::string& msg);
    RegisterEntry* findEntryLocked(const std::string& opcItem);
    static bool ValidateFaultValue(const RegisterEntry& e, std::string& err);
    static double ClampToType(RegisterType t, double v);
    static void LogLine(const std::string& msg);

    RegisterMap& rm_;
    std::string progId_;
    bool connected_;
    bool running_;
    HANDLE hThread_;
    CRITICAL_SECTION cs_;
    std::vector<OpcTag> tags_;
    std::vector<std::pair<std::string,double> > buffer_;
    std::map<std::string, double> lastValid_;   // per opcItem last GOOD value (hold_last)
    std::map<std::string, unsigned long> lastQuality_;
    std::map<std::string, OpcTagState> states_; // last applied value/protection per item
    std::map<std::string, std::string> lastProtection_; // state-change logging
    DWORD lastFailureLogTick_;                  // throttle periodic poll errors
    std::string lastReadFailure_;               // detailed read error throttling
    DWORD lastReadFailureTick_;
    unsigned int pollIntervalMs_;               // polling thread interval (default 1000)
};

#endif // OPC_CLIENT_H