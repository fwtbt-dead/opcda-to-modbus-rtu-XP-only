#include "csv_parser.h"

namespace CsvParser {
    bool parseFile(const std::string& path, RegisterMap& rm, std::string& err) {
        return rm.importFromCsv(path, err);
    }
    bool writeFile(const std::string& path, const RegisterMap& rm, std::string& err) {
        return rm.exportToCsv(path, err);
    }
}