#ifndef TAG_VALIDATE_H
#define TAG_VALIDATE_H

#include <string>
#include <vector>
#include "config.h"

// Returns true for the supported register mapping types and fills span:
// BOOL / 16-bit -> 1 register, 32-bit / FLOAT -> 2 registers.
bool IsKnownMappingType(const std::string& type, int& span);

// Data area helpers. Safe default for old config/CSV files without an area
// column is "HR" (holding registers).
const char* DefaultTagArea();
// Returns canonical "HR", "IR", "Coil" or "Discrete". Empty input maps to
// "HR"; unrecognized non-empty values return "".
std::string NormalizeTagArea(const std::string& area);
// Returns canonical area, or "HR" when area is empty/unrecognized.
std::string EffectiveTagArea(const std::string& area);

// Validate a single tag mapping against the other rows. editedIndex is the
// row being edited (skipped in the collision check), or -1 for a new row.
// Checks type, 0..65535 bounds including the type span, and collisions with
// both 1-register and 2-register rows.
bool ValidateTagMappingEdit(const std::vector<TagMapping>& rows,
                            int editedIndex,
                            const TagMapping& candidate,
                            std::string& err);

// Validate all rows (types, bounds and pairwise collisions).
bool ValidateTagMappings(const std::vector<TagMapping>& rows, std::string& err);

// Per-row register range report used by the Area Map dialog. Areas are
// independent address spaces (HR 0 vs Coil 0 never overlap), spans include
// 64-bit/DOUBLE (4 registers), and out-of-range ranges are reported.
struct TagRangeIssue {
    int index;          // row index in the input vector (0-based)
    std::string area;   // effective area (HR/IR/Coil/Discrete)
    int address;
    int span;
    int end;
    std::string status; // "OK" or a human-readable error
    bool error;

    TagRangeIssue() : index(-1), address(0), span(0), end(0), error(false) {}
};

// Build the report; always returns true, inspect issue.error for problems.
bool BuildTagRangeReport(const std::vector<TagMapping>& rows,
                        std::vector<TagRangeIssue>& issues);

#endif // TAG_VALIDATE_H
