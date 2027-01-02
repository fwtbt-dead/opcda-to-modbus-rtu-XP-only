// Tiny helper for python tests: import a CSV and print OK/FAIL.
#include "tag_csv.h"
#include <stdio.h>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::vector<TagMapping> tags;
    std::string err;
    if (!ImportTagsCsv(argv[1], tags, err)) {
        printf("FAIL: %s\n", err.c_str());
        return 1;
    }
    printf("OK %zu\n", tags.size());
    return 0;
}