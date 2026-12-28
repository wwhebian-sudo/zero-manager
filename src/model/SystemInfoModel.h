#pragma once

#include <cstdint>
#include <string>

namespace zeromanager {

struct SystemStatus {
    double cpuTempC = 0.0;
    uint64_t memUsedMB = 0;
    uint64_t memTotalMB = 0;
    uint64_t diskUsedMB = 0;
    uint64_t diskTotalMB = 0;
    uint64_t uptimeSeconds = 0;
    int batteryPercent = -1;
    bool charging = false;
    std::string ipAddress;
    std::string wifiSsid;

    std::string FormatUptime() const;
};

class SystemInfoModel {
public:
    static SystemStatus ReadCurrent();
    static bool ParseMemInfo(const std::string& content, uint64_t& usedMB, uint64_t& totalMB);
};

} // namespace zeromanager
