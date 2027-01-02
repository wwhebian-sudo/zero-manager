#include "model/SystemToolsModel.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <thread>
#include <vector>

#if defined(__linux__)
#include <unistd.h>
#endif

namespace zeromanager {
namespace {

std::string Trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) {
        s.pop_back();
    }
    size_t start = s.find_first_not_of(" \t\r\n");
    return (start == std::string::npos) ? "" : s.substr(start);
}

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

} // namespace

SystemToolsModel::SystemToolsModel(const ShellRunner& runner)
    : runner_(runner) {}

bool SystemToolsModel::IsProtectedProcess(int pid, const std::string& name) {
    if (pid <= 1) return true;
#if defined(__linux__)
    if (pid == static_cast<int>(getpid())) return true;
#endif
    const std::string lower = ToLower(name);
    static const char* kProtected[] = {
        "systemd", "init", "kthreadd", "applaunch", "zero-manager",
        "sshd", "dbus-daemon", "networkmanager", "wpa_supplicant",
        "udevd", "systemd-journal", "systemd-logind", "systemd-udevd",
        "systemd-timesyn", "getty", "login", "bash", "sh", nullptr
    };
    for (int i = 0; kProtected[i] != nullptr; ++i) {
        if (lower == kProtected[i] || lower.find(kProtected[i]) == 0) {
            return true;
        }
    }
    return false;
}

std::vector<ProcessEntry> SystemToolsModel::ParsePsOutput(const std::string& output, size_t limit) {
    std::vector<ProcessEntry> result;
    std::istringstream iss(output);
    std::string line;
    while (std::getline(iss, line)) {
        line = Trim(line);
        if (line.empty()) continue;
        std::istringstream ls(line);
        ProcessEntry e;
        if (!(ls >> e.pid >> e.rssKB >> e.cpuPercent >> e.name)) {
            continue;
        }
        e.protectedProc = IsProtectedProcess(e.pid, e.name);
        result.push_back(std::move(e));
    }
    std::sort(result.begin(), result.end(), [](const ProcessEntry& a, const ProcessEntry& b) {
        if (a.rssKB != b.rssKB) return a.rssKB > b.rssKB;
        return a.cpuPercent > b.cpuPercent;
    });
    if (result.size() > limit) {
        result.resize(limit);
    }
    return result;
}

std::vector<ProcessEntry> SystemToolsModel::ListTopProcesses(size_t limit) const {
    const CommandResult res = runner_.Run({
        "ps", "-eo", "pid=,rss=,pcpu=,comm=", "--sort=-rss"
    });
    if (!res.ok()) return {};
    return ParsePsOutput(res.output, limit);
}

CommandResult SystemToolsModel::KillProcess(int pid, const std::string& name, OutputLineCallback onLine) const {
    if (IsProtectedProcess(pid, name)) {
        return {1, "Protected system process cannot be stopped."};
    }
    return runner_.Run({"kill", "-TERM", std::to_string(pid)}, std::move(onLine));
}

CommandResult SystemToolsModel::DropCaches(OutputLineCallback onLine) const {
    // Run sync safely (no sudo required). Users can also see immediate memory stats refresh.
    return runner_.Run({"sync"}, std::move(onLine));
}

std::vector<DiskUsageEntry> SystemToolsModel::ParseDuOutput(const std::string& output, size_t limit) {
    std::vector<DiskUsageEntry> result;
    std::istringstream iss(output);
    std::string line;
    while (std::getline(iss, line)) {
        line = Trim(line);
        if (line.empty()) continue;
        size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        uint64_t kb = 0;
        try {
            kb = static_cast<uint64_t>(std::stoull(line.substr(0, tab)));
        } catch (...) {
            continue;
        }
        std::string path = Trim(line.substr(tab + 1));
        if (path.empty()) continue;
        DiskUsageEntry e;
        e.sizeKB = kb;
        e.path = path;
        std::filesystem::path p(path);
        e.name = p.filename().string();
        if (e.name.empty()) e.name = path;
        std::error_code ec;
        e.isDir = std::filesystem::is_directory(p, ec);
        result.push_back(std::move(e));
    }
    std::sort(result.begin(), result.end(), [](const DiskUsageEntry& a, const DiskUsageEntry& b) {
        return a.sizeKB > b.sizeKB;
    });
    if (result.size() > limit) {
        result.resize(limit);
    }
    return result;
}

std::vector<DiskUsageEntry> SystemToolsModel::ScanTopEntries(const std::string& rootPath, size_t limit) {
    std::vector<DiskUsageEntry> result;
    std::error_code ec;
    if (!std::filesystem::exists(rootPath, ec) || !std::filesystem::is_directory(rootPath, ec)) {
        return result;
    }

    for (const auto& entry : std::filesystem::directory_iterator(
             rootPath, std::filesystem::directory_options::skip_permission_denied, ec)) {
        DiskUsageEntry item;
        item.path = entry.path().string();
        item.name = entry.path().filename().string();
        if (entry.is_regular_file(ec)) {
            item.isDir = false;
            item.sizeKB = entry.file_size(ec) / 1024ULL;
            result.push_back(std::move(item));
        } else if (entry.is_directory(ec)) {
            item.isDir = true;
            uint64_t bytes = 0;
            size_t count = 0;
            for (const auto& sub : std::filesystem::recursive_directory_iterator(
                     entry.path(), std::filesystem::directory_options::skip_permission_denied, ec)) {
                if (sub.is_regular_file(ec)) {
                    bytes += sub.file_size(ec);
                }
                if (++count > 4000) break; // Keep scan snappy on SD card
            }
            item.sizeKB = bytes / 1024ULL;
            result.push_back(std::move(item));
        }
    }

    std::sort(result.begin(), result.end(), [](const DiskUsageEntry& a, const DiskUsageEntry& b) {
        return a.sizeKB > b.sizeKB;
    });
    if (result.size() > limit) {
        result.resize(limit);
    }
    return result;
}

std::vector<DiskUsageEntry> SystemToolsModel::ScanDefaultPaths(size_t limit) const {
    const char* home = std::getenv("HOME");
    std::string target = (home && home[0] != '\0') ? std::string(home) : ".";
    auto entries = ScanTopEntries(target, limit);
    if (!entries.empty()) {
        return entries;
    }
    // Fallback to du if available
    const CommandResult res = runner_.Run({"du", "-sk", target});
    if (res.ok()) {
        return ParseDuOutput(res.output, limit);
    }
    return {};
}

DiskBenchmarkResult SystemToolsModel::RunDiskSpeedTest(const std::string& tempDir, uint32_t sizeMB) {
    DiskBenchmarkResult out;
    if (sizeMB == 0) sizeMB = 8;

    std::filesystem::path dir = tempDir.empty()
        ? std::filesystem::temp_directory_path()
        : std::filesystem::path(tempDir);
    std::filesystem::path testFile = dir / "zero-manager-bench.tmp";

    constexpr size_t kChunkSize = 256 * 1024; // 256 KB
    std::vector<char> buf(kChunkSize, 0x5A);
    const uint32_t chunks = (sizeMB * 1024 * 1024) / static_cast<uint32_t>(kChunkSize);

    // Write test
    auto wStart = std::chrono::steady_clock::now();
    {
        FILE* f = std::fopen(testFile.string().c_str(), "wb");
        if (!f) {
            out.message = "Cannot create temp file";
            return out;
        }
        for (uint32_t i = 0; i < chunks; ++i) {
            if (std::fwrite(buf.data(), 1, kChunkSize, f) != kChunkSize) {
                std::fclose(f);
                std::error_code ec;
                std::filesystem::remove(testFile, ec);
                out.message = "Write failed";
                return out;
            }
        }
        std::fflush(f);
#if defined(__linux__)
        fsync(fileno(f));
#endif
        std::fclose(f);
    }
    auto wEnd = std::chrono::steady_clock::now();
    double wSec = std::chrono::duration<double>(wEnd - wStart).count();
    if (wSec <= 0.0001) wSec = 0.0001;
    out.writeMBps = static_cast<double>(sizeMB) / wSec;

    // Read test
    auto rStart = std::chrono::steady_clock::now();
    {
        FILE* f = std::fopen(testFile.string().c_str(), "rb");
        if (!f) {
            std::error_code ec;
            std::filesystem::remove(testFile, ec);
            out.message = "Cannot reopen temp file";
            return out;
        }
        size_t totalRead = 0;
        while (true) {
            size_t n = std::fread(buf.data(), 1, kChunkSize, f);
            if (n == 0) break;
            totalRead += n;
        }
        std::fclose(f);
        (void)totalRead;
    }
    auto rEnd = std::chrono::steady_clock::now();
    double rSec = std::chrono::duration<double>(rEnd - rStart).count();
    if (rSec <= 0.0001) rSec = 0.0001;
    out.readMBps = static_cast<double>(sizeMB) / rSec;

    std::error_code ec;
    std::filesystem::remove(testFile, ec);

    out.success = true;
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1)
        << "W: " << out.writeMBps << " MB/s  R: " << out.readMBps << " MB/s";
    out.message = oss.str();
    return out;
}

std::set<std::string> SystemToolsModel::LoadFavorites(const std::string& path) {
    std::set<std::string> favs;
    std::ifstream ifs(path);
    if (!ifs.is_open()) return favs;
    std::string line;
    while (std::getline(ifs, line)) {
        line = Trim(line);
        if (!line.empty()) favs.insert(line);
    }
    return favs;
}

bool SystemToolsModel::SaveFavorites(const std::string& path, const std::set<std::string>& favs) {
    std::error_code ec;
    std::filesystem::path p(path);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream ofs(path, std::ios::trunc);
    if (!ofs.is_open()) return false;
    for (const auto& f : favs) {
        ofs << f << "\n";
    }
    return ofs.good();
}

std::string SystemToolsModel::ReadKernelVersion() {
#if defined(__linux__)
    std::ifstream ifs("/proc/sys/kernel/osrelease");
    std::string line;
    if (std::getline(ifs, line)) {
        return Trim(line);
    }
#endif
    return "Linux";
}

std::string SystemToolsModel::FormatSizeKB(uint64_t kb) {
    std::ostringstream oss;
    if (kb >= 1024ULL * 1024ULL) {
        oss << std::fixed << std::setprecision(1) << (static_cast<double>(kb) / (1024.0 * 1024.0)) << " GB";
    } else if (kb >= 1024ULL) {
        oss << std::fixed << std::setprecision(1) << (static_cast<double>(kb) / 1024.0) << " MB";
    } else {
        oss << kb << " KB";
    }
    return oss.str();
}

} // namespace zeromanager
