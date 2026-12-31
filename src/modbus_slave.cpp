#include "modbus_slave.h"
#include <cstring>
#include <vector>

ModbusSlave::ModbusSlave(RegisterMap& rm) : rm_(rm), hPort_(INVALID_HANDLE_VALUE), slaveId_(1) {
    memset(&counters_, 0, sizeof(counters_));
}

ModbusSlave::~ModbusSlave() {
    close();
}

unsigned short ModbusSlave::crc16(const unsigned char* data, int len) {
    unsigned short crc = 0xFFFF;
    for (int i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int j = 0; j < 8; ++j) {
            if (crc & 1) crc = (crc >> 1) ^ 0xA001;
            else crc >>= 1;
        }
    }
    return crc;
}

bool ModbusSlave::open(const std::string& port, int baud, char parity, int stopBits, int slaveId, std::string& err) {
    if (slaveId < 1 || slaveId > 247) { err = "slave id out of range"; return false; }
    std::string pname = port;
    HANDLE h = CreateFileA(pname.c_str(), GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) { err = "cannot open port"; return false; }
    DCB dcb; memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(h, &dcb)) { CloseHandle(h); err="GetCommState failed"; return false; }
    dcb.BaudRate = baud;
    dcb.ByteSize = 8;
    dcb.Parity = (parity=='E')?EVENPARITY:(parity=='O')?ODDPARITY:NOPARITY;
    dcb.StopBits = (stopBits==2)?TWOSTOPBITS:ONESTOPBIT;
    if (!SetCommState(h, &dcb)) { CloseHandle(h); err="SetCommState failed"; return false; }
    COMMTIMEOUTS to; memset(&to,0,sizeof(to));
    to.ReadIntervalTimeout = 50;
    to.ReadTotalTimeoutMultiplier = 10;
    to.ReadTotalTimeoutConstant = 50;
    to.WriteTotalTimeoutConstant = 50;
    SetCommTimeouts(h, &to);
    hPort_ = h;
    slaveId_ = slaveId;
    return true;
}

void ModbusSlave::close() {
    if (hPort_ != INVALID_HANDLE_VALUE) {
        CloseHandle(hPort_);
        hPort_ = INVALID_HANDLE_VALUE;
    }
}

bool ModbusSlave::readFrame(unsigned char* buf, int& len, int timeoutMs) {
    len = 0;
    DWORD start = GetTickCount();
    DWORD lastByte = start;
    bool got = false;
    while (true) {
        DWORD now = GetTickCount();
        if (now - start > (DWORD)timeoutMs) break;
        if (got && (now - lastByte) > 50) break; // inter-frame gap
        DWORD avail = 0;
        COMSTAT st; DWORD errs=0;
        if (!ClearCommError(hPort_, &errs, &st)) break;
        if (st.cbInQue > 0) {
            unsigned char tmp[256];
            DWORD toRead = st.cbInQue; if (toRead > 256) toRead = 256;
            DWORD rd = 0;
            if (ReadFile(hPort_, tmp, toRead, &rd, NULL) && rd > 0) {
                for (DWORD i=0;i<rd && len<256;i++) buf[len++] = tmp[i];
                got = true;
                lastByte = GetTickCount();
            }
        } else {
            Sleep(1);
        }
    }
    return got;
}

void ModbusSlave::writeFrame(const unsigned char* buf, int len) {
    DWORD wr=0;
    WriteFile(hPort_, buf, len, &wr, NULL);
}

void ModbusSlave::handleRequest(const unsigned char* req, int len) {
    if (len < 8) return;
    if (req[0] != (unsigned char)slaveId_) return;
    unsigned short crc = crc16(req, len-2);
    unsigned short rcrc = req[len-1] | (req[len-2]<<8);
    if (crc != rcrc) { counters_.crcErrors++; return; }
    unsigned char fc = req[1];
    if (fc == 3 || fc == 4) {
        unsigned int addr = (req[2]<<8)|req[3];
        unsigned int qty = (req[4]<<8)|req[5];
        if (qty == 0 || qty > 125 || addr + qty > 65536) {
            // exception illegal data address
            unsigned char resp[5]; resp[0]=req[0]; resp[1]=fc|0x80; resp[2]=0x02;
            unsigned short c = crc16(resp,3); resp[3]=c>>8; resp[4]=c&0xFF;
            writeFrame(resp,5); counters_.faults++; return;
        }
        std::vector<unsigned short> snap;
        rm_.snapshot(snap);
        int byteCount = qty*2;
        int respLen = 3 + byteCount + 2;
        std::vector<unsigned char> resp(respLen);
        resp[0]=req[0]; resp[1]=fc; resp[2]=byteCount;
        for (unsigned int i=0;i<qty;i++) {
            unsigned short v = snap[addr+i];
            resp[3+i*2] = (v>>8)&0xFF;
            resp[3+i*2+1] = v&0xFF;
        }
        unsigned short c = crc16(&resp[0], 3+byteCount);
        resp[3+byteCount] = (c>>8)&0xFF;
        resp[3+byteCount+1] = c&0xFF;
        writeFrame(&resp[0], respLen);
    } else if (fc == 6) {
        unsigned int addr = (req[2]<<8)|req[3];
        unsigned int val = (req[4]<<8)|req[5];
        // check mapped
        // find entry
        const std::vector<RegisterEntry>& ents = rm_.entries();
        bool found=false; const RegisterEntry* eptr=0;
        for (size_t i=0;i<ents.size();++i) {
            unsigned int sp = (ents[i].type==RT_32||ents[i].type==RT_FLOAT)?2:1;
            if (addr >= ents[i].address && addr < ents[i].address + sp) { found=true; eptr=&ents[i]; break; }
        }
        if (!found) {
            unsigned char resp[5]; resp[0]=req[0]; resp[1]=fc|0x80; resp[2]=0x02;
            unsigned short c=crc16(resp,3); resp[3]=c>>8; resp[4]=c&0xFF;
            writeFrame(resp,5); counters_.faults++; return;
        }
        if (addr != eptr->address) {
            unsigned char resp[5]; resp[0]=req[0]; resp[1]=fc|0x80; resp[2]=0x02;
            unsigned short c=crc16(resp,3); resp[3]=c>>8; resp[4]=c&0xFF;
            writeFrame(resp,5); counters_.faults++; return;
        }
        if (eptr->type == RT_32 || eptr->type == RT_FLOAT) {
            // cannot write single register to multi-register type
            unsigned char resp[5]; resp[0]=req[0]; resp[1]=fc|0x80; resp[2]=0x03;
            unsigned short c=crc16(resp,3); resp[3]=c>>8; resp[4]=c&0xFF;
            writeFrame(resp,5); counters_.faults++; return;
        }
        if (eptr->readonly) {
            unsigned char resp[5]; resp[0]=req[0]; resp[1]=fc|0x80; resp[2]=0x02;
            unsigned short c=crc16(resp,3); resp[3]=c>>8; resp[4]=c&0xFF;
            writeFrame(resp,5); counters_.faults++; return;
        }
        // write value
        double v = (double)val;
        if (eptr->type == RT_BOOL) v = (val != 0)?1.0:0.0;
        rm_.setValue(addr, v);
        // echo request
        unsigned char resp[8];
        memcpy(resp, req, 6);
        unsigned short c = crc16(resp,6);
        resp[6]=c>>8; resp[7]=c&0xFF;
        writeFrame(resp,8);
        counters_.fc06Writes++;
    } else {
        // unsupported function
        unsigned char resp[5]; resp[0]=req[0]; resp[1]=fc|0x80; resp[2]=0x01;
        unsigned short c=crc16(resp,3); resp[3]=c>>8; resp[4]=c&0xFF;
        writeFrame(resp,5); counters_.faults++;
    }
}

bool ModbusSlave::processOnce(int timeoutMs) {
    if (hPort_ == INVALID_HANDLE_VALUE) return false;
    unsigned char buf[256];
    int len = 0;
    if (!readFrame(buf, len, timeoutMs)) {
        counters_.timeouts++;
        return false;
    }
    if (len < 8) { counters_.faults++; return true; }
    handleRequest(buf, len);
    return true;
}