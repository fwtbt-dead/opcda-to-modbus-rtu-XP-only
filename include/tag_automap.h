#ifndef TAG_AUTOMAP_H
#define TAG_AUTOMAP_H

#include <string>
#include <vector>
#include "config.h"

// Tag discovered on an OPC DA server. vt is the OPC canonical VARTYPE
// (VT_EMPTY when the server could not report it).
struct AutoMapTag {
    std::string itemId;
    std::string name;
    unsigned short vt;

    AutoMapTag() : vt(0) {}
};

struct AutoMapResult {
    std::vector<TagMapping> additions;
    std::vector<std::string> warnings;
    std::vector<std::string> notes;
    int skipped;

    AutoMapResult() : skipped(0) {}
};

// Build a Modbus register mapping for selected OPC tags. Existing mappings
// keep their addresses; new tags are placed first-fit into free register
// ranges, never overlapping existing entries. Unsupported tags are skipped
// with a warning in out.warnings. Empty selection is not an error.
bool BuildAutoMap(const std::vector<TagMapping>& existing,
                  const std::vector<AutoMapTag>& selected,
                  AutoMapResult& out,
                  std::string& err);

// Human-readable OPC VARTYPE name (VT_BOOL, VT_I2, ...).
std::string VartypeName(unsigned short vt);

// Map an OPC VARTYPE to a project register type. VT_R8 (REAL8/DOUBLE) maps to
// "64-bit" (span 4). Returns false for types that cannot be represented by the
// project's Modbus register model (for example strings) and fills reason.
bool VartypeToMapping(unsigned short vt, std::string& type, int& span,
                      std::string& reason);

// Number of 16-bit Modbus registers occupied by a mapping type string
// (BOOL/16-bit = 1, 32-bit/FLOAT = 2, 64-bit/DOUBLE = 4).
int MappingTypeSpan(const std::string& type);

// Build a mapping placing BOOL tags into the given area ("HR"/"Coil"/...).
// boolArea is normalized; empty/NULL means "HR".
bool BuildAutoMapArea(const std::vector<TagMapping>& existing,
                     const std::vector<AutoMapTag>& selected,
                     const char* boolArea,
                     AutoMapResult& out,
                     std::string& err);

// Convenience wrapper: BOOL tags go to HR.
bool BuildAutoMap(const std::vector<TagMapping>& existing,
                  const std::vector<AutoMapTag>& selected,
                  AutoMapResult& out,
                  std::string& err);

#endif // TAG_AUTOMAP_H
