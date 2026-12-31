#include "tag_automap.h"
#include <windows.h>
#include <stdio.h>
#include <string>
#include <vector>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

static TagMapping MakeExisting(int address, const char* type, const char* item) {
    TagMapping m;
    m.address = address;
    m.type = type;
    m.readonly = false;
    m.max_limit = "65535";
    m.fault_mode = "hold_last";
    m.fault_value = "0";
    m.opc_item = item;
    m.description = "";
    m.enabled = true;
    return m;
}

static AutoMapTag MakeTag(const char* item, const char* name, unsigned short vt) {
    AutoMapTag t;
    t.itemId = item;
    t.name = name;
    t.vt = vt;
    return t;
}

static bool HasWarning(const AutoMapResult& r, const char* needle) {
    for (size_t i = 0; i < r.warnings.size(); ++i) {
        if (r.warnings[i].find(needle) != std::string::npos) return true;
    }
    return false;
}

static bool HasNote(const AutoMapResult& r, const char* needle) {
    for (size_t i = 0; i < r.notes.size(); ++i) {
        if (r.notes[i].find(needle) != std::string::npos) return true;
    }
    return false;
}

static void TestBasicTypesAndWordOrder() {
    std::vector<TagMapping> existing;
    std::vector<AutoMapTag> selected;
    selected.push_back(MakeTag("T.Bool", "BoolTag", VT_BOOL));
    selected.push_back(MakeTag("T.I2", "I2Tag", VT_I2));
    selected.push_back(MakeTag("T.I4", "I4Tag", VT_I4));
    selected.push_back(MakeTag("T.R4", "R4Tag", VT_R4));
    selected.push_back(MakeTag("T.R8", "R8Tag", VT_R8));
    selected.push_back(MakeTag("T.Bstr", "BstrTag", VT_BSTR));

    AutoMapResult r;
    std::string err;
    CHECK(BuildAutoMap(existing, selected, r, err));
    CHECK(err.empty());
    CHECK(r.additions.size() == 4);
    CHECK(r.skipped == 2);
    CHECK(r.warnings.size() == 2);
    CHECK(HasWarning(r, "VT_R8"));
    CHECK(HasWarning(r, "string"));
    CHECK(HasNote(r, "low word first"));

    CHECK(r.additions[0].address == 0 && r.additions[0].type == "BOOL");
    CHECK(r.additions[1].address == 1 && r.additions[1].type == "16-bit");
    CHECK(r.additions[2].address == 2 && r.additions[2].type == "32-bit");
    CHECK(r.additions[3].address == 4 && r.additions[3].type == "FLOAT");
    CHECK(r.additions[0].opc_item == "T.Bool");
    CHECK(r.additions[0].fault_mode == "hold_last");
    CHECK(r.additions[0].enabled);
    CHECK(r.additions[2].description == "I4Tag");
    CHECK(MappingTypeSpan("32-bit") == 2);
    CHECK(MappingTypeSpan("FLOAT") == 2);
    CHECK(MappingTypeSpan("16-bit") == 1);
    CHECK(MappingTypeSpan("BOOL") == 1);
}

static void TestUnsignedAndSmallTypes() {
    std::vector<TagMapping> existing;
    std::vector<AutoMapTag> selected;
    selected.push_back(MakeTag("U2", "U2", VT_UI2));
    selected.push_back(MakeTag("U4", "U4", VT_UI4));
    selected.push_back(MakeTag("I1", "I1", VT_I1));
    selected.push_back(MakeTag("B", "B", VT_BOOL));

    AutoMapResult r;
    std::string err;
    CHECK(BuildAutoMap(existing, selected, r, err));
    CHECK(r.additions.size() == 4);
    CHECK(r.skipped == 0);
    CHECK(r.additions[0].type == "16-bit" && r.additions[0].address == 0);
    CHECK(r.additions[1].type == "32-bit" && r.additions[1].address == 1);
    CHECK(r.additions[2].type == "16-bit" && r.additions[2].address == 3);
    CHECK(r.additions[3].type == "BOOL" && r.additions[3].address == 4);
}

static void TestSkipsOccupiedRanges() {
    std::vector<TagMapping> existing;
    existing.push_back(MakeExisting(1, "16-bit", "Old.1"));
    existing.push_back(MakeExisting(3, "32-bit", "Old.2")); // occupies 3 and 4

    std::vector<AutoMapTag> selected;
    selected.push_back(MakeTag("New.Bool", "NewBool", VT_BOOL));
    selected.push_back(MakeTag("New.I2", "NewI2", VT_I2));
    selected.push_back(MakeTag("New.I4", "NewI4", VT_I4));
    selected.push_back(MakeTag("New.Bool2", "NewBool2", VT_BOOL));

    AutoMapResult r;
    std::string err;
    CHECK(BuildAutoMap(existing, selected, r, err));
    CHECK(r.additions.size() == 4);
    CHECK(r.skipped == 0);
    CHECK(r.additions[0].address == 0);
    CHECK(r.additions[1].address == 2);
    CHECK(r.additions[2].address == 5); // 5 and 6
    CHECK(r.additions[3].address == 7);
}

static void TestDuplicateItems() {
    std::vector<TagMapping> existing;
    existing.push_back(MakeExisting(0, "BOOL", "Dup.Tag"));

    std::vector<AutoMapTag> selected;
    selected.push_back(MakeTag("Dup.Tag", "Dup", VT_BOOL));
    selected.push_back(MakeTag("New.Tag", "New", VT_I2));
    selected.push_back(MakeTag("New.Tag", "NewAgain", VT_I2));

    AutoMapResult r;
    std::string err;
    CHECK(BuildAutoMap(existing, selected, r, err));
    CHECK(r.additions.size() == 1);
    CHECK(r.skipped == 2);
    CHECK(r.additions[0].address == 1);
    CHECK(r.additions[0].opc_item == "New.Tag");
    CHECK(HasWarning(r, "already mapped"));
}

static void TestBoundsAndNoSpace() {
    std::vector<TagMapping> existing;
    // Occupy addresses 0..65534; only 65535 remains free.
    for (int a = 0; a <= 65534; ++a) {
        existing.push_back(MakeExisting(a, "16-bit", ""));
    }

    std::vector<AutoMapTag> selected;
    selected.push_back(MakeTag("Last.One", "LastOne", VT_I2));
    selected.push_back(MakeTag("Too.Wide", "TooWide", VT_I4));

    AutoMapResult r;
    std::string err;
    CHECK(BuildAutoMap(existing, selected, r, err));
    CHECK(r.additions.size() == 1);
    CHECK(r.additions[0].address == 65535);
    CHECK(r.skipped == 1);
    CHECK(HasWarning(r, "no free register range"));
}

static void TestEdgeSpanDoesNotOverflow() {
    std::vector<TagMapping> existing;
    existing.push_back(MakeExisting(65534, "32-bit", "Top32")); // 65534, 65535

    std::vector<AutoMapTag> selected;
    selected.push_back(MakeTag("Wide.Tag", "Wide", VT_I4));
    selected.push_back(MakeTag("Tail.Tag", "Tail", VT_I2));

    AutoMapResult r;
    std::string err;
    CHECK(BuildAutoMap(existing, selected, r, err));
    CHECK(r.additions.size() == 2);
    CHECK(r.additions[0].address == 0); // wraps and fills the gap before existing
    CHECK(r.additions[1].address == 2);
}

static void TestSkippedOnly() {
    std::vector<TagMapping> existing;
    std::vector<AutoMapTag> selected;
    selected.push_back(MakeTag("Double.Tag", "Double", VT_R8));
    selected.push_back(MakeTag("", "Empty", VT_I2));

    AutoMapResult r;
    std::string err;
    CHECK(BuildAutoMap(existing, selected, r, err));
    CHECK(r.additions.empty());
    CHECK(r.skipped == 2);
    CHECK(r.warnings.size() == 2);
    CHECK(r.notes.empty());
}

static void TestVartypeHelpers() {
    std::string type, reason;
    int span = 0;
    CHECK(VartypeToMapping(VT_BOOL, type, span, reason) && type == "BOOL" && span == 1);
    CHECK(VartypeToMapping(VT_R4, type, span, reason) && type == "FLOAT" && span == 2);
    CHECK(!VartypeToMapping(VT_R8, type, span, reason));
    CHECK(reason.find("VT_R8") != std::string::npos);
    CHECK(VartypeName(VT_I4) == "VT_I4");
    CHECK(VartypeName(VT_R8) == "VT_R8");
}

int main() {
    TestBasicTypesAndWordOrder();
    TestUnsignedAndSmallTypes();
    TestSkipsOccupiedRanges();
    TestDuplicateItems();
    TestBoundsAndNoSpace();
    TestEdgeSpanDoesNotOverflow();
    TestSkippedOnly();
    TestVartypeHelpers();

    if (g_failures != 0) {
        fprintf(stderr, "Automap tests FAILED: %d\n", g_failures);
        return 1;
    }
    printf("All automap tests passed\n");
    return 0;
}
