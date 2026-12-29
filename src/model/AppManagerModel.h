#pragma once

#include "model/DesktopParser.h"
#include "model/ErrorTranslator.h"
#include "model/ShellRunner.h"

#include <cstdint>
#include <string>
#include <vector>

namespace zeromanager {

struct PackageInfo {
    std::string name;
    std::string version;
    uint64_t installedSizeKB = 0;
    std::string status;
    bool essential = false;
    bool isBroken() const {
        if (status.empty()) {
            return false;
        }
        // Treat pinned kernel/system packages ("hold ok installed") and cleanly
        // removed packages with leftover configs ("deinstall ok config-files")
        // as non-broken.
        if (status == "install ok installed" ||
            status == "hold ok installed" ||
            status == "deinstall ok config-files" ||
            status == "deinstall ok not-installed" ||
            status == "unknown ok not-installed" ||
            status == "purge ok not-installed") {
            return false;
        }
        return true;
    }

    bool isLeftoverConfig() const {
        return status == "deinstall ok config-files";
    }
};

struct DebFileInfo {
    std::string path;
    std::string fileName;
    uint64_t sizeBytes = 0;
};

struct ManagedApp {
    std::string name;
    std::string packageName;    // Empty if local/manual script (no owning .deb)
    std::string version;
    uint64_t installedSizeKB = 0;
    std::string desktopPath;
    std::string iconPath;
    std::string execBinary;
    bool hidden = false;
    bool protectedPkg = false;
    bool orphanIcon = false;
    bool brokenPkg = false;

    bool canUninstall() const { return !packageName.empty() && !protectedPkg; }
    bool canHide() const { return !protectedPkg && !desktopPath.empty(); }
};

struct ActionResult {
    bool success = false;
    std::string rawOutput;
    FriendlyError friendlyError;
};

class AppManagerModel {
public:
    static constexpr const char* kDefaultApplicationsDir = "/usr/share/APPLaunch/applications";

    explicit AppManagerModel(
        const ShellRunner& runner,
        std::string applicationsDir = kDefaultApplicationsDir
    );

    // Queries
    std::vector<ManagedApp> ScanApps() const;
    std::vector<PackageInfo> QueryBrokenPackages() const;
    std::vector<PackageInfo> QueryLeftoverConfigPackages() const;
    std::vector<ManagedApp> QueryOrphanIcons(const std::vector<ManagedApp>& apps) const;
    std::vector<DebFileInfo> ScanLocalDebFiles(const std::vector<std::string>& searchDirs) const;
    bool IsProtectedPackage(const std::string& packageName, bool essentialFlag = false) const;
    static bool IsSafeUserFileToDelete(const std::string& path);
    // Returns "/home/<user>/<appdir>" when execBinary sits inside a dedicated user app folder,
    // or empty string if unsafe/system/generic (e.g. /usr, /home/<user>/, Downloads, .local).
    static std::string ExtractSafeLocalAppDir(const std::string& execBinary);

    // App operations
    ActionResult UninstallPackage(const std::string& packageName, OutputLineCallback onLine = nullptr) const;
    ActionResult PurgePackage(
        const std::string& packageName,
        const std::string& desktopPath = "",
        OutputLineCallback onLine = nullptr
    ) const;
    ActionResult ForcePurgeBrokenPackage(
        const std::string& packageName,
        const std::string& desktopPath = "",
        OutputLineCallback onLine = nullptr
    ) const;
    ActionResult InstallLocalDeb(const std::string& debPath, OutputLineCallback onLine = nullptr) const;
    bool SetAppHidden(const std::string& desktopPath, bool hide) const;
    bool RemoveOrphanIcon(const std::string& desktopPath) const;
    bool DeleteUserFile(const std::string& path) const;
    bool DeleteLocalApp(const std::string& appDir, const std::string& desktopPath) const;

    // Fix & Storage operations
    ActionResult RepairDpkg(OutputLineCallback onLine = nullptr) const;
    ActionResult PurgeLeftoverConfigs(
        const std::vector<std::string>& packageNames,
        OutputLineCallback onLine = nullptr
    ) const;
    ActionResult CleanAptCache(OutputLineCallback onLine = nullptr) const;
    ActionResult AutoremoveUnused(OutputLineCallback onLine = nullptr) const;
    ActionResult RestartLauncher(OutputLineCallback onLine = nullptr) const;
    uint64_t GetAptCacheSizeBytes() const;

    // Parsers exposed for unit testing
    static std::vector<PackageInfo> ParseDpkgQueryOutput(const std::string& output);
    static std::string ParseDpkgOwnerOutput(const std::string& output);
    static std::string FormatSizeKB(uint64_t sizeKB);

private:
    ActionResult WrapResult(const CommandResult& cmd) const;
    bool ExecutableExists(const std::string& execBinary) const;

    const ShellRunner& runner_;
    std::string applicationsDir_;
};

} // namespace zeromanager
