#pragma once

#include "model/ShellRunner.h"

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace zeromanager {

struct ProcessEntry {
    int pid = 0;
    std::string name;
    uint64_t rssKB = 0;
    double cpuPercent = 0.0;
    bool protectedProc = false;
};

struct DiskUsageEntry {
    std::string name;
    std::string path;
    uint64_t sizeKB = 0;
    bool isDir = false;
};

struct DiskBenchmarkResult {
    bool success = false;
    double writeMBps = 0.0;
    double readMBps = 0.0;
    std::string message;
};

class SystemToolsModel {
public:
    explicit SystemToolsModel(const ShellRunner& runner);

    // Task Manager
    std::vector<ProcessEntry> ListTopProcesses(size_t limit = 18) const;
    static std::vector<ProcessEntry> ParsePsOutput(const std::string& output, size_t limit = 18);
    static bool IsProtectedProcess(int pid, const std::string& name);
    CommandResult KillProcess(int pid, const std::string& name, OutputLineCallback onLine = nullptr) const;
    CommandResult DropCaches(OutputLineCallback onLine = nullptr) const;

    // Storage / Big File Analyzer (read-only)
    static std::vector<DiskUsageEntry> ScanTopEntries(const std::string& rootPath, size_t limit = 18);
    static std::vector<DiskUsageEntry> ParseDuOutput(const std::string& output, size_t limit = 18);
    std::vector<DiskUsageEntry> ScanDefaultPaths(size_t limit = 18) const;

    // TF Card Speed Benchmark (safe temporary file, auto-deleted)
    static DiskBenchmarkResult RunDiskSpeedTest(const std::string& tempDir = "", uint32_t sizeMB = 8);

    // Favorites persistence for quick-launch sorting
    static std::set<std::string> LoadFavorites(const std::string& path);
    static bool SaveFavorites(const std::string& path, const std::set<std::string>& favs);

    // Hardware details helper
    static std::string ReadKernelVersion();
    static std::string FormatSizeKB(uint64_t kb);

private:
    const ShellRunner& runner_;
};

} // namespace zeromanager
