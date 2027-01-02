// Integration test: OpcClient live per-item state (getTagStates) and
// state-change-only logging (no per-tick spam) for BAD / UNCERTAIN / above-Max
// protection with the supported fault modes.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <string>
#include <vector>
#include "opc_client.h"
#include "register_map.h"

static int g_fail = 0;

static void Check(bool cond, const char* what) {
    if (!cond) { printf("FAIL: %s\n", what); ++g_fail; }
    else { printf("ok: %s\n", what); }
}

static bool AddTag(RegisterMap& rm, unsigned int addr, const char* type, double max,
                   const char* mode, double faultValue, const char* opcItem,
                   std::string& err) {
    RegisterEntry e;
    bool ok = false;
    e.type = RegisterMap::parseType(type, ok);
    if (!ok) { err = "bad type"; return false; }
    e.address = addr;
    e.readonly = false;
    e.max_limit = max;
    e.fault_mode = mode;
    e.fault_value = faultValue;
    e.opc_item = opcItem;
    e.description = "";
    return rm.addEntry(e, err);
}

static int CountLogLines(const char* path) {
    std::ifstream in(path);
    if (!in) return 0;
    int n = 0;
    char buf[512];
    while (in.getline(buf, sizeof(buf))) ++n;
    return n;
}

static const OpcTagState* FindState(const std::vector<OpcTagState>& states,
                                   const char* opcItem) {
    for (size_t i = 0; i < states.size(); ++i)
        if (states[i].opcItem == opcItem) return &states[i];
    return NULL;
}

int main() {
    RegisterMap rm;
    std::string err;

    Check(AddTag(rm, 0, "16-bit", 1000.0, "hold_last", 0.0, "HoldItem", err),
          "add HoldItem (hold_last)");
    Check(AddTag(rm, 10, "16-bit", 1000.0, "zero", 5.0, "ZeroItem", err),
          "add ZeroItem (zero)");
    Check(AddTag(rm, 20, "16-bit", 1000.0, "above_max", 2000.0, "FaultItem", err),
          "add FaultItem (above_max/fault_value)");
    Check(AddTag(rm, 30, "64-bit", 1000.0, "above_max", 2000.0, "D64", err),
          "add D64 (64-bit)");
    Check(AddTag(rm, 40, "16-bit", 1000.0, "above_max",
                  std::numeric_limits<double>::quiet_NaN(), "BadNaN", err),
          "add BadNaN (NaN fault_value)");
    Check(AddTag(rm, 50, "16-bit", 1000.0, "hold_last", 0.0, "ThrottleItem", err),
          "add ThrottleItem (hold_last)");

    OpcClient client(rm);

    Check(client.getPollInterval() == 1000, "default poll interval is 1000 ms");
    client.setPollInterval(250);
    Check(client.getPollInterval() == 250, "setPollInterval(250) applied");
    client.setPollInterval(0);
    Check(client.getPollInterval() == 1000, "setPollInterval(0) falls back to 1000 ms");

    // GOOD seed and live state.
    Check(client.applyValue("HoldItem", 500.0, OPC_QUALITY_GOOD),
          "seed HoldItem 500 GOOD");
    std::vector<OpcTagState> states;
    client.getTagStates(states);
    const OpcTagState* hs = FindState(states, "HoldItem");
    Check(hs != NULL && hs->hasValue && hs->protection.empty() &&
          hs->effective == 500.0 && hs->value == 500.0,
          "GOOD state: protection empty, effective/raw 500");

    // BAD above max with hold_last holds 500 but records BAD/above_max.
    Check(client.applyValue("HoldItem", 2000.0, OPC_QUALITY_BAD),
          "HoldItem BAD above max");
    client.getTagStates(states);
    hs = FindState(states, "HoldItem");
    Check(hs != NULL && hs->protection == "BAD" && hs->aboveMax &&
          hs->effective == 500.0 && hs->value == 2000.0,
          "BAD hold_last state: protection BAD, effective 500, raw 2000");

    // above_max with zero -> 0.
    Check(client.applyValue("ZeroItem", 2000.0, OPC_QUALITY_GOOD),
          "ZeroItem GOOD above max");
    client.getTagStates(states);
    const OpcTagState* zs = FindState(states, "ZeroItem");
    Check(zs != NULL && zs->protection == "above_max" && zs->effective == 0.0,
          "above_max zero state: protection above_max, effective 0");

    // BAD + above max with fault_value -> 2000, raw 1500.
    Check(client.applyValue("FaultItem", 1500.0, OPC_QUALITY_BAD),
          "FaultItem BAD above max");
    client.getTagStates(states);
    const OpcTagState* fs = FindState(states, "FaultItem");
    Check(fs != NULL && fs->protection == "BAD" && fs->effective == 2000.0 &&
          fs->value == 1500.0,
          "BAD fault_value state: protection BAD, effective 2000, raw 1500");

    // 64-bit effective value in the live state.
    Check(client.applyValue("D64", 1500.0, OPC_QUALITY_BAD), "D64 BAD above max");
    client.getTagStates(states);
    const OpcTagState* ds = FindState(states, "D64");
    Check(ds != NULL && ds->protection == "BAD" && fabs(ds->effective - 2000.0) < 1e-9,
          "64-bit live state effective == fault_value 2000");

    // Invalid NaN fault_value -> safe 0 and a distinct protection state.
    Check(!client.applyValue("BadNaN", 500.0, OPC_QUALITY_GOOD),
          "BadNaN invalid fault_value => false");
    client.getTagStates(states);
    const OpcTagState* ns = FindState(states, "BadNaN");
    Check(ns != NULL && ns->protection == "INVALID_FAULT_VALUE" && ns->effective == 0.0,
          "invalid fault_value state: protection INVALID_FAULT_VALUE, effective 0");

    // Unmapped item: no state, applyValue false.
    Check(!client.applyValue("Unmapped", 1.0, OPC_QUALITY_GOOD),
          "unmapped item returns false");
    client.getTagStates(states);
    Check(FindState(states, "Unmapped") == NULL, "unmapped item has no state");

    // Logging: first BAD transition logs once; repeated identical protection
    // must not add per-tick lines. Recovery logs once; staying good adds none.
    const char* logPath = "tests\\opcda_modbus.log";
    int n0 = CountLogLines(logPath);
    for (int i = 0; i < 100; ++i) client.applyValue("ThrottleItem", 2000.0, OPC_QUALITY_BAD);
    int n1 = CountLogLines(logPath);
    for (int i = 0; i < 100; ++i) client.applyValue("ThrottleItem", 2000.0, OPC_QUALITY_BAD);
    int n2 = CountLogLines(logPath);
    for (int i = 0; i < 100; ++i) client.applyValue("ThrottleItem", 100.0, OPC_QUALITY_GOOD);
    int n3 = CountLogLines(logPath);
    for (int i = 0; i < 100; ++i) client.applyValue("ThrottleItem", 100.0, OPC_QUALITY_GOOD);
    int n4 = CountLogLines(logPath);

    printf("log lines: before=%d after100BAD=%d after100BAD2=%d after100GOOD=%d after100GOOD2=%d\n",
           n0, n1, n2, n3, n4);
    Check(n1 - n0 == 1, "100 BAD calls add 1 log line (transition only)");
    Check(n2 - n1 == 0, "repeated identical BAD adds 0 log lines (no per-tick spam)");
    Check(n3 - n2 == 1, "100 GOOD recovery calls add 1 log line (recovery only)");
    Check(n4 - n3 == 0, "repeated GOOD adds 0 log lines (no per-tick spam)");

    // rc5: invalid/empty element protection for connect/addTag/readOnce and
    // throttled COM diagnostics (no crash, no 0xC0000005, no per-tick spam).
    {
        RegisterMap rm5;
        OpcClient c5(rm5);
        std::string e;
        Check(!c5.connect("", e), "connect rejects empty ProgID");
        Check(!c5.connect("   \t", e), "connect rejects whitespace ProgID");
        Check(!c5.isConnected(), "not connected after rejected ProgID");
        Check(!c5.addTag("", "Item1", e), "addTag rejects empty itemId");
        Check(!c5.addTag("Item1", "", e), "addTag rejects empty opcItem");
        Check(!c5.addTag("   ", "Item1", e), "addTag rejects whitespace itemId");
        Check(!c5.addTag("Item1", "\t\r\n", e), "addTag rejects whitespace opcItem");
        Check(!c5.readOnce(), "readOnce before connect returns false safely");
        Check(!c5.readOnce(), "repeated readOnce before connect returns false safely");

        int r0 = CountLogLines(logPath);
        Check(c5.connect("Rc5.Missing.Server.ProgID", e),
              "connect accepts syntactically valid ProgID");
        int r1 = CountLogLines(logPath);
        Check(r1 - r0 == 1, "connect logs exactly one line");

        for (int i = 0; i < 5; ++i)
            Check(!c5.readOnce(), "readOnce with no tags returns false safely");
        int r2 = CountLogLines(logPath);
        Check(r2 - r1 == 1, "no-tag readOnce logged once across 5 ticks (throttled)");

        Check(c5.addTag("Some.Item", "MappedItem", e),
              "addTag accepts non-empty itemId/opcItem");
        Check(!c5.addTag("   ", "OtherItem", e),
              "addTag still rejects whitespace after valid tag");
        int r3 = CountLogLines(logPath);
        for (int i = 0; i < 5; ++i)
            Check(!c5.readOnce(), "readOnce with unavailable ProgID returns false safely");
        int r4 = CountLogLines(logPath);
        Check(r4 - r3 == 1,
              "unavailable ProgID read failure logged once across 5 ticks (throttled)");

        c5.removeTag("MappedItem");
        int r5 = CountLogLines(logPath);
        Check(!c5.readOnce(), "readOnce after removeTag returns false safely");
        int r6 = CountLogLines(logPath);
        Check(r6 - r5 == 1, "changed read diagnostic logs once");
        for (int i = 0; i < 5; ++i)
            Check(!c5.readOnce(), "repeated empty-tag readOnce returns false safely");
        int r7 = CountLogLines(logPath);
        Check(r7 - r6 == 0, "repeated identical read diagnostic adds no log lines");

        // Ensure the log never contains the legacy access-violation code.
        bool hasAccessViolation = false;
        {
            std::ifstream lf(logPath);
            std::string line;
            while (std::getline(lf, line)) {
                if (line.find("0xC0000005") != std::string::npos ||
                    line.find("C0000005") != std::string::npos) {
                    hasAccessViolation = true;
                }
            }
        }
        Check(!hasAccessViolation, "log has no 0xC0000005 access-violation diagnostics");

        c5.disconnect();
        Check(!c5.readOnce(), "readOnce after disconnect returns false safely");
    }

    if (g_fail == 0) {
        printf("All live-state/logging tests passed\n");
        return 0;
    }
    printf("Live-state/logging tests FAILED: %d\n", g_fail);
    return 1;
}