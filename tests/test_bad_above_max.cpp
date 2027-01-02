// Integration test: OpcClient (applyValue) + RegisterMap with BAD / UNCERTAIN /
// above-Max protection and fault_mode modes (above_max/fault_value, zero,
// hold_last) and invalid (NaN) fault_value.
#include <cstdio>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>
#include "opc_client.h"
#include "register_map.h"

static int g_fail = 0;

static double ReadDouble64(const std::vector<unsigned short>& snap, unsigned int base) {
    unsigned int w[4];
    w[0] = snap[base];
    w[1] = snap[base + 1];
    w[2] = snap[base + 2];
    w[3] = snap[base + 3];
    unsigned char raw[8];
    for (int i = 0; i < 4; ++i) {
        raw[i * 2] = (char)(w[i] & 0xFF);
        raw[i * 2 + 1] = (char)((w[i] >> 8) & 0xFF);
    }
    double d;
    memcpy(&d, raw, sizeof(d));
    return d;
}
static void Check(bool cond, const char* what) {
    if (!cond) { printf("FAIL: %s\n", what); ++g_fail; }
    else { printf("ok: %s\n", what); }
}

int main() {
    RegisterMap rm;
    std::string err;

    // helper lambda-style via a small struct function to keep C++98 simple.
    struct Builder {
        static bool Add(RegisterMap& rm, unsigned int addr, const char* type,
                        double max, const char* mode, double faultValue,
                        const char* opcItem, std::string& err) {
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
    };

    // 1) BAD + above Max with above_max/fault_value => substitutes fault_value.
    Check(Builder::Add(rm, 0, "16-bit", 1000.0, "above_max", 2000.0, "BadItem", err),
          "add BadItem (above_max fault_value 2000)");
    // 2) GOOD + above Max with hold_last => holds last valid value.
    Check(Builder::Add(rm, 10, "16-bit", 1000.0, "hold_last", 0.0, "HoldItem", err),
          "add HoldItem (hold_last)");
    // 3) GOOD + above Max with zero => writes 0.
    Check(Builder::Add(rm, 20, "16-bit", 100.0, "zero", 5.0, "ZeroItem", err),
          "add ZeroItem (zero mode)");
    // 4) invalid NaN fault_value => runtime protection writes 0, returns false.
    Check(Builder::Add(rm, 30, "16-bit", 100.0, "above_max", std::numeric_limits<double>::quiet_NaN(), "NaNItem", err),
          "add NaNItem (NaN fault_value)");
    // 5) above_max with valid fault_value 0 => writes 0.
    Check(Builder::Add(rm, 40, "16-bit", 100.0, "above_max", 0.0, "ZeroFault", err),
          "add ZeroFault (above_max fault_value 0)");

    Check(Builder::Add(rm, 60, "64-bit", 1000.0, "above_max", 2000.0, "D64", err),
          "add D64 (64-bit above_max fault_value 2000)");
    Check(Builder::Add(rm, 70, "64-bit", 100.0, "above_max", std::numeric_limits<double>::quiet_NaN(), "D64NaN", err),
          "add D64NaN (64-bit NaN fault_value)");

    OpcClient client(rm);

    // BAD + above Max -> fault_value 2000 (not raw 1500).
    Check(client.applyValue("BadItem", 1500.0, OPC_QUALITY_BAD), "applyValue BadItem BAD above max");
    std::vector<unsigned short> snap;
    rm.snapshot(snap);
    Check(snap.size() > 0 && snap[0] == 2000, "BadItem register == fault_value 2000 (not 1500)");

    // GOOD + above Max hold_last: seed 500, then above max holds 500.
    Check(client.applyValue("HoldItem", 500.0, OPC_QUALITY_GOOD), "seed HoldItem 500 GOOD");
    Check(client.applyValue("HoldItem", 1500.0, OPC_QUALITY_GOOD), "HoldItem GOOD above max (hold)");
    rm.snapshot(snap);
    Check(snap.size() > 0 && snap[10] == 500, "HoldItem holds last valid 500 on GOOD above max");
    // BAD also must not pass through; hold_last keeps 500.
    Check(client.applyValue("HoldItem", 100.0, OPC_QUALITY_BAD), "HoldItem BAD above max (hold)");
    rm.snapshot(snap);
    Check(snap.size() > 0 && snap[10] == 500, "HoldItem holds 500 on BAD above max (not 100)");

    // zero mode GOOD above max -> 0.
    Check(client.applyValue("ZeroItem", 500.0, OPC_QUALITY_GOOD), "ZeroItem GOOD above max (zero)");
    rm.snapshot(snap);
    Check(snap.size() > 0 && snap[20] == 0, "ZeroItem register == 0 (zero mode)");

    // NaN fault_value: runtime protection writes 0 and returns false.
    Check(!client.applyValue("NaNItem", 500.0, OPC_QUALITY_GOOD),
          "NaNItem invalid fault_value => applyValue returns false");
    rm.snapshot(snap);
    Check(snap.size() > 0 && snap[30] == 0, "NaNItem register == 0 (safe, not raw 500)");

    // above_max with fault_value 0 -> 0.
    Check(client.applyValue("ZeroFault", 500.0, OPC_QUALITY_GOOD), "ZeroFault GOOD above max");
    rm.snapshot(snap);
    Check(snap.size() > 0 && snap[40] == 0, "ZeroFault register == 0");

    // unmapped item returns false and does not crash.
    Check(!client.applyValue("Unmapped", 1.0, OPC_QUALITY_GOOD), "unmapped item returns false");

    // BAD with a value below Max but not above still uses fault_mode (BAD path).
    Check(client.applyValue("HoldItem", 10.0, OPC_QUALITY_BAD), "HoldItem BAD below max (hold)");
    rm.snapshot(snap);
    Check(snap.size() > 0 && snap[10] == 500, "HoldItem holds 500 on BAD below max");

    // 64-bit: BAD + above Max must apply fault_value (2000), not raw 1500.
    Check(client.applyValue("D64", 1500.0, OPC_QUALITY_BAD), "D64 BAD above max");
    rm.snapshot(snap);
    Check(snap.size() > 63 && fabs(ReadDouble64(snap, 60) - 2000.0) < 1e-6,
          "D64 == fault_value 2000 on BAD+>Max (not 1500)");
    Check(client.applyValue("D64", 500.0, OPC_QUALITY_GOOD), "D64 seed 500 GOOD");
    rm.snapshot(snap);
    Check(fabs(ReadDouble64(snap, 60) - 500.0) < 1e-6, "D64 == 500 after GOOD");
    Check(client.applyValue("D64", 1500.0, OPC_QUALITY_BAD), "D64 BAD above max (protection)");
    rm.snapshot(snap);
    Check(fabs(ReadDouble64(snap, 60) - 2000.0) < 1e-6, "D64 BAD+>Max -> 2000 not 1500");
    // 64-bit NaN fault_value -> safe 0, returns false.
    Check(!client.applyValue("D64NaN", 500.0, OPC_QUALITY_GOOD), "D64NaN NaN fault_value => false");
    rm.snapshot(snap);
    Check(snap.size() > 73 && ReadDouble64(snap, 70) == 0.0, "D64NaN register == 0 (safe)");

    if (g_fail == 0) {
        printf("All BAD/above-max integration tests passed\n");
        return 0;
    }
    printf("BAD/above-max integration tests FAILED: %d\n", g_fail);
    return 1;
}