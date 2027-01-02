#ifndef CONFIG_H
#define CONFIG_H

#include <string>
#include <vector>

struct TagMapping {
    int address;
    std::string type;       // BOOL, 16-bit, 32-bit, FLOAT
    std::string area;       // HR (default), IR, Coil, Discrete
    bool readonly;
    std::string max_limit;
    std::string fault_mode; // above_max, hold_last
    std::string fault_value;
    std::string opc_item;
    std::string description;
    bool enabled;

    TagMapping()
        : address(0), area("HR"), readonly(false), enabled(true) {}
};

struct AppConfig {
    std::string opc_prog_id;
    std::string com_port;
    int baud_rate;
    int data_bits;
    int stop_bits;
    char parity; // N, E, O
    int slave_id;
    int poll_interval_ms;
    std::string log_file;
    std::vector<TagMapping> tags;

    AppConfig();
    bool load(const std::string& path);
    bool save(const std::string& path) const;
    std::string validate() const;
};

std::string GetConfigPath(int argc, char** argv);
std::string GetExeDir();
std::string NormalizePath(const std::string& path, const std::string& baseDir);
bool CreateDefaultConfig(const std::string& path);

#endif