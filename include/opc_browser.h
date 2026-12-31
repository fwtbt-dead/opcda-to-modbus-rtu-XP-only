#ifndef OPC_BROWSER_H
#define OPC_BROWSER_H

#include <string>
#include <vector>
#include "tag_automap.h"

struct OpcBrowseResult {
    std::string progId;
    std::vector<AutoMapTag> tags;
    std::vector<std::string> notes;
    std::string error;
    std::string stage;
    unsigned long hr;
    int branchCount;
    int typeResolved;
    bool truncated;

    OpcBrowseResult()
        : hr(0), branchCount(0), typeResolved(0), truncated(false) {}
};

// Connect to the OPC DA server identified by ProgID, browse its address space
// (flat or hierarchical) and resolve canonical datatypes. Must be called from
// a thread that can initialize COM as an STA (the GUI uses a worker thread).
// On failure returns false and fills error/stage/hr; tags is then empty.
bool BrowseOpcServerTags(const std::string& progId, OpcBrowseResult& result);

#endif // OPC_BROWSER_H
