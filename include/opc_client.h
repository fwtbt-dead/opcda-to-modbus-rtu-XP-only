#ifndef OPC_CLIENT_H
#define OPC_CLIENT_H

#include <string>
#include <windows.h>
#include <vector>
#include "register_map.h"

struct OpcTag {
    std::string itemId;
    std::string opcItem;
};

class OpcClient {
public:
    OpcClient(RegisterMap& rm);
    ~OpcClient();

    bool connect(const std::string& progId, std::string& err);
    void disconnect();
    bool isConnected() const { return connected_; }

    bool addTag(const std::string& itemId, const std::string& opcItem, std::string& err);
    void removeTag(const std::string& opcItem);

    // STA thread
    void startThread();
    void stopThread();
    bool isRunning() const { return running_; }

    // thread-safe buffer access
    void readBuffer(std::vector<std::pair<std::string,double> >& out);

private:
    static DWORD WINAPI threadProc(LPVOID p);
    void runLoop();

    RegisterMap& rm_;
    std::string progId_;
    bool connected_;
    bool running_;
    HANDLE hThread_;
    CRITICAL_SECTION cs_;
    std::vector<OpcTag> tags_;
    std::vector<std::pair<std::string,double> > buffer_;
    // Quality tracking
    bool lastQualityGood_;
};

#endif // OPC_CLIENT_H