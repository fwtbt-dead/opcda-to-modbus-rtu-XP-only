#include "tag_csv.h"
#include "tag_validate.h"
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <stdio.h>

static std::string Trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static std::string LowerAscii(const std::string& s) {
    std::string out = s;
    for (size_t i = 0; i < out.size(); ++i) {
        if (out[i] >= 'A' && out[i] <= 'Z') out[i] = (char)(out[i] - 'A' + 'a');
    }
    return out;
}

std::string CsvEscapeField(const std::string& value, char delimiter) {
    bool needQuote = false;
    if (!value.empty()) {
        if (value[0] == ' ' || value[0] == '\t' ||
            value[value.size() - 1] == ' ' || value[value.size() - 1] == '\t') {
            needQuote = true;
        }
    }
    for (size_t i = 0; i < value.size() && !needQuote; ++i) {
        char c = value[i];
        if (c == delimiter || c == '"' || c == '\r' || c == '\n') needQuote = true;
    }
    if (!needQuote) return value;

    std::string out;
    out.reserve(value.size() + 2);
    out += '"';
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '"') out += '"';
        out += value[i];
    }
    out += '"';
    return out;
}

bool ParseCsvFile(const std::string& path,
                  std::vector<std::vector<std::string> >& rows,
                  std::vector<int>& lineNumbers,
                  std::string& err) {
    rows.clear();
    lineNumbers.clear();
    err.clear();

    std::ifstream in(path.c_str(), std::ios::in | std::ios::binary);
    if (!in) {
        err = "cannot open file: " + path;
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string data = ss.str();
    if (data.size() >= 3 &&
        (unsigned char)data[0] == 0xEF &&
        (unsigned char)data[1] == 0xBB &&
        (unsigned char)data[2] == 0xBF) {
        data.erase(0, 3);
    }

    const char delimiter = ';';
    size_t i = 0;
    int line = 1;
    while (i < data.size()) {
        int recordLine = line;
        std::vector<std::string> record;
        bool recordHasData = false;
        bool endRecord = false;
        while (!endRecord) {
            std::string field;
            bool quoted = false;
            if (i < data.size() && data[i] == '"') {
                quoted = true;
                recordHasData = true;
                ++i;
                bool closed = false;
                while (i < data.size()) {
                    char c = data[i++];
                    if (c == '"') {
                        if (i < data.size() && data[i] == '"') {
                            field += '"';
                            ++i;
                        } else {
                            closed = true;
                            break;
                        }
                    } else {
                        if (c == '\n') ++line;
                        field += c;
                    }
                }
                if (!closed) {
                    char buf[64];
                    sprintf(buf, "line %d: unterminated quoted field", recordLine);
                    err = buf;
                    return false;
                }
                // Allow optional spaces between closing quote and delimiter.
                while (i < data.size() && (data[i] == ' ' || data[i] == '\t')) ++i;
                if (i < data.size() && data[i] != delimiter && data[i] != '\r' && data[i] != '\n') {
                    char buf[96];
                    sprintf(buf, "line %d: unexpected character after closing quote", recordLine);
                    err = buf;
                    return false;
                }
            } else {
                while (i < data.size() && data[i] != delimiter && data[i] != '\r' && data[i] != '\n') {
                    field += data[i++];
                }
                if (!field.empty()) recordHasData = true;
            }
            record.push_back(field);
            (void)quoted;

            if (i < data.size() && data[i] == delimiter) {
                ++i;
                recordHasData = true;
                continue;
            }
            if (i < data.size() && data[i] == '\r') {
                ++i;
                if (i < data.size() && data[i] == '\n') ++i;
                ++line;
            } else if (i < data.size() && data[i] == '\n') {
                ++i;
                ++line;
            }
            endRecord = true;
        }
        if (recordHasData && !(record.size() == 1 && Trim(record[0]).empty())) {
            rows.push_back(record);
            lineNumbers.push_back(recordLine);
        }
    }
    return true;
}

static std::string FieldAt(const std::vector<std::string>& rec, size_t idx) {
    return idx < rec.size() ? rec[idx] : "";
}

static bool ParseIntStrict(const std::string& s, int& out) {
    std::string v = Trim(s);
    if (v.empty()) return false;
    char* end = NULL;
    long n = strtol(v.c_str(), &end, 10);
    while (end && (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')) ++end;
    if (end == v.c_str() || (end && *end != '\0')) return false;
    if (n < -2147483647L || n > 2147483647L) return false;
    out = (int)n;
    return true;
}

static bool ParseDoubleStrict(const std::string& s, double& out) {
    std::string v = Trim(s);
    if (v.empty()) return false;
    char* end = NULL;
    double d = strtod(v.c_str(), &end);
    while (end && (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')) ++end;
    if (end == v.c_str() || (end && *end != '\0')) return false;
    if (d != d) return false;
    out = d;
    return true;
}

bool ExportTagsCsv(const std::string& path,
                   const std::vector<TagMapping>& tags,
                   std::string& err) {
    err.clear();
    std::string verr;
    if (!ValidateTagMappings(tags, verr)) {
        err = "validation failed: " + verr;
        return false;
    }

    std::ofstream out(path.c_str(), std::ios::out | std::ios::binary | std::ios::trunc);
    if (!out) {
        err = "cannot open file for writing: " + path;
        return false;
    }
    out << "address;type;readonly;max_limit;fault_mode;fault_value;opc_item;description;enabled;span;address_range;area\r\n";
    const char sep = ';';
    for (size_t i = 0; i < tags.size(); ++i) {
        const TagMapping& t = tags[i];
        int span = 1;
        IsKnownMappingType(t.type, span);
        char range[48];
        if (span == 1) sprintf(range, "%d", t.address);
        else sprintf(range, "%d-%d", t.address, t.address + span - 1);
        char addr[32];
        sprintf(addr, "%d", t.address);
        char spanBuf[16];
        sprintf(spanBuf, "%d", span);

        std::vector<std::string> fields;
        fields.push_back(addr);
        fields.push_back(t.type);
        fields.push_back(t.readonly ? "1" : "0");
        fields.push_back(t.max_limit);
        fields.push_back(t.fault_mode);
        fields.push_back(t.fault_value);
        fields.push_back(t.opc_item);
        fields.push_back(t.description);
        fields.push_back(t.enabled ? "1" : "0");
        fields.push_back(spanBuf);
        fields.push_back(range);
        fields.push_back(EffectiveTagArea(t.area));
        for (size_t k = 0; k < fields.size(); ++k) {
            if (k != 0) out << sep;
            out << CsvEscapeField(fields[k], sep);
        }
        out << "\r\n";
    }
    if (!out) {
        err = "write failed: " + path;
        return false;
    }
    return true;
}

bool ImportTagsCsv(const std::string& path,
                   std::vector<TagMapping>& tags,
                   std::string& err) {
    err.clear();
    std::vector<std::vector<std::string> > rows;
    std::vector<int> lineNumbers;
    if (!ParseCsvFile(path, rows, lineNumbers, err)) return false;
    if (rows.empty()) {
        err = "CSV file is empty";
        return false;
    }

    // Column map. Legacy order is the default when there is no header.
    int cAddr = 0, cType = 1, cRo = 2, cMax = 3, cMode = 4, cFault = 5;
    int cItem = 6, cDesc = 7, cEnabled = -1, cArea = -1;
    size_t dataStart = 0;

    bool isHeader = false;
    for (size_t i = 0; i < rows[0].size(); ++i) {
        if (LowerAscii(Trim(rows[0][i])) == "address") { isHeader = true; break; }
    }
    if (isHeader) {
        cAddr = cType = cRo = cMax = cMode = cFault = cItem = cDesc = cEnabled = cArea = -1;
        for (size_t i = 0; i < rows[0].size(); ++i) {
            std::string h = LowerAscii(Trim(rows[0][i]));
            if (h == "address") cAddr = (int)i;
            else if (h == "type") cType = (int)i;
            else if (h == "readonly" || h == "ro") cRo = (int)i;
            else if (h == "max_limit" || h == "max") cMax = (int)i;
            else if (h == "fault_mode") cMode = (int)i;
            else if (h == "fault_value") cFault = (int)i;
            else if (h == "opc_item" || h == "opc item") cItem = (int)i;
            else if (h == "description") cDesc = (int)i;
            else if (h == "enabled" || h == "en") cEnabled = (int)i;
            else if (h == "area" || h == "reg_area" || h == "reg area" ||
                     h == "data_area" || h == "data area") cArea = (int)i;
            // span/regs and address_range are derived and ignored on import.
        }
        if (cAddr < 0 || cType < 0) {
            err = "CSV header must contain address and type columns";
            return false;
        }
        dataStart = 1;
    }

    std::vector<TagMapping> parsed;
    for (size_t r = dataStart; r < rows.size(); ++r) {
        const std::vector<std::string>& rec = rows[r];
        int line = lineNumbers[r];
        char prefix[32];
        sprintf(prefix, "line %d: ", line);

        if (cAddr >= (int)rec.size() || cType >= (int)rec.size()) {
            err = std::string(prefix) + "too few columns (address and type required)";
            return false;
        }
        TagMapping t;
        if (!ParseIntStrict(FieldAt(rec, (size_t)cAddr), t.address)) {
            err = std::string(prefix) + "bad address";
            return false;
        }
        t.type = Trim(FieldAt(rec, (size_t)cType));
        int span = 0;
        if (!IsKnownMappingType(t.type, span)) {
            err = std::string(prefix) + "unsupported type '" + t.type + "'";
            return false;
        }
        if (cRo >= 0) {
            std::string v = LowerAscii(Trim(FieldAt(rec, (size_t)cRo)));
            t.readonly = (v == "1" || v == "true" || v == "yes");
        } else {
            t.readonly = false;
        }
        double maxVal = 0.0;
        if (cMax >= 0) {
            if (!ParseDoubleStrict(FieldAt(rec, (size_t)cMax), maxVal)) {
                err = std::string(prefix) + "bad max_limit";
                return false;
            }
            t.max_limit = Trim(FieldAt(rec, (size_t)cMax));
        } else {
            t.max_limit = "0";
        }
        double faultVal = 0.0;
        if (cFault >= 0) {
            std::string fv = Trim(FieldAt(rec, (size_t)cFault));
            if (!fv.empty()) {
                if (!ParseDoubleStrict(fv, faultVal)) {
                    err = std::string(prefix) + "bad fault_value";
                    return false;
                }
                t.fault_value = fv;
            } else {
                t.fault_value = "0";
            }
        } else {
            t.fault_value = "0";
        }
        if (cMode >= 0) {
            t.fault_mode = Trim(FieldAt(rec, (size_t)cMode));
            if (t.fault_mode.empty()) t.fault_mode = "hold_last";
        } else {
            t.fault_mode = "hold_last";
        }
        if (cItem >= 0) t.opc_item = FieldAt(rec, (size_t)cItem);
        if (cDesc >= 0) t.description = FieldAt(rec, (size_t)cDesc);
        if (cEnabled >= 0) {
            std::string v = LowerAscii(Trim(FieldAt(rec, (size_t)cEnabled)));
            t.enabled = !(v == "0" || v == "false" || v == "no");
        } else {
            t.enabled = true;
        }
        if (cArea >= 0) {
            std::string rawArea = Trim(FieldAt(rec, (size_t)cArea));
            if (rawArea.empty()) {
                t.area = "HR";
            } else {
                std::string norm = NormalizeTagArea(rawArea);
                if (norm.empty()) {
                    err = std::string(prefix) + "unsupported area '" + rawArea +
                          "' (allowed: HR, IR, Coil, Discrete)";
                    return false;
                }
                t.area = norm;
            }
        } else {
            // Old CSV files without area default to safe HR.
            t.area = "HR";
        }
        parsed.push_back(t);
    }

    std::string verr;
    if (!ValidateTagMappings(parsed, verr)) {
        err = verr;
        return false;
    }
    tags.swap(parsed);
    return true;
}
