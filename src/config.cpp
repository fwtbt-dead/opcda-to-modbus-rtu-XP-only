#include "config.h"
#include <windows.h>
#include <fstream>
#include <sstream>
#include <cstdio>

AppConfig::AppConfig()
    : baud_rate(9600), data_bits(8), stop_bits(1), parity('N'),
      slave_id(1), poll_interval_ms(1000), log_file("opcda_modbus.log") {}

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool AppConfig::load(const std::string& path) {
    std::ifstream f(path.c_str());
    if (!f.is_open()) return false;

    tags.clear();
    std::string line;
    std::string section;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line[0] == '[' && line[line.size()-1] == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(line.substr(0, eq));
        std::string val = trim(line.substr(eq + 1));

        if (section == "general") {
            if (key == "opc_prog_id") opc_prog_id = val;
            else if (key == "com_port") com_port = val;
            else if (key == "baud_rate") baud_rate = atoi(val.c_str());
            else if (key == "data_bits") data_bits = atoi(val.c_str());
            else if (key == "stop_bits") stop_bits = atoi(val.c_str());
            else if (key == "parity") parity = val.empty() ? 'N' : val[0];
            else if (key == "slave_id") slave_id = atoi(val.c_str());
            else if (key == "poll_interval_ms") poll_interval_ms = atoi(val.c_str());
            else if (key == "log_file") log_file = val;
        } else if (section == "tag") {
            TagMapping t;
            // parse key=value pairs separated by ;
            std::istringstream ss(val);
            std::string part;
            // format: address;type;readonly;max_limit;fault_mode;fault_value;opc_item;description;enabled
            std::vector<std::string> parts;
            std::string cur;
            // simple split by ;
            size_t pos = 0;
            while (true) {
                size_t semi = val.find(';', pos);
                if (semi == std::string::npos) {
                    parts.push_back(val.substr(pos));
                    break;
                }
                parts.push_back(val.substr(pos, semi - pos));
                pos = semi + 1;
            }
            if (parts.size() >= 8) {
                t.address = atoi(parts[0].c_str());
                t.type = parts[1];
                t.readonly = (parts[2] == "1");
                t.max_limit = parts[3];
                t.fault_mode = parts[4];
                t.fault_value = parts[5];
                t.opc_item = parts[6];
                t.description = parts[7];
                t.enabled = (parts.size() < 9 || parts[8] != "0");
                tags.push_back(t);
            }
        }
    }
    return true;
}

bool AppConfig::save(const std::string& path) const {
    std::ofstream f(path.c_str());
    if (!f.is_open()) return false;
    f << "[general]\n";
    f << "opc_prog_id=" << opc_prog_id << "\n";
    f << "com_port=" << com_port << "\n";
    f << "baud_rate=" << baud_rate << "\n";
    f << "data_bits=" << data_bits << "\n";
    f << "stop_bits=" << stop_bits << "\n";
    f << "parity=" << parity << "\n";
    f << "slave_id=" << slave_id << "\n";
    f << "poll_interval_ms=" << poll_interval_ms << "\n";
    f << "log_file=" << log_file << "\n";
    f << "\n";
    for (size_t i = 0; i < tags.size(); ++i) {
        f << "[tag]\n";
        f << "value=" << tags[i].address << ";" << tags[i].type << ";"
           << (tags[i].readonly ? "1" : "0") << ";" << tags[i].max_limit << ";"
           << tags[i].fault_mode << ";" << tags[i].fault_value << ";"
           << tags[i].opc_item << ";" << tags[i].description << ";"
           << (tags[i].enabled ? "1" : "0") << "\n";
        f << "\n";
    }
    return true;
}

std::string AppConfig::validate() const {
    if (opc_prog_id.empty()) return "OPC ProgID is empty";
    if (com_port.empty()) return "COM port is empty";
    if (slave_id < 1 || slave_id > 247) return "Slave ID must be 1-247";
    if (baud_rate <= 0) return "Invalid baud rate";
    return "";
}

std::string GetExeDir() {
    char buf[MAX_PATH];
    GetModuleFileNameA(NULL, buf, MAX_PATH);
    std::string path(buf);
    size_t pos = path.find_last_of("\\/");
    if (pos != std::string::npos) path = path.substr(0, pos);
    return path;
}

std::string NormalizePath(const std::string& path, const std::string& baseDir) {
    if (path.empty()) return path;
    // If already absolute (has drive letter or starts with \\), return as-is
    if (path.size() >= 2 && path[1] == ':') return path;
    if (path.size() >= 2 && path[0] == '\\' && path[1] == '\\') return path;
    // Relative path - prepend base dir
    return baseDir + "\\" + path;
}

std::string GetConfigPath(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--config" && i + 1 < argc) {
            return std::string(argv[i + 1]);
        }
    }
    return GetExeDir() + "\\opcda_modbus.ini";
}

bool CreateDefaultConfig(const std::string& path) {
    if (GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return false; // already exists
    }
    AppConfig cfg;
    return cfg.save(path);
}