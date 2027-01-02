#include "tag_automap.h"
#include "tag_validate.h"
#include <windows.h>
#include <stdio.h>
#include <string>
#include <vector>

static bool Contains(const std::string& haystack, const char* needle) {
    return haystack.find(needle) != std::string::npos;
}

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
    CHECK(r.additions.size() == 5);
    CHECK(r.skipped == 1);
    CHECK(r.warnings.size() == 1);
    CHECK(HasWarning(r, "string"));
    CHECK(HasNote(r, "low word first"));
    CHECK(HasNote(r, "w0..w3"));

    CHECK(r.additions[0].address == 0 && r.additions[0].type == "BOOL");
    CHECK(r.additions[1].address == 1 && r.additions[1].type == "16-bit");
    CHECK(r.additions[2].address == 2 && r.additions[2].type == "32-bit");
    CHECK(r.additions[3].address == 4 && r.additions[3].type == "FLOAT");
    // VT_R8 maps to 64-bit with span 4 (6..9), not skipped.
    CHECK(r.additions[4].address == 6 && r.additions[4].type == "64-bit");
    CHECK(r.additions[4].opc_item == "T.R8");
    CHECK(r.additions[0].opc_item == "T.Bool");
    CHECK(r.additions[0].area == "HR");
    CHECK(r.additions[0].fault_mode == "hold_last");
    CHECK(r.additions[0].enabled);
    CHECK(r.additions[2].description == "I4Tag");
    CHECK(MappingTypeSpan("32-bit") == 2);
    CHECK(MappingTypeSpan("FLOAT") == 2);
    CHECK(MappingTypeSpan("16-bit") == 1);
    CHECK(MappingTypeSpan("BOOL") == 1);
    CHECK(MappingTypeSpan("64-bit") == 4);
    CHECK(MappingTypeSpan("DOUBLE") == 4);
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
    // VT_R8 now maps (64-bit, span 4 at 0); the empty item is skipped.
    CHECK(r.additions.size() == 1);
    CHECK(r.additions[0].type == "64-bit");
    CHECK(r.additions[0].address == 0);
    CHECK(r.skipped == 1);
    CHECK(r.warnings.size() == 1);
    CHECK(HasNote(r, "w0..w3"));
}

static void TestVartypeHelpers() {
    std::string type, reason;
    int span = 0;
    CHECK(VartypeToMapping(VT_BOOL, type, span, reason) && type == "BOOL" && span == 1);
    CHECK(VartypeToMapping(VT_R4, type, span, reason) && type == "FLOAT" && span == 2);
    CHECK(VartypeToMapping(VT_R8, type, span, reason) && type == "64-bit" && span == 4);
    CHECK(VartypeName(VT_I4) == "VT_I4");
    CHECK(VartypeName(VT_R8) == "VT_R8");
}

static void TestR8BoundsAndBoolArea() {
    // 64-bit bounds: 65532 start valid (65532..65535), 65533 invalid.
    TagMapping top;
    top.address = 65532; top.type = "64-bit"; top.readonly = false;
    top.max_limit = "1"; top.fault_mode = "hold_last"; top.fault_value = "0";
    top.opc_item = "Top64"; top.description = ""; top.enabled = true; top.area = "HR";
    std::string err;
    CHECK(ValidateTagMappingEdit(std::vector<TagMapping>(), -1, top, err));
    TagMapping badTop = top;
    badTop.address = 65533;
    CHECK(!ValidateTagMappingEdit(std::vector<TagMapping>(), -1, badTop, err));
    CHECK(Contains(err, "exceeds 65535") || Contains(err, "maximum start address is 65532"));

    // Automap places a 64-bit tag at 65532 when exactly four registers remain.
    {
        std::vector<TagMapping> existing;
        for (int a = 0; a <= 65531; ++a)
            existing.push_back(MakeExisting(a, "16-bit", "fill"));
        std::vector<AutoMapTag> selected;
        selected.push_back(MakeTag("Last64", "Last64", VT_R8));
        AutoMapResult r;
        CHECK(BuildAutoMap(existing, selected, r, err));
        CHECK(r.additions.size() == 1);
        CHECK(r.additions[0].type == "64-bit");
        CHECK(r.additions[0].address == 65532);
    }
    // ...but not when only three registers remain.
    {
        std::vector<TagMapping> existing;
        for (int a = 0; a <= 65532; ++a)
            existing.push_back(MakeExisting(a, "16-bit", "fill"));
        std::vector<AutoMapTag> selected;
        selected.push_back(MakeTag("No64", "No64", VT_R8));
        AutoMapResult r;
        CHECK(BuildAutoMap(existing, selected, r, err));
        CHECK(r.additions.empty());
        CHECK(r.skipped == 1);
    }

    // BOOL area selection: Coil vs HR, and Holding 0 / Coil 0 do not collide.
    {
        std::vector<TagMapping> existing;
        existing.push_back(MakeExisting(0, "16-bit", "HR.Zero"));
        std::vector<AutoMapTag> selected;
        selected.push_back(MakeTag("Coil.Zero", "CoilZero", VT_BOOL));
        AutoMapResult r;
        CHECK(BuildAutoMapArea(existing, selected, "Coil", r, err));
        CHECK(r.additions.size() == 1);
        CHECK(r.additions[0].area == "Coil");
        CHECK(r.additions[0].address == 0); // Coil 0 is free even though HR 0 is used
        CHECK(r.additions[0].opc_item == "Coil.Zero");

        AutoMapResult r2;
        CHECK(BuildAutoMapArea(existing, selected, "HR", r2, err));
        CHECK(r2.additions.size() == 1);
        CHECK(r2.additions[0].area == "HR");
        CHECK(r2.additions[0].address == 1); // HR 0 occupied
    }

    // Validation: same address different area is allowed; same area overlapping is not.
    {
        std::vector<TagMapping> rows;
        rows.push_back(MakeExisting(0, "16-bit", "HR.Zero"));
        TagMapping coil = rows[0];
        coil.opc_item = "Coil.Zero";
        coil.area = "Coil";
        CHECK(ValidateTagMappingEdit(rows, -1, coil, err)); // Holding 0 vs Coil 0 OK
        // Build a same-area Coil overlap instead:
        std::vector<TagMapping> coilRows;
        coilRows.push_back(MakeExisting(0, "16-bit", "Coil.A"));
        coilRows[0].area = "Coil";
        TagMapping coilB = coilRows[0];
        coilB.opc_item = "Coil.B";
        coilB.address = 0; // overlaps Coil.A 0 within Coil
        coilB.area = "Coil";
        CHECK(!ValidateTagMappingEdit(coilRows, -1, coilB, err));
        CHECK(Contains(err, "overlaps row"));
    }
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
    TestR8BoundsAndBoolArea();

    if (g_failures != 0) {
        fprintf(stderr, "Automap tests FAILED: %d\n", g_failures);
        return 1;
    }
    printf("All automap tests passed\n");
    return 0;
}
