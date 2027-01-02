#ifndef OPC_BROWSER_H
#define OPC_BROWSER_H

#include <string>
#include <vector>
#include <windows.h>
#include <oleauto.h>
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

// One node of a hierarchical OPC DA browse. Branches are internal nodes,
// leaves are tags that can be added to the mapping basket.
struct BrowseTreeNode {
    std::string itemId;
    std::string name;
    bool isLeaf;
    unsigned short vt;        // canonical datatype, VT_EMPTY when unknown
    DWORD accessRights;       // OPC ITEMACCESS rights bitmap (0 when unknown)

    BrowseTreeNode() : isLeaf(true), vt(VT_EMPTY), accessRights(0) {}
};

struct OpcTreeBrowseResult {
    std::string progId;
    std::string error;
    std::string stage;
    unsigned long hr;
    bool hierarchical;
    bool flat;
    std::vector<BrowseTreeNode> roots;   // top-level branches/leaves (tree mode)
    std::vector<BrowseTreeNode> flatTags; // all leaves, VT/access resolved (flat mode)
    std::vector<std::string> notes;
    int branchCount;
    int typeResolved;
    bool truncated;

    OpcTreeBrowseResult()
        : hr(0), hierarchical(true), flat(false), branchCount(0),
          typeResolved(0), truncated(false) {}
};

// Browse the address space and return the root nodes plus a full flat leaf
// list (for the "Flat list" toggle). Must run on an STA/worker thread like
// BrowseOpcServerTags. On failure returns false and fills error/stage/hr.
bool BrowseOpcTree(const std::string& progId, OpcTreeBrowseResult& result);

// Lazily browse the direct children of one branch (branchItemId is the item
// ID reported by BrowseOpcTree/BrowseOpcBranch). Fills children with branch
// and leaf nodes, resolving canonical datatypes and access rights where the
// server supports it. Returns false with err/hr on failure.
bool BrowseOpcBranch(const std::string& progId, const std::string& branchItemId,
                     std::vector<BrowseTreeNode>& children, std::string& err,
                     unsigned long& hr);

// Connect to the OPC DA server identified by ProgID, browse its address space
// (flat or hierarchical) and resolve canonical datatypes. Must be called from
// a thread that can initialize COM as an STA (the GUI uses a worker thread).
// On failure returns false and fills error/stage/hr; tags is then empty.
bool BrowseOpcServerTags(const std::string& progId, OpcBrowseResult& result);

#endif // OPC_BROWSER_H
