#ifndef TAG_CSV_H
#define TAG_CSV_H

#include <string>
#include <vector>
#include "config.h"

// Escape one CSV field for the given delimiter (';'). Quotes are doubled and
// the field is wrapped when it contains a delimiter, quote, CR/LF or leading/
// trailing whitespace.
std::string CsvEscapeField(const std::string& value, char delimiter);

// Parse a delimited CSV file (RFC 4180 style quoting, ';' delimiter). Returns
// each record's fields (quotes removed, doubled quotes decoded) and starting
// line numbers. Supports CRLF/LF and a UTF-8 BOM.
bool ParseCsvFile(const std::string& path,
                  std::vector<std::vector<std::string> >& rows,
                  std::vector<int>& lineNumbers,
                  std::string& err);

// Export Tags table to CSV. Header keeps the legacy column order (address,
// type, readonly, max_limit, fault_mode, fault_value, opc_item, description)
// and appends enabled, span, address_range and area columns.
bool ExportTagsCsv(const std::string& path,
                   const std::vector<TagMapping>& tags,
                   std::string& err);

// Import Tags table from CSV. Accepts the legacy 8-column header (or files
// without a header), optional enabled/span/address_range/area columns, quoted
// fields and semicolons inside descriptions. Missing area defaults to HR.
// Validates every row and returns false without changing tags on error.
bool ImportTagsCsv(const std::string& path,
                   std::vector<TagMapping>& tags,
                   std::string& err);

#endif // TAG_CSV_H
