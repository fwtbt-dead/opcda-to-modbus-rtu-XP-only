#include "tag_validate.h"
#include "tag_csv.h"
#include "config.h"
#include "register_map.h"
#include "ui_layout.h"
#include <stdio.h>
#include <string.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

static TagMapping MakeRow(int address, const char* type, const char* item) {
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

static bool Contains(const std::string& haystack, const char* needle) {
    return haystack.find(needle) != std::string::npos;
}

static void TestOutOfBoundsAt65535() {
    std::vector<TagMapping> rows;
    std::string err;

    // 1-register types are valid at 65535.
    TagMapping one = MakeRow(65535, "16-bit", "One");
    CHECK(ValidateTagMappingEdit(rows, -1, one, err));
    CHECK(err.empty());
    TagMapping b = MakeRow(65535, "BOOL", "Bool");
    CHECK(ValidateTagMappingEdit(rows, -1, b, err));

    // 2-register types need 65535 and 65536 -> must be rejected.
    TagMapping wide = MakeRow(65535, "32-bit", "Wide");
    CHECK(!ValidateTagMappingEdit(rows, -1, wide, err));
    CHECK(Contains(err, "65535"));
    CHECK(Contains(err, "exceeds 65535"));
    CHECK(Contains(err, "maximum start address is 65534"));

    TagMapping flt = MakeRow(65535, "FLOAT", "Float");
    CHECK(!ValidateTagMappingEdit(rows, -1, flt, err));
    CHECK(Contains(err, "maximum start address is 65534"));

    // Last valid 2-register start address.
    TagMapping okWide = MakeRow(65534, "32-bit", "WideOK");
    CHECK(ValidateTagMappingEdit(rows, -1, okWide, err));

    // Out-of-range addresses must fail for any type.
    TagMapping neg = MakeRow(-1, "16-bit", "Neg");
    CHECK(!ValidateTagMappingEdit(rows, -1, neg, err));
    TagMapping high = MakeRow(65536, "BOOL", "High");
    CHECK(!ValidateTagMappingEdit(rows, -1, high, err));
}

static void TestSpanOverlaps() {
    std::vector<TagMapping> rows;
    rows.push_back(MakeRow(10, "16-bit", "Existing16"));
    std::string err;

    // 2-register row at 9 covers 9..10 -> overlaps existing at 10.
    TagMapping cand = MakeRow(9, "32-bit", "WideBefore");
    CHECK(!ValidateTagMappingEdit(rows, -1, cand, err));
    CHECK(Contains(err, "overlaps row 1"));
    CHECK(Contains(err, "9-10"));
    CHECK(Contains(err, "Existing16"));

    // 2-register row starting at existing address -> overlaps.
    cand = MakeRow(10, "FLOAT", "WideSame");
    CHECK(!ValidateTagMappingEdit(rows, -1, cand, err));

    // 2-register row at 11 covers 11..12 -> free.
    cand = MakeRow(11, "32-bit", "WideAfter");
    CHECK(ValidateTagMappingEdit(rows, -1, cand, err));

    // Existing 2-register row 20..21 blocks a 1-register row at 21 and 20.
    rows.clear();
    rows.push_back(MakeRow(20, "32-bit", "Existing32"));
    TagMapping one = MakeRow(21, "16-bit", "OverlapSecondWord");
    CHECK(!ValidateTagMappingEdit(rows, -1, one, err));
    CHECK(Contains(err, "overlaps row 1"));
    one = MakeRow(20, "BOOL", "OverlapFirstWord");
    CHECK(!ValidateTagMappingEdit(rows, -1, one, err));
    one = MakeRow(19, "16-bit", "Before");
    CHECK(ValidateTagMappingEdit(rows, -1, one, err));
    one = MakeRow(22, "16-bit", "After");
    CHECK(ValidateTagMappingEdit(rows, -1, one, err));

    // Full validation catches pairwise overlap.
    rows.clear();
    rows.push_back(MakeRow(30, "32-bit", "A")); // covers 30..31
    rows.push_back(MakeRow(31, "16-bit", "B"));
    CHECK(!ValidateTagMappings(rows, err));
    CHECK(Contains(err, "overlaps row"));
}

static void TestIncompatibleTypeChange() {
    std::vector<TagMapping> rows;
    rows.push_back(MakeRow(5, "16-bit", "Row0"));
    rows.push_back(MakeRow(6, "16-bit", "Row1"));
    std::string err;

    // Changing row 0 from 16-bit to 32-bit at address 5 now occupies 5..6
    // and collides with row 1 (which is skipped only when it is the edited row).
    TagMapping changed = rows[0];
    changed.type = "32-bit";
    CHECK(!ValidateTagMappingEdit(rows, 0, changed, err));
    CHECK(Contains(err, "overlaps row 2"));
    CHECK(Contains(err, "Row1"));

    // Editing row 1 to 32-bit at 6 is also incompatible with row 0 at 5..6? No:
    // row 0 is at 5 only (span 1), so 6..7 is free and must be allowed.
    TagMapping changed1 = rows[1];
    changed1.type = "32-bit";
    CHECK(ValidateTagMappingEdit(rows, 1, changed1, err));

    // Changing row 0 to an unsupported type is rejected.
    TagMapping badType = rows[0];
    badType.type = "VT_R8";
    CHECK(!ValidateTagMappingEdit(rows, 0, badType, err));
    CHECK(Contains(err, "Unsupported tag type"));

    // Editing row 0 to 32-bit at 65535 is rejected (out of bounds).
    TagMapping edge = rows[0];
    edge.address = 65535;
    edge.type = "32-bit";
    CHECK(!ValidateTagMappingEdit(rows, 0, edge, err));
    CHECK(Contains(err, "exceeds 65535"));

    // Editing a row at its own address with a wider type is fine if free.
    rows.clear();
    rows.push_back(MakeRow(5, "16-bit", "Only"));
    TagMapping widen = rows[0];
    widen.type = "FLOAT";
    CHECK(ValidateTagMappingEdit(rows, 0, widen, err));

    // Invalid fault mode is rejected.
    TagMapping badMode = rows[0];
    badMode.fault_mode = "bogus";
    CHECK(!ValidateTagMappingEdit(rows, 0, badMode, err));
    CHECK(Contains(err, "Invalid fault mode"));

    // Data area: empty defaults to HR; known values normalize; unknown rejected.
    TagMapping emptyArea = rows[0];
    emptyArea.area = "";
    CHECK(ValidateTagMappingEdit(rows, 0, emptyArea, err));
    CHECK(EffectiveTagArea(emptyArea.area) == "HR");
    CHECK(NormalizeTagArea("ir") == "IR");
    CHECK(NormalizeTagArea("Coil") == "Coil");
    CHECK(NormalizeTagArea("discrete") == "Discrete");
    TagMapping badArea = rows[0];
    badArea.area = "Bogus";
    CHECK(!ValidateTagMappingEdit(rows, 0, badArea, err));
    CHECK(Contains(err, "Unsupported data area"));
}

static void TestCsvEscapingAndRoundTrip() {
    CHECK(CsvEscapeField("plain", ';') == "plain");
    CHECK(CsvEscapeField("a;b", ';') == "\"a;b\"");
    CHECK(CsvEscapeField("a\"b", ';') == "\"a\"\"b\"");
    CHECK(CsvEscapeField(" a", ';') == "\" a\"");
    CHECK(CsvEscapeField("line1\r\nline2", ';') == "\"line1\r\nline2\"");

    std::vector<TagMapping> tags;
    TagMapping a = MakeRow(10, "32-bit", "Device;Tag\"A");
    a.area = "IR";
    a.readonly = true;
    a.max_limit = "1000";
    a.fault_mode = "above_max";
    a.fault_value = "1001";
    a.description = "desc; with \"quotes\" and spaces ";
    a.enabled = false;
    tags.push_back(a);
    TagMapping b = MakeRow(12, "FLOAT", "Plain.Tag");
    b.area = ""; // empty area defaults to HR on export/import
    b.description = "line1\nline2";
    tags.push_back(b);

    std::string err;
    const char* path = "test_validation_export.csv";
    CHECK(ExportTagsCsv(path, tags, err));

    std::ifstream in(path, std::ios::in | std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    in.close();
    CHECK(Contains(text, "address;type;readonly;max_limit;fault_mode;fault_value;opc_item;description;enabled;span;address_range;area"));
    CHECK(Contains(text, "\"Device;Tag\"\"A\""));
    CHECK(Contains(text, "\"desc; with \"\"quotes\"\" and spaces \""));
    CHECK(Contains(text, ";10-11;IR\r\n") || Contains(text, ";10-11;IR\n"));
    CHECK(Contains(text, ";0;2;10-11;IR")); // enabled=0, span=2, range=10-11, area=IR
    CHECK(Contains(text, ";1;2;12-13;HR")); // empty area exported as default HR

    std::vector<TagMapping> loaded;
    CHECK(ImportTagsCsv(path, loaded, err));
    CHECK(loaded.size() == tags.size());
    if (loaded.size() == 2) {
        CHECK(loaded[0].address == 10);
        CHECK(loaded[0].type == "32-bit");
        CHECK(loaded[0].area == "IR");
        CHECK(loaded[0].readonly == true);
        CHECK(loaded[0].max_limit == "1000");
        CHECK(loaded[0].fault_mode == "above_max");
        CHECK(loaded[0].fault_value == "1001");
        CHECK(loaded[0].opc_item == a.opc_item);
        CHECK(loaded[0].description == a.description);
        CHECK(loaded[0].enabled == false);
        CHECK(loaded[1].address == 12);
        CHECK(loaded[1].type == "FLOAT");
        CHECK(loaded[1].area == "HR");
        CHECK(loaded[1].description == "line1\nline2");
        CHECK(loaded[1].enabled == true);
    }
    remove(path);

    // Invalid CSV (out-of-bounds 2-register at 65535) must be rejected and
    // leave the output vector unchanged.
    const char* badPath = "test_validation_bad.csv";
    {
        std::ofstream out(badPath, std::ios::out | std::ios::binary | std::ios::trunc);
        out << "address;type;readonly;max_limit;fault_mode;fault_value;opc_item;description\n";
        out << "65535;32-bit;0;100;hold_last;0;Bad.Tag;Bad\n";
    }
    std::vector<TagMapping> untouched;
    untouched.push_back(MakeRow(1, "16-bit", "Keep"));
    CHECK(!ImportTagsCsv(badPath, untouched, err));
    CHECK(Contains(err, "exceeds 65535"));
    CHECK(untouched.size() == 1 && untouched[0].opc_item == "Keep");
    remove(badPath);

    // Invalid CSV overlap must also be rejected.
    const char* overlapPath = "test_validation_overlap.csv";
    {
        std::ofstream out(overlapPath, std::ios::out | std::ios::binary | std::ios::trunc);
        out << "address;type;readonly;max_limit;fault_mode;fault_value;opc_item;description\n";
        out << "10;32-bit;0;100;hold_last;0;A;A\n";
        out << "11;16-bit;0;100;hold_last;0;B;B\n";
    }
    std::vector<TagMapping> untouched2;
    CHECK(!ImportTagsCsv(overlapPath, untouched2, err));
    CHECK(Contains(err, "overlaps row"));
    CHECK(untouched2.empty());
    remove(overlapPath);

    // Legacy 8-column file (docs example) without enabled/span/range/area imports.
    // The example now includes one 64-bit row (span 4), so 8 data rows are expected.
    std::vector<TagMapping> legacy;
    CHECK(ImportTagsCsv("docs/register-map.example.csv", legacy, err));
    CHECK(legacy.size() == 8);
    if (legacy.size() == 8) {
        CHECK(legacy[0].address == 0 && legacy[0].type == "BOOL");
        CHECK(legacy[0].enabled == true);
        CHECK(legacy[0].area == "HR");
        CHECK(legacy[7].address == 11);
        CHECK(legacy[7].type == "64-bit");
        CHECK(legacy[7].area == "HR");
        CHECK(legacy[7].fault_mode == "above_max");
        int span = 0;
        CHECK(IsKnownMappingType(legacy[7].type, span) && span == 4);
    }

    // 0.4.0-style exported CSV (enabled/span/address_range, but no area column).
    const char* oldExport = "test_validation_old_export.csv";
    {
        std::ofstream out(oldExport, std::ios::out | std::ios::binary | std::ios::trunc);
        out << "address;type;readonly;max_limit;fault_mode;fault_value;opc_item;description;enabled;span;address_range\n";
        out << "3;FLOAT;0;100;hold_last;0;Old.Tag;Old export;1;2;3-4\n";
    }
    std::vector<TagMapping> oldTags;
    CHECK(ImportTagsCsv(oldExport, oldTags, err));
    CHECK(oldTags.size() == 1);
    if (oldTags.size() == 1) {
        CHECK(oldTags[0].area == "HR");
        CHECK(oldTags[0].opc_item == "Old.Tag");
    }
    remove(oldExport);

    // Unknown area in CSV is rejected without changing destination tags.
    const char* badAreaCsv = "test_validation_bad_area.csv";
    {
        std::ofstream out(badAreaCsv, std::ios::out | std::ios::binary | std::ios::trunc);
        out << "address;type;readonly;max_limit;fault_mode;fault_value;opc_item;description;enabled;span;address_range;area\n";
        out << "0;16-bit;0;100;hold_last;0;Bad.Area;Desc;1;1;0;Moon\n";
    }
    std::vector<TagMapping> untouchedArea;
    CHECK(!ImportTagsCsv(badAreaCsv, untouchedArea, err));
    CHECK(Contains(err, "unsupported area"));
    CHECK(untouchedArea.empty());
    remove(badAreaCsv);
}

static void TestConfigIniLoading() {
    const char* path = "test_validation_config.ini";
    {
        std::ofstream out(path, std::ios::out | std::ios::binary | std::ios::trunc);
        // UTF-8 BOM and CRLF line endings, as produced by some editors.
        out << "\xEF\xBB\xBF";
        out << "[general]\r\n";
        out << "opc_prog_id=Test.Server.1\r\n";
        out << "com_port=COM1\r\n";
        out << "baud_rate=9600\r\n";
        out << "data_bits=8\r\n";
        out << "stop_bits=1\r\n";
        out << "parity=N\r\n";
        out << "slave_id=1\r\n";
        out << "poll_interval_ms=1000\r\n";
        out << "log_file=opcda_modbus.log\r\n\r\n";
        out << "[tag]\r\n";
        out << "value=0;16-bit;0;100;hold_last;0;Tag.A;First description;1\r\n\r\n";
        // Corrupted row from older builds (empty type, COM1 leaked into max).
        out << "[tag]\r\n";
        out << "value=0;;0;COM1;hold_last;0;Tag.Corrupt;garbage;1\r\n\r\n";
        // 2-register row at 65535 is out of range and must be skipped.
        out << "[tag]\r\n";
        out << "value=65535;32-bit;0;100;hold_last;0;Tag.Edge;edge;1\r\n\r\n";
        out << "[tag]\r\n";
        out << "value=10;32-bit;1;1000;above_max;1001;Tag.B;Second desc;0;IR\r\n";
    }

    AppConfig cfg;
    CHECK(cfg.load(path));
    CHECK(cfg.opc_prog_id == "Test.Server.1");
    CHECK(cfg.com_port == "COM1");
    CHECK(cfg.tags.size() == 2);
    if (cfg.tags.size() == 2) {
        CHECK(cfg.tags[0].address == 0);
        CHECK(cfg.tags[0].type == "16-bit");
        CHECK(cfg.tags[0].area == "HR"); // old 0.4.0 row without area field
        CHECK(cfg.tags[0].max_limit == "100");
        CHECK(cfg.tags[0].fault_mode == "hold_last");
        CHECK(cfg.tags[0].fault_value == "0");
        CHECK(cfg.tags[0].opc_item == "Tag.A");
        CHECK(cfg.tags[0].description == "First description");
        CHECK(cfg.tags[0].enabled == true);
        CHECK(cfg.tags[1].address == 10);
        CHECK(cfg.tags[1].type == "32-bit");
        CHECK(cfg.tags[1].area == "IR");
        CHECK(cfg.tags[1].readonly == true);
        CHECK(cfg.tags[1].max_limit == "1000");
        CHECK(cfg.tags[1].fault_mode == "above_max");
        CHECK(cfg.tags[1].fault_value == "1001");
        CHECK(cfg.tags[1].opc_item == "Tag.B");
        CHECK(cfg.tags[1].description == "Second desc");
        CHECK(cfg.tags[1].enabled == false);
    }
    CHECK(cfg.validate().empty());

    // Save/load round-trip keeps all fields including area.
    const char* saved = "test_validation_config_saved.ini";
    CHECK(cfg.save(saved));
    {
        std::ifstream in(saved, std::ios::in | std::ios::binary);
        std::ostringstream ss;
        ss << in.rdbuf();
        std::string txt = ss.str();
        in.close();
        CHECK(txt.find(";IR\r\n") != std::string::npos || txt.find(";IR\n") != std::string::npos);
        CHECK(txt.find(";HR\r\n") != std::string::npos || txt.find(";HR\n") != std::string::npos);
    }
    AppConfig cfg2;
    CHECK(cfg2.load(saved));
    CHECK(cfg2.tags.size() == 2);
    if (cfg2.tags.size() == 2) {
        CHECK(cfg2.tags[0].area == "HR");
        CHECK(cfg2.tags[1].address == 10 && cfg2.tags[1].type == "32-bit");
        CHECK(cfg2.tags[1].area == "IR");
        CHECK(cfg2.tags[1].description == "Second desc");
        CHECK(cfg2.tags[1].enabled == false);
    }
    remove(path);
    remove(saved);
}

static void TestSpan64AndFaultModes() {
    std::string err;
    // 64-bit span 4: 65532 start valid, 65533 invalid.
    TagMapping top64;
    top64.address = 65532; top64.type = "64-bit"; top64.readonly = false;
    top64.max_limit = "1"; top64.fault_mode = "hold_last"; top64.fault_value = "0";
    top64.opc_item = "Top64"; top64.description = ""; top64.enabled = true; top64.area = "HR";
    CHECK(ValidateTagMappingEdit(std::vector<TagMapping>(), -1, top64, err));
    TagMapping bad64 = top64;
    bad64.address = 65533;
    CHECK(!ValidateTagMappingEdit(std::vector<TagMapping>(), -1, bad64, err));
    CHECK(Contains(err, "65532") || Contains(err, "exceeds 65535"));

    // 64-bit same-area overlap is rejected.
    {
        std::vector<TagMapping> rows;
        rows.push_back(top64);
        TagMapping ov = top64;
        ov.opc_item = "Top64b";
        ov.address = 65530; // 65530..65533 overlaps top64 65532..65535 within HR, in bounds
        CHECK(!ValidateTagMappingEdit(rows, -1, ov, err));
        CHECK(Contains(err, "overlaps row"));
    }

    // fault_mode accepts zero/fault_value and rejects bogus.
    TagMapping fm = top64;
    fm.fault_mode = "zero";
    CHECK(ValidateTagMappingEdit(std::vector<TagMapping>(), -1, fm, err));
    fm.fault_mode = "fault_value";
    CHECK(ValidateTagMappingEdit(std::vector<TagMapping>(), -1, fm, err));
    fm.fault_mode = "bogus";
    CHECK(!ValidateTagMappingEdit(std::vector<TagMapping>(), -1, fm, err));
    CHECK(Contains(err, "Invalid fault mode"));

    // 64-bit CSV round-trip (export then import preserves type/address/area).
    {
        std::vector<TagMapping> tags;
        TagMapping a;
        a.address = 100; a.type = "64-bit"; a.readonly = false;
        a.max_limit = "1.7976931348623157e+308"; a.fault_mode = "above_max";
        a.fault_value = "0"; a.opc_item = "Db.Tag"; a.description = "Double";
        a.enabled = true; a.area = "Coil";
        tags.push_back(a);
        TagMapping b;
        b.address = 200; b.type = "BOOL"; b.readonly = true;
        b.max_limit = "1"; b.fault_mode = "zero"; b.fault_value = "0";
        b.opc_item = "Coil.Bit"; b.description = "Bit";
        b.enabled = false; b.area = "Coil";
        tags.push_back(b);

        const char* path = "test_validation_64.csv";
        CHECK(ExportTagsCsv(path, tags, err));
        std::vector<TagMapping> loaded;
        CHECK(ImportTagsCsv(path, loaded, err));
        CHECK(loaded.size() == 2);
        if (loaded.size() == 2) {
            CHECK(loaded[0].type == "64-bit");
            CHECK(loaded[0].address == 100);
            CHECK(loaded[0].area == "Coil");
            CHECK(loaded[0].fault_mode == "above_max");
            int span = 0;
            CHECK(IsKnownMappingType(loaded[0].type, span) && span == 4);
            CHECK(loaded[1].type == "BOOL");
            CHECK(loaded[1].area == "Coil");
            CHECK(loaded[1].enabled == false);
        }
        remove(path);
    }
}

static void TestConfigIni64AndFaultModes() {
    const char* path = "test_validation_config_64.ini";
    {
        std::ofstream out(path, std::ios::out | std::ios::binary | std::ios::trunc);
        out << "[general]\r\n";
        out << "opc_prog_id=Test.Server.2\r\n";
        out << "[tag]\r\n";
        out << "value=100;64-bit;0;1.7976931348623157e+308;zero;0;D64;Double;1;Coil\r\n\r\n";
        out << "[tag]\r\n";
        out << "value=200;64-bit;0;1;fault_value;12345;D64b;Double2;0;HR\r\n\r\n";
        // 64-bit at 65533 spans 65533..65536 and must be skipped.
        out << "[tag]\r\n";
        out << "value=65533;64-bit;0;1;hold_last;0;Bad64;Bad;1;HR\r\n\r\n";
    }
    AppConfig cfg;
    CHECK(cfg.load(path));
    CHECK(cfg.tags.size() == 2);
    if (cfg.tags.size() == 2) {
        CHECK(cfg.tags[0].address == 100);
        CHECK(cfg.tags[0].type == "64-bit");
        CHECK(cfg.tags[0].area == "Coil");
        CHECK(cfg.tags[0].fault_mode == "zero");
        CHECK(cfg.tags[0].fault_value == "0");
        CHECK(cfg.tags[1].address == 200);
        CHECK(cfg.tags[1].type == "64-bit");
        CHECK(cfg.tags[1].area == "HR");
        CHECK(cfg.tags[1].fault_mode == "fault_value");
        CHECK(cfg.tags[1].fault_value == "12345");
        CHECK(cfg.tags[1].enabled == false);
    }
    // Save/load round-trip preserves 64-bit and the new fault modes.
    const char* saved = "test_validation_config_64_saved.ini";
    CHECK(cfg.save(saved));
    AppConfig cfg2;
    CHECK(cfg2.load(saved));
    CHECK(cfg2.tags.size() == 2);
    if (cfg2.tags.size() == 2) {
        CHECK(cfg2.tags[0].type == "64-bit" && cfg2.tags[0].area == "Coil" &&
              cfg2.tags[0].fault_mode == "zero");
        CHECK(cfg2.tags[1].type == "64-bit" && cfg2.tags[1].area == "HR" &&
              cfg2.tags[1].fault_mode == "fault_value" &&
              cfg2.tags[1].fault_value == "12345");
    }
    remove(path);
    remove(saved);
}

static void TestTagRangeReport() {
    std::vector<TagMapping> rows;
    std::vector<TagRangeIssue> issues;

    // Areas are independent: HR 0 and Coil 0 do not overlap.
    rows.clear();
    rows.push_back(MakeRow(0, "BOOL", "Hr0"));
    TagMapping coil0 = MakeRow(0, "BOOL", "Coil0");
    coil0.area = "Coil";
    rows.push_back(coil0);
    CHECK(BuildTagRangeReport(rows, issues));
    CHECK(issues.size() == 2);
    if (issues.size() == 2) {
        CHECK(!issues[0].error && issues[0].status == "OK");
        CHECK(!issues[1].error && issues[1].status == "OK");
        CHECK(issues[0].area == "HR" && issues[1].area == "Coil");
    }

    // 64-bit span 4 at 0 (0..3) overlaps a 32-bit tag at 2 (2..3).
    rows.clear();
    rows.push_back(MakeRow(0, "64-bit", "D64"));
    rows.push_back(MakeRow(2, "32-bit", "Wide"));
    CHECK(BuildTagRangeReport(rows, issues));
    CHECK(issues.size() == 2);
    if (issues.size() == 2) {
        CHECK(issues[0].span == 4 && issues[0].end == 3);
        CHECK(issues[1].span == 2 && issues[1].end == 3);
        CHECK(issues[0].error && issues[1].error);
        CHECK(Contains(issues[0].status, "Overlap with row 2"));
        CHECK(Contains(issues[1].status, "Overlap with row 1"));
    }

    // 64-bit at 65533 exceeds 65535.
    rows.clear();
    rows.push_back(MakeRow(65533, "64-bit", "Late64"));
    CHECK(BuildTagRangeReport(rows, issues));
    CHECK(issues.size() == 1 && issues[0].error);
    CHECK(Contains(issues[0].status, "exceeds 65535"));

    // Last valid 64-bit start (65532) and 32-bit at the very end in another area.
    rows.clear();
    rows.push_back(MakeRow(65532, "64-bit", "Last64"));
    rows.push_back(MakeRow(65534, "32-bit", "Last32IR"));
    rows[1].area = "IR";
    CHECK(BuildTagRangeReport(rows, issues));
    CHECK(issues.size() == 2);
    if (issues.size() == 2) {
        CHECK(!issues[0].error && issues[0].end == 65535);
        CHECK(!issues[1].error && issues[1].end == 65535);
    }

    // Invalid type is reported, not silently treated as one register.
    rows.clear();
    rows.push_back(MakeRow(10, "WIDGET", "BadType"));
    CHECK(BuildTagRangeReport(rows, issues));
    CHECK(issues.size() == 1 && issues[0].error);
    CHECK(Contains(issues[0].status, "Invalid type"));
}

static void TestRegisterMapAreaAndCollisions() {
    std::string err;

    // HR 0 and Coil 0 (plus HR 1..10 and 64-bit spans) are valid: data areas
    // are independent address spaces, matching BuildTagRangeReport().
    {
        std::vector<TagMapping> rows;
        rows.push_back(MakeRow(0, "BOOL", "HrZero"));
        TagMapping coil0 = MakeRow(0, "BOOL", "CoilZero");
        coil0.area = "Coil";
        rows.push_back(coil0);
        rows.push_back(MakeRow(1, "16-bit", "HrOne"));
        rows.push_back(MakeRow(2, "16-bit", "HrTwo"));
        rows.push_back(MakeRow(3, "16-bit", "HrThree"));
        rows.push_back(MakeRow(4, "16-bit", "HrFour"));
        rows.push_back(MakeRow(5, "16-bit", "HrFive"));
        rows.push_back(MakeRow(6, "16-bit", "HrSix"));
        rows.push_back(MakeRow(7, "16-bit", "HrSeven"));
        rows.push_back(MakeRow(8, "16-bit", "HrEight"));
        rows.push_back(MakeRow(9, "16-bit", "HrNine"));
        rows.push_back(MakeRow(10, "16-bit", "HrTen"));
        TagMapping d64 = MakeRow(0, "64-bit", "HrD64");
        d64.area = "IR";
        rows.push_back(d64);

        CHECK(ValidateTagMappings(rows, err));
        RegisterMap rm;
        CHECK(BuildRegisterMapFromTags(rows, rm, err));
        CHECK(err.empty());
        CHECK(rm.entries().size() == rows.size());
        if (rm.entries().size() == rows.size()) {
            CHECK(rm.entries()[0].area == "HR");
            CHECK(rm.entries()[1].area == "Coil");
            CHECK(rm.entries()[1].address == 0);
            CHECK(rm.entries().back().area == "IR");
            CHECK(rm.entries().back().type == RT_DOUBLE);
        }
    }

    // 64-bit span 4 at HR 0 (0..3) + 32-bit at HR 4 (4..5) is valid;
    // overlapping HR 2 must fail with area/range/row details.
    {
        std::vector<TagMapping> rows;
        rows.push_back(MakeRow(0, "64-bit", "Double0"));
        rows.push_back(MakeRow(4, "32-bit", "Word4"));
        CHECK(ValidateTagMappings(rows, err));
        RegisterMap rm;
        CHECK(BuildRegisterMapFromTags(rows, rm, err));
        CHECK(rm.entries().size() == 2);

        TagMapping overlap = MakeRow(2, "16-bit", "Overlap2");
        rows.push_back(overlap);
        CHECK(!ValidateTagMappings(rows, err));
        // ValidateTagMappings scans rows in order, so it reports row 1 vs row 3.
        CHECK(Contains(err, "Row 1"));
        CHECK(Contains(err, "overlaps row 3"));
        CHECK(Contains(err, "0-3"));
        CHECK(Contains(err, "Overlap2"));

        RegisterMap rm2;
        CHECK(!BuildRegisterMapFromTags(rows, rm2, err));
        CHECK(Contains(err, "Row 3"));
        CHECK(Contains(err, "HR"));
        CHECK(Contains(err, "0-3"));
        CHECK(Contains(err, "row 1"));
        CHECK(Contains(err, "Double0"));
    }

    // Same numeric ranges in different areas never collide.
    {
        std::vector<TagMapping> rows;
        const char* areas[4] = { "HR", "IR", "Coil", "Discrete" };
        for (int i = 0; i < 4; ++i) {
            TagMapping t = MakeRow(0, "64-bit", (std::string("D64_") + areas[i]).c_str());
            t.area = areas[i];
            rows.push_back(t);
        }
        CHECK(ValidateTagMappings(rows, err));
        RegisterMap rm;
        CHECK(BuildRegisterMapFromTags(rows, rm, err));
        CHECK(rm.entries().size() == 4);
        // A second row inside HR 0..3 collides only with HR.
        rows.push_back(MakeRow(3, "16-bit", "HrOverlap"));
        CHECK(!BuildRegisterMapFromTags(rows, rm, err));
        CHECK(Contains(err, "Row 5"));
        CHECK(Contains(err, "HR"));
        CHECK(Contains(err, "overlaps row 1"));
        CHECK(!Contains(err, "Coil"));
    }

    // Bounds strictly follow span per area: 64-bit max start 65532, 32-bit 65534.
    {
        std::vector<TagMapping> rows;
        TagMapping ok64 = MakeRow(65532, "64-bit", "Last64");
        ok64.area = "Coil";
        rows.push_back(ok64);
        RegisterMap rm;
        CHECK(ValidateTagMappings(rows, err));
        CHECK(BuildRegisterMapFromTags(rows, rm, err));

        rows[0].address = 65533;
        CHECK(!ValidateTagMappings(rows, err));
        CHECK(!BuildRegisterMapFromTags(rows, rm, err));
        CHECK(Contains(err, "Row 1"));
        CHECK(Contains(err, "Coil"));
        CHECK(Contains(err, "65533-65536"));
        CHECK(Contains(err, "exceeds 65535"));
        CHECK(Contains(err, "65532"));

        std::vector<TagMapping> rows32;
        TagMapping bad32 = MakeRow(65535, "32-bit", "Bad32");
        bad32.area = "Discrete";
        rows32.push_back(bad32);
        CHECK(!BuildRegisterMapFromTags(rows32, rm, err));
        CHECK(Contains(err, "Discrete"));
        CHECK(Contains(err, "exceeds 65535"));
        CHECK(Contains(err, "65534"));
    }

    // Invalid type/area and disabled-only configurations are rejected.
    {
        std::vector<TagMapping> rows;
        rows.push_back(MakeRow(0, "WIDGET", "BadType"));
        RegisterMap rm;
        CHECK(!BuildRegisterMapFromTags(rows, rm, err));
        CHECK(Contains(err, "Row 1"));
        CHECK(Contains(err, "unsupported type"));
        CHECK(Contains(err, "WIDGET"));

        rows.clear();
        TagMapping badArea = MakeRow(0, "16-bit", "BadArea");
        badArea.area = "Bogus";
        rows.push_back(badArea);
        CHECK(!BuildRegisterMapFromTags(rows, rm, err));
        CHECK(Contains(err, "Row 1"));
        CHECK(Contains(err, "unsupported data area"));
        CHECK(Contains(err, "Bogus"));

        rows.clear();
        TagMapping disabled = MakeRow(0, "16-bit", "Disabled");
        disabled.enabled = false;
        rows.push_back(disabled);
        CHECK(!BuildRegisterMapFromTags(rows, rm, err));
        CHECK(Contains(err, "no enabled tags"));
    }

    // Direct RegisterMap entry API: areas independent, descriptive collision.
    {
        RegisterMap rm;
        RegisterEntry a;
        a.address = 0;
        a.type = RT_BOOL;
        a.area = "HR";
        a.max_limit = 1.0;
        a.fault_mode = "hold_last";
        a.opc_item = "Hr.Bool0";
        CHECK(rm.addEntry(a, err));
        RegisterEntry b = a;
        b.area = "Coil";
        b.opc_item = "Coil.Bool0";
        CHECK(rm.addEntry(b, err));
        RegisterEntry c = a;
        c.address = 1;
        c.type = RT_32;
        c.opc_item = "Hr.Word1";
        CHECK(rm.addEntry(c, err));
        // Legacy empty area defaults to HR and collides with HR 0.
        RegisterEntry d = a;
        d.area = "";
        d.opc_item = "Legacy.Hr0";
        CHECK(!rm.addEntry(d, err));
        CHECK(Contains(err, "HR"));
        CHECK(Contains(err, "overlaps row 1"));
        CHECK(Contains(err, "Hr.Bool0"));
        // Coil 0..1 overlaps Coil 0 but not HR.
        RegisterEntry e = a;
        e.area = "Coil";
        e.type = RT_32;
        e.opc_item = "Coil.Word0";
        CHECK(!rm.addEntry(e, err));
        CHECK(Contains(err, "Coil"));
        CHECK(Contains(err, "overlaps row 2"));
        CHECK(Contains(err, "Coil.Bool0"));
    }
}

static void TestMainLayoutGeometry() {
    UiLayoutMetrics m;
    m.lineH = 16; m.editH = 26; m.btnH = 30; m.gap = 5; m.margin = 9;
    m.logH = 160; m.counterH = 22; m.padX = 16;
    int labelW[UI_LBL_COUNT] = { 80, 55, 35, 30, 30, 40, 55, 105, 30, 50 };
    int btnW[UI_BTN_COUNT] = {
        95, 90, 130, 85, 120, 75, 75, 85, 80, 90, 95,
        110, 105, 100, 70, 120
    };

    int minW = 0, minH = 0;
    ComputeMinClientSize(m, labelW, btnW, minW, minH);
    CHECK(minW >= 640);
    CHECK(minH >= UiListTop(m) + UiMinListHeight(m) + UiBottomFixedHeight(m));

    UiMainLayout small;
    ComputeMainLayout(m, minW, minH, labelW, btnW, small);
    // At the derived minimum size every zone still fits, the table keeps its
    // minimum height, and the OPC combobox keeps its minimum usable width.
    CHECK(small.tagList.h >= UiMinListHeight(m));
    CHECK(small.opcCombo.w >= UiMinOpcComboWidth());
    CHECK(small.listServersBtn.x >= 0);
    CHECK(small.areaMapBtn.x + small.areaMapBtn.w <= minW - m.margin);
    CHECK(small.tagList.x == m.margin);
    CHECK(small.tagList.x + small.tagList.w == minW - m.margin);
    CHECK(small.counter.y + small.counter.h == minH - m.margin);
    CHECK(small.logEdit.h == m.logH);
    CHECK(small.counter.y == small.logEdit.y + small.logEdit.h + m.gap);
    CHECK(small.saveBtn.y + small.saveBtn.h + m.gap ==
          small.serviceLabel.y - (m.btnH - m.lineH) / 2);
    CHECK(small.installBtn.y == small.serviceLabel.y - (m.btnH - m.lineH) / 2);
    CHECK(small.logEdit.y + small.logEdit.h + m.gap == small.counter.y);
}

static void TestMainLayoutResponsive() {
    UiLayoutMetrics m;
    m.lineH = 16; m.editH = 26; m.btnH = 30; m.gap = 5; m.margin = 9;
    m.logH = 160; m.counterH = 22; m.padX = 16;
    int labelW[UI_LBL_COUNT] = { 80, 55, 35, 30, 30, 40, 55, 105, 30, 50 };
    int btnW[UI_BTN_COUNT] = {
        95, 90, 130, 85, 120, 75, 75, 85, 80, 90, 95,
        110, 105, 100, 70, 120
    };
    UiMainLayout a, b, c;
    ComputeMainLayout(m, 900, 700, labelW, btnW, a);
    ComputeMainLayout(m, 1220, 700, labelW, btnW, b);
    ComputeMainLayout(m, 1220, 900, labelW, btnW, c);

    // Wider window: only the OPC input/combo stretches; fixed buttons keep
    // their size and move with the right edge.
    CHECK(b.opcCombo.w - a.opcCombo.w == 320);
    CHECK(b.listServersBtn.w == a.listServersBtn.w);
    CHECK(b.listServersBtn.x - a.listServersBtn.x == 320);
    CHECK(b.areaMapBtn.x + b.areaMapBtn.w == 1220 - m.margin);
    CHECK(b.opcLabel.x == a.opcLabel.x && b.opcLabel.y == a.opcLabel.y);
    CHECK(b.parityCombo.x == a.parityCombo.x);

    // Taller window: the ListView absorbs all extra height; top and bottom
    // zones keep their fixed heights and stay anchored to their edges.
    CHECK(c.tagList.y == b.tagList.y);
    CHECK(c.tagList.h - b.tagList.h == 200);
    CHECK(c.addBtn.y == b.addBtn.y + 200);
    CHECK(c.addBtn.y == c.tagList.y + c.tagList.h + m.gap);
    CHECK(c.addBtn.h == m.btnH);
    CHECK(c.serviceLabel.y == b.serviceLabel.y + 200);
    CHECK(c.installBtn.y == b.installBtn.y + 200);
    CHECK(c.logEdit.y == b.logEdit.y + 200);
    CHECK(c.logEdit.h == m.logH);
    CHECK(c.counter.y == b.counter.y + 200);
    CHECK(c.counter.y + c.counter.h == 900 - m.margin);

    // Table action buttons stay in a compact left-aligned row with fixed gap
    // and font-derived height (never stretched proportionally).
    CHECK(c.addBtn.x == m.margin);
    CHECK(c.editBtn.x == c.addBtn.x + c.addBtn.w + m.gap);
    CHECK(c.removeBtn.x == c.editBtn.x + c.editBtn.w + m.gap);
    CHECK(c.loadBtn.x == c.removeBtn.x + c.removeBtn.w + m.gap);
    CHECK(c.exportBtn.x == c.loadBtn.x + c.loadBtn.w + m.gap);
    CHECK(c.saveBtn.x == c.exportBtn.x + c.exportBtn.w + m.gap);
    CHECK(c.addBtn.w == btnW[UI_BTN_ADD]);
    CHECK(c.addBtn.h == m.btnH);
    CHECK(c.saveBtn.x + c.saveBtn.w < 1220 - m.margin);
}

int main() {
    TestMainLayoutGeometry();
    TestMainLayoutResponsive();
    TestOutOfBoundsAt65535();
    TestSpanOverlaps();
    TestIncompatibleTypeChange();
    TestCsvEscapingAndRoundTrip();
    TestConfigIniLoading();
    TestConfigIni64AndFaultModes();
    TestSpan64AndFaultModes();
    TestTagRangeReport();
    TestRegisterMapAreaAndCollisions();

    if (g_failures != 0) {
        fprintf(stderr, "Validation tests FAILED: %d\n", g_failures);
        return 1;
    }
    printf("All validation/CSV tests passed\n");
    return 0;
}
