#include "opc_client.h"
#include <objbase.h>
#include <iostream>

OpcClient::OpcClient(RegisterMap& rm) : rm_(rm), connected_(false), running_(false), hThread_(NULL), lastQualityGood_(false) {
    InitializeCriticalSection(&cs_);
}

OpcClient::~OpcClient() {
    stopThread();
    disconnect();
    DeleteCriticalSection(&cs_);
}

bool OpcClient::connect(const std::string& progId, std::string& err) {
    err.clear();
    if (progId.empty()) { err = "OPC ProgID is empty"; return false; }
    // Placeholder: real implementation uses CLSIDFromProgID + CoCreateInstance
    progId_ = progId;
    connected_ = true;
    return true;
}

bool OpcClient::addTag(const std::string& itemId, const std::string& opcItem, std::string& err) {
    err.clear();
    if (itemId.empty() || opcItem.empty()) { err = "tag item id / opc item must not be empty"; return false; }
    EnterCriticalSection(&cs_);
    OpcTag t; t.itemId = itemId; t.opcItem = opcItem;
    tags_.push_back(t);
    LeaveCriticalSection(&cs_);
    return true;
}

void OpcClient::disconnect() {
    connected_ = false;
}

void OpcClient::removeTag(const std::string& opcItem) {
    EnterCriticalSection(&cs_);
    for (size_t i=0;i<tags_.size();) {
        if (tags_[i].opcItem == opcItem) tags_.erase(tags_.begin()+i);
        else ++i;
    }
    LeaveCriticalSection(&cs_);
}

void OpcClient::readBuffer(std::vector<std::pair<std::string,double> >& out) {
    EnterCriticalSection(&cs_);
    out = buffer_;
    LeaveCriticalSection(&cs_);
}

DWORD WINAPI OpcClient::threadProc(LPVOID p) {
    OpcClient* self = (OpcClient*)p;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    self->runLoop();
    CoUninitialize();
    return 0;
}

void OpcClient::runLoop() {
    running_ = true;
    while (running_) {
        // Poll tags, check Quality; on Bad Quality apply fault_mode
        // Placeholder: update buffer and register map
        Sleep(100);
    }
}

void OpcClient::startThread() {
    if (running_) return;
    running_ = true;
    hThread_ = CreateThread(NULL, 0, threadProc, this, 0, NULL);
}

void OpcClient::stopThread() {
    running_ = false;
    if (hThread_) {
        WaitForSingleObject(hThread_, 2000);
        CloseHandle(hThread_);
        hThread_ = NULL;
    }
}