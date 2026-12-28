#include "model/SystemInfoModel.h"

#include <cstdio>
#include <fstream>
#include <iomanip>
#include <sstream>

#if defined(__linux__)
#include <sys/statvfs.h>
#endif

namespace zeromanager {
namespace {

#if defined(__linux__)
std::string ReadFirstLine(const std::string& path) {
    std::ifstream ifs(path);
    std::string line;
    if (ifs.is_open()) {
        std::getline(ifs, line);
    }
    return line;
}
#endif

} // namespace

std::string SystemStatus::FormatUptime() const {
    const uint64_t hours = uptimeSeconds / 3600;
    const uint64_t minutes = (uptimeSeconds % 3600) / 60;
    const uint64_t seconds = uptimeSeconds % 60;

    std::ostringstream oss;
    oss << std::setfill('0')
        << std::setw(2) << hours << ":"
        << std::setw(2) << minutes << ":"
        << std::setw(2) << seconds;
    return oss.str();
}

bool SystemInfoModel::ParseMemInfo(const std::string& content, uint64_t& usedMB, uint64_t& totalMB) {
    uint64_t totalKB = 0;
    uint64_t availKB = 0;
    bool hasTotal = false;
    bool hasAvail = false;

    std::istringstream iss(content);
    std::string key;
    uint64_t value = 0;
    std::string unit;

    while (iss >> key >> value) {
        std::getline(iss, unit);
        if (key == "MemTotal:") {
            totalKB = value;
            hasTotal = true;
        } else if (key == "MemAvailable:") {
            availKB = value;
            hasAvail = true;
        }
    }

    if (!hasTotal || !hasAvail) {
        return false;
    }

    totalMB = totalKB / 1024;
    usedMB = (totalKB > availKB ? (totalKB - availKB) : 0) / 1024;
    return true;
}

SystemStatus SystemInfoModel::ReadCurrent() {
    SystemStatus status;

#if defined(__linux__)
    // CPU temperature
    const std::string tempStr = ReadFirstLine("/sys/class/thermal/thermal_zone0/temp");
    if (!tempStr.empty()) {
        try {
            status.cpuTempC = std::stod(tempStr) / 1000.0;
        } catch (...) {}
    }

    // Memory info
    std::ifstream memFile("/proc/meminfo");
    if (memFile.is_open()) {
        std::ostringstream oss;
        oss << memFile.rdbuf();
        ParseMemInfo(oss.str(), status.memUsedMB, status.memTotalMB);
    }

    // Uptime
    const std::string uptimeLine = ReadFirstLine("/proc/uptime");
    if (!uptimeLine.empty()) {
        try {
            status.uptimeSeconds = static_cast<uint64_t>(std::stod(uptimeLine));
        } catch (...) {}
    }

    // Root disk usage
    struct statvfs vfs {};
    if (statvfs("/", &vfs) == 0) {
        const uint64_t totalBytes = static_cast<uint64_t>(vfs.f_blocks) * vfs.f_frsize;
        const uint64_t availBytes = static_cast<uint64_t>(vfs.f_bavail) * vfs.f_frsize;
        status.diskTotalMB = totalBytes / (1024ULL * 1024ULL);
        status.diskUsedMB = (totalBytes > availBytes ? (totalBytes - availBytes) : 0) / (1024ULL * 1024ULL);
    }
#endif

    return status;
}

} // namespace zeromanager
