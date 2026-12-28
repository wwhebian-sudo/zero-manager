#include "model/BackupModel.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace zeromanager {
namespace fs = std::filesystem;

std::string BackupModel::SerializeAppList(const std::vector<ManagedApp>& apps) {
    std::ostringstream oss;
    oss << "# Zero Manager App Backup v1\n";
    oss << "# One Debian package name per line\n";
    std::unordered_set<std::string> seen;

    for (const auto& app : apps) {
        if (app.packageName.empty() || app.protectedPkg) {
            continue;
        }
        if (seen.insert(app.packageName).second) {
            oss << app.packageName << "\n";
        }
    }
    return oss.str();
}

std::vector<std::string> BackupModel::ParseAppList(const std::string& content) {
    std::vector<std::string> pkgs;
    std::unordered_set<std::string> seen;
    std::istringstream iss(content);
    std::string line;

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        size_t start = line.find_first_not_of(" \t");
        if (start == std::string::npos) continue;
        std::string trimmed = line.substr(start);
        if (trimmed.empty() || trimmed[0] == '#') continue;
        size_t end = trimmed.find_last_not_of(" \t");
        if (end != std::string::npos) {
            trimmed = trimmed.substr(0, end + 1);
        }
        if (seen.insert(trimmed).second) {
            pkgs.push_back(std::move(trimmed));
        }
    }
    return pkgs;
}

bool BackupModel::SaveToFile(const std::string& filePath, const std::vector<ManagedApp>& apps) {
    std::error_code ec;
    fs::path p(filePath);
    if (p.has_parent_path()) {
        fs::create_directories(p.parent_path(), ec);
    }
    std::ofstream ofs(filePath, std::ios::trunc);
    if (!ofs.is_open()) {
        return false;
    }
    ofs << SerializeAppList(apps);
    return ofs.good();
}

std::vector<std::string> BackupModel::LoadFromFile(const std::string& filePath) {
    std::ifstream ifs(filePath);
    if (!ifs.is_open()) {
        return {};
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return ParseAppList(oss.str());
}

} // namespace zeromanager
