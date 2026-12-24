#ifndef CSV_PARSER_H
#define CSV_PARSER_H

#include <string>
#include "register_map.h"

namespace CsvParser {
    bool parseFile(const std::string& path, RegisterMap& rm, std::string& err);
    bool writeFile(const std::string& path, const RegisterMap& rm, std::string& err);
}

#endif // CSV_PARSER_H