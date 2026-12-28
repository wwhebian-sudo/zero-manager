#include "model/StartupServiceModel.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace zeromanager {
namespace {

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

bool StartsWith(const std::string& s, const char* prefix) {
    return s.rfind(prefix, 0) == 0;
}

} // namespace

StartupServiceModel::StartupServiceModel(const ShellRunner& runner)
    : runner_(runner) {}

bool StartupServiceModel::IsEssentialService(const std::string& unitName) const {
    const std::string lower = ToLower(unitName);
    static const char* kEssentialPrefixes[] = {
        "systemd-",
        "dbus",
        "applaunch",
        "getty",
        "networkmanager",
        "wpa_supplicant",
        "udev",
        "user@",
        "polkit",
        "ssh"
    };
    for (const char* prefix : kEssentialPrefixes) {
        if (StartsWith(lower, prefix)) {
            return true;
        }
    }
    return false;
}

std::vector<StartupService> StartupServiceModel::ParseUnitFilesOutput(const std::string& output, bool userUnit) {
    std::vector<StartupService> services;
    std::istringstream iss(output);
    std::string line;

    while (std::getline(iss, line)) {
        std::istringstream ls(line);
        std::string unit, state;
        if (!(ls >> unit >> state)) {
            continue;
        }
        if (unit.find(".service") == std::string::npos) {
            continue;
        }
        StartupService svc;
        svc.unitName = unit;
        svc.state = state;
        svc.userUnit = userUnit;
        services.push_back(std::move(svc));
    }
    return services;
}

std::vector<StartupService> StartupServiceModel::ListEnabledServices() const {
    std::vector<StartupService> all;

    const auto sysRes = runner_.Run({
        "systemctl", "list-unit-files", "--type=service", "--state=enabled", "--no-legend"
    });
    if (sysRes.ok()) {
        for (auto& s : ParseUnitFilesOutput(sysRes.output, false)) {
            s.essential = IsEssentialService(s.unitName);
            all.push_back(std::move(s));
        }
    }

    const auto userRes = runner_.Run({
        "systemctl", "--user", "list-unit-files", "--type=service", "--state=enabled", "--no-legend"
    });
    if (userRes.ok()) {
        for (auto& s : ParseUnitFilesOutput(userRes.output, true)) {
            s.essential = IsEssentialService(s.unitName);
            all.push_back(std::move(s));
        }
    }

    std::sort(all.begin(), all.end(), [](const StartupService& a, const StartupService& b) {
        if (a.essential != b.essential) return !a.essential; // Optional first
        return ToLower(a.unitName) < ToLower(b.unitName);
    });
    return all;
}

CommandResult StartupServiceModel::SetServiceEnabled(
    const std::string& unitName,
    bool enable,
    bool userUnit,
    OutputLineCallback onLine
) const {
    if (!enable && IsEssentialService(unitName)) {
        CommandResult blocked;
        blocked.exitCode = 1;
        blocked.output = "Refused to disable essential service: " + unitName;
        return blocked;
    }

    std::vector<std::string> cmd;
    if (userUnit) {
        cmd = {"systemctl", "--user", enable ? "enable" : "disable", "--now", unitName};
    } else {
        cmd = {"sudo", "-n", "/usr/bin/systemctl", enable ? "enable" : "disable", "--now", unitName};
    }
    return runner_.Run(cmd, std::move(onLine));
}

} // namespace zeromanager
