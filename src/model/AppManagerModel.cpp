#include "model/AppManagerModel.h"
#include "model/I18n.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace zeromanager {
namespace fs = std::filesystem;

namespace {

const std::unordered_set<std::string>& HardcodedProtectedPackages() {
    static const std::unordered_set<std::string> kProtected = {
        "zero-manager",
        "zerocare",
        "cz-manager",
        "applaunch",
        "cardputerzero-launcher",
        "systemd",
        "libc6",
        "apt",
        "dpkg",
        "sudo",
        "openssh-server",
        "coreutils",
        "bash",
        "udev",
        "dbus"
    };
    return kProtected;
}

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::vector<std::string> SplitTab(const std::string& line) {
    std::vector<std::string> cols;
    size_t start = 0;
    while (true) {
        size_t pos = line.find('\t', start);
        if (pos == std::string::npos) {
            cols.push_back(line.substr(start));
            break;
        }
        cols.push_back(line.substr(start, pos - start));
        start = pos + 1;
    }
    return cols;
}

bool SafeRemoveFile(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    std::error_code ec;
    return fs::remove(path, ec);
}

} // namespace

AppManagerModel::AppManagerModel(const ShellRunner& runner, std::string applicationsDir)
    : runner_(runner), applicationsDir_(std::move(applicationsDir)) {}

bool AppManagerModel::IsProtectedPackage(const std::string& packageName, bool essentialFlag) const {
    if (essentialFlag) {
        return true;
    }
    if (packageName.empty()) {
        return false;
    }
    return HardcodedProtectedPackages().count(ToLower(packageName)) > 0;
}

std::vector<PackageInfo> AppManagerModel::ParseDpkgQueryOutput(const std::string& output) {
    std::vector<PackageInfo> result;
    std::istringstream iss(output);
    std::string line;

    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        const auto cols = SplitTab(line);
        if (cols.size() < 4) {
            continue;
        }

        PackageInfo info;
        info.name = cols[0];
        info.version = cols[1];
        try {
            info.installedSizeKB = cols[2].empty() ? 0 : std::stoull(cols[2]);
        } catch (...) {
            info.installedSizeKB = 0;
        }
        info.status = cols[3];
        if (cols.size() >= 5) {
            info.essential = (ToLower(cols[4]) == "yes");
        }
        result.push_back(std::move(info));
    }
    return result;
}

std::string AppManagerModel::ParseDpkgOwnerOutput(const std::string& output) {
    // Expected format: "<package>: <path>"
    size_t colon = output.find(':');
    if (colon == std::string::npos || colon == 0) {
        return "";
    }
    std::string pkg = output.substr(0, colon);
    // Reject error lines such as "dpkg-query: no path found matching pattern ..."
    if (pkg == "dpkg-query" || pkg.find(' ') != std::string::npos) {
        return "";
    }
    return pkg;
}

std::string AppManagerModel::FormatSizeKB(uint64_t sizeKB) {
    std::ostringstream oss;
    if (sizeKB < 1024) {
        oss << sizeKB << " KB";
    } else if (sizeKB < 1024ULL * 1024ULL) {
        oss << std::fixed << std::setprecision(1) << (static_cast<double>(sizeKB) / 1024.0) << " MB";
    } else {
        oss << std::fixed << std::setprecision(2) << (static_cast<double>(sizeKB) / (1024.0 * 1024.0)) << " GB";
    }
    return oss.str();
}

namespace {

std::string ResolveBinaryOnPath(const std::string& execBinary) {
    if (execBinary.empty()) {
        return "";
    }
    if (execBinary.front() == '/') {
        return execBinary;
    }
    // CardputerZero APPLaunch .desktop files often use relative paths like "bin/flipper-one-remote".
    if (execBinary.find('/') != std::string::npos) {
        std::string applaunchCandidate = std::string("/usr/share/APPLaunch/") + execBinary;
        std::error_code ec;
        if (fs::exists(applaunchCandidate, ec)) {
            return applaunchCandidate;
        }
        return execBinary;
    }
#if defined(__unix__) || defined(__APPLE__)
    const char* pathEnv = std::getenv("PATH");
    if (pathEnv) {
        std::istringstream iss(pathEnv);
        std::string dir;
        while (std::getline(iss, dir, ':')) {
            if (dir.empty()) continue;
            std::string candidate = dir + "/" + execBinary;
            if (access(candidate.c_str(), X_OK) == 0) {
                return candidate;
            }
        }
    }
#endif
    return execBinary;
}

std::unordered_map<std::string, std::string> ParseDpkgOwnerBatch(const std::string& output) {
    std::unordered_map<std::string, std::string> pathToPkg;
    std::istringstream iss(output);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        size_t colon = line.find(':');
        if (colon == std::string::npos || colon == 0) continue;
        std::string pkg = line.substr(0, colon);
        if (pkg == "dpkg-query" || pkg.find(' ') != std::string::npos) continue;
        std::string path = line.substr(colon + 1);
        size_t start = path.find_first_not_of(' ');
        if (start != std::string::npos) {
            path = path.substr(start);
            pathToPkg[path] = pkg;
        }
    }
    return pathToPkg;
}

} // namespace

bool AppManagerModel::ExecutableExists(const std::string& execBinary) const {
    if (execBinary.empty()) {
        return false;
    }
    const std::string resolved = ResolveBinaryOnPath(execBinary);
    std::error_code ec;
    return fs::exists(resolved, ec);
}

std::vector<ManagedApp> AppManagerModel::ScanApps() const {
    std::vector<ManagedApp> apps;

    // 1. Batch-load all dpkg package metadata once.
    const CommandResult dpkgRes = runner_.Run({
        "dpkg-query", "-W",
        "-f=${Package}\t${Version}\t${Installed-Size}\t${Status}\t${Essential}\n"
    });
    std::unordered_map<std::string, PackageInfo> pkgMap;
    if (dpkgRes.ok()) {
        for (auto& info : ParseDpkgQueryOutput(dpkgRes.output)) {
            pkgMap[info.name] = std::move(info);
        }
    }

    // 2. Parse .desktop entries from APPLaunch dir and user ~/.local/share/applications (deduped by filename).
    std::vector<std::string> scanDirs = {applicationsDir_};
    if (const char* home = std::getenv("HOME")) {
        if (home[0] != '\0') {
            scanDirs.push_back(std::string(home) + "/.local/share/applications");
        }
    }
    std::error_code ec;
    std::unordered_set<std::string> seenDesktopNames;
    std::vector<std::string> queryPaths;
    for (const auto& dirPath : scanDirs) {
        if (!fs::exists(dirPath, ec)) {
            continue;
        }
        for (const auto& dirEntry : fs::directory_iterator(dirPath, ec)) {
            if (!dirEntry.is_regular_file() || dirEntry.path().extension() != ".desktop") {
                continue;
            }
            const std::string fname = dirEntry.path().filename().string();
            if (!seenDesktopNames.insert(fname).second) {
                continue;
            }
            const DesktopEntry desktop = DesktopParser::ParseFile(dirEntry.path().string());
            if (!desktop.valid) {
                continue;
            }

            ManagedApp app;
            app.name = desktop.name;
            app.desktopPath = desktop.filePath;
            app.iconPath = desktop.icon;
            app.execBinary = ResolveBinaryOnPath(desktop.execBinary);
            app.hidden = desktop.noDisplay;

            if (!app.execBinary.empty()) {
                queryPaths.push_back(app.execBinary);
            }
            // Fallback: also query the .desktop file itself so wrapper/symlink apps still map to their .deb package.
            if (!app.desktopPath.empty()) {
                queryPaths.push_back(app.desktopPath);
            }
            apps.push_back(std::move(app));
        }
    }

    // 3. Single batched `dpkg-query -S` call for ALL apps (10-20x faster than 40 separate calls!).
    std::unordered_map<std::string, std::string> ownerMap;
    if (!queryPaths.empty()) {
        std::vector<std::string> cmd = {"dpkg-query", "-S"};
        cmd.insert(cmd.end(), queryPaths.begin(), queryPaths.end());
        const CommandResult ownerRes = runner_.Run(cmd);
        // Note: dpkg-query -S returns non-zero if ANY single path is unowned,
        // so parse stdout regardless of exit code.
        ownerMap = ParseDpkgOwnerBatch(ownerRes.output);
    }

    // 4. Attach package metadata and status flags.
    for (auto& app : apps) {
        auto ownerIt = ownerMap.find(app.execBinary);
        if (ownerIt == ownerMap.end()) {
            ownerIt = ownerMap.find(app.desktopPath);
        }
        if (ownerIt != ownerMap.end()) {
            app.packageName = ownerIt->second;
        }

        bool essential = false;
        if (!app.packageName.empty()) {
            auto it = pkgMap.find(app.packageName);
            if (it != pkgMap.end()) {
                app.version = it->second.version;
                app.installedSizeKB = it->second.installedSizeKB;
                app.brokenPkg = it->second.isBroken();
                essential = it->second.essential;
            }
        }

        app.protectedPkg = IsProtectedPackage(app.packageName, essential);
        app.orphanIcon = app.packageName.empty() && !ExecutableExists(app.execBinary);

        // Fallback size calculation when dpkg Installed-Size is missing/0 or app is local.
        if (app.installedSizeKB == 0) {
            uint64_t totalBytes = 0;
            std::error_code szEc;
            const std::string localDir = ExtractSafeLocalAppDir(app.execBinary);
            if (!localDir.empty() && fs::exists(localDir, szEc)) {
                size_t filesSeen = 0;
                fs::recursive_directory_iterator it(localDir, fs::directory_options::skip_permission_denied, szEc);
                fs::recursive_directory_iterator end;
                for (; !szEc && it != end && filesSeen < 500; it.increment(szEc)) {
                    if (it->is_regular_file(szEc)) {
                        totalBytes += it->file_size(szEc);
                        ++filesSeen;
                    }
                }
            } else if (!app.execBinary.empty() && fs::is_regular_file(app.execBinary, szEc)) {
                totalBytes = fs::file_size(app.execBinary, szEc);
            }
            if (totalBytes > 0) {
                app.installedSizeKB = std::max<uint64_t>(1, totalBytes / 1024ULL);
            }
        }
    }

    std::sort(apps.begin(), apps.end(), [](const ManagedApp& a, const ManagedApp& b) {
        return ToLower(a.name) < ToLower(b.name);
    });
    return apps;
}

std::vector<PackageInfo> AppManagerModel::QueryBrokenPackages() const {
    std::vector<PackageInfo> broken;
    const CommandResult res = runner_.Run({
        "dpkg-query", "-W",
        "-f=${Package}\t${Version}\t${Installed-Size}\t${Status}\t${Essential}\n"
    });
    if (!res.ok()) {
        return broken;
    }
    for (auto& info : ParseDpkgQueryOutput(res.output)) {
        if (info.isBroken()) {
            broken.push_back(std::move(info));
        }
    }
    return broken;
}

std::vector<PackageInfo> AppManagerModel::QueryLeftoverConfigPackages() const {
    std::vector<PackageInfo> leftovers;
    const CommandResult res = runner_.Run({
        "dpkg-query", "-W",
        "-f=${Package}\t${Version}\t${Installed-Size}\t${Status}\t${Essential}\n"
    });
    if (!res.ok()) {
        return leftovers;
    }
    for (auto& info : ParseDpkgQueryOutput(res.output)) {
        if (info.isLeftoverConfig() && !IsProtectedPackage(info.name, info.essential)) {
            leftovers.push_back(std::move(info));
        }
    }
    return leftovers;
}

std::vector<ManagedApp> AppManagerModel::QueryOrphanIcons(const std::vector<ManagedApp>& apps) const {
    std::vector<ManagedApp> orphans;
    for (const auto& app : apps) {
        if (app.orphanIcon) {
            orphans.push_back(app);
        }
    }
    return orphans;
}

std::vector<DebFileInfo> AppManagerModel::ScanLocalDebFiles(const std::vector<std::string>& searchDirs) const {
    std::vector<DebFileInfo> results;
    std::unordered_set<std::string> seen;

    for (const auto& dirStr : searchDirs) {
        std::error_code ec;
        fs::path root(dirStr);
        if (!fs::exists(root, ec) || !fs::is_directory(root, ec)) {
            continue;
        }
        fs::recursive_directory_iterator it(
            root,
            fs::directory_options::skip_permission_denied,
            ec
        );
        fs::recursive_directory_iterator end;
        for (; !ec && it != end; it.increment(ec)) {
            if (it.depth() > 3) {
                it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file(ec)) {
                continue;
            }
            if (it->path().extension() != ".deb") {
                continue;
            }
            std::string fullPath = it->path().string();
            if (!seen.insert(fullPath).second) {
                continue;
            }
            DebFileInfo info;
            info.path = fullPath;
            info.fileName = it->path().filename().string();
            info.sizeBytes = it->file_size(ec);
            results.push_back(std::move(info));
        }
    }

    std::sort(results.begin(), results.end(), [](const DebFileInfo& a, const DebFileInfo& b) {
        return ToLower(a.fileName) < ToLower(b.fileName);
    });
    return results;
}

bool AppManagerModel::IsSafeUserFileToDelete(const std::string& path) {
    if (path.empty() || path.find("..") != std::string::npos) {
        return false;
    }
    static const char* kBlockedPrefixes[] = {
        "/bin", "/boot", "/dev", "/etc", "/lib", "/lib64",
        "/proc", "/root", "/run", "/sbin", "/sys", "/usr", "/var"
    };
    for (const char* prefix : kBlockedPrefixes) {
        std::string p(prefix);
        if (path == p || path.rfind(p + "/", 0) == 0) {
            return false;
        }
    }
    return true;
}

ActionResult AppManagerModel::WrapResult(const CommandResult& cmd) const {
    ActionResult out;
    out.success = cmd.ok();
    out.rawOutput = cmd.output;
    if (!out.success) {
        out.friendlyError = ErrorTranslator::Translate(cmd.output);
    }
    return out;
}

ActionResult AppManagerModel::UninstallPackage(
    const std::string& packageName,
    OutputLineCallback onLine
) const {
    if (IsProtectedPackage(packageName)) {
        ActionResult blocked;
        blocked.success = false;
        blocked.friendlyError = {
            true,
            I18n::Tr(StrKey::ErrProtectedTitle),
            I18n::Tr(StrKey::ErrProtectedMsg),
            I18n::Tr(StrKey::ErrProtectedHint),
            ErrorAction::None
        };
        return blocked;
    }
    return WrapResult(runner_.Run({"sudo", "-n", "/usr/bin/apt-get", "remove", "-y", "--", packageName}, std::move(onLine)));
}

ActionResult AppManagerModel::PurgePackage(
    const std::string& packageName,
    const std::string& desktopPath,
    OutputLineCallback onLine
) const {
    if (IsProtectedPackage(packageName)) {
        ActionResult blocked;
        blocked.success = false;
        blocked.friendlyError = {
            true,
            I18n::Tr(StrKey::ErrProtectedTitle),
            I18n::Tr(StrKey::ErrProtectedMsg),
            I18n::Tr(StrKey::ErrProtectedHint),
            ErrorAction::None
        };
        return blocked;
    }
    ActionResult res = WrapResult(runner_.Run({"sudo", "-n", "/usr/bin/apt-get", "purge", "-y", "--", packageName}, std::move(onLine)));
    if (res.success && !desktopPath.empty()) {
        std::error_code ec;
        if (fs::exists(desktopPath, ec)) {
            runner_.Run({"sudo", "-n", "/usr/bin/rm", "-f", "--", desktopPath});
        }
    }
    return res;
}

ActionResult AppManagerModel::ForcePurgeBrokenPackage(
    const std::string& packageName,
    const std::string& desktopPath,
    OutputLineCallback onLine
) const {
    if (IsProtectedPackage(packageName)) {
        ActionResult blocked;
        blocked.success = false;
        blocked.friendlyError = {
            true,
            I18n::Tr(StrKey::ErrProtectedTitle),
            I18n::Tr(StrKey::ErrProtectedMsg),
            I18n::Tr(StrKey::ErrProtectedHint),
            ErrorAction::None
        };
        return blocked;
    }
    if (!desktopPath.empty()) {
        runner_.Run({"sudo", "-n", "/usr/bin/rm", "-f", "--", desktopPath});
    }
    return WrapResult(runner_.Run(
        {"sudo", "-n", "/usr/bin/dpkg", "--purge", "--force-remove-reinstreq", "--", packageName},
        std::move(onLine)
    ));
}

ActionResult AppManagerModel::InstallLocalDeb(const std::string& debPath, OutputLineCallback onLine) const {
    return WrapResult(runner_.Run({"sudo", "-n", "/usr/bin/dpkg", "-i", "--", debPath}, std::move(onLine)));
}

bool AppManagerModel::SetAppHidden(const std::string& desktopPath, bool hide) const {
    return DesktopParser::SetNoDisplay(desktopPath, hide);
}

bool AppManagerModel::RemoveOrphanIcon(const std::string& desktopPath) const {
    if (SafeRemoveFile(desktopPath)) {
        return true;
    }
    return runner_.Run({"sudo", "-n", "/usr/bin/rm", "-f", "--", desktopPath}).ok();
}

bool AppManagerModel::DeleteUserFile(const std::string& path) const {
    if (!IsSafeUserFileToDelete(path)) {
        return false;
    }
    return SafeRemoveFile(path);
}

std::string AppManagerModel::ExtractSafeLocalAppDir(const std::string& execBinary) {
    if (execBinary.empty() || execBinary.find("..") != std::string::npos) {
        return "";
    }
    // Must start with "/home/<user>/<appdir>/..."
    if (execBinary.rfind("/home/", 0) != 0) {
        return "";
    }
    size_t userStart = 6;
    size_t userEnd = execBinary.find('/', userStart);
    if (userEnd == std::string::npos || userEnd == userStart) {
        return "";
    }
    size_t dirStart = userEnd + 1;
    size_t dirEnd = execBinary.find('/', dirStart);
    // Require at least one file inside <appdir> so we never match /home/<user>/script.sh
    if (dirEnd == std::string::npos || dirEnd == dirStart) {
        return "";
    }
    std::string appDirName = execBinary.substr(dirStart, dirEnd - dirStart);
    if (appDirName.empty() || appDirName.front() == '.') {
        return "";
    }
    static const std::unordered_set<std::string> kBlockedHomeDirs = {
        "downloads", "desktop", "documents", "pictures", "videos",
        "music", "public", "templates", "firmwares", "zero-manager-test", "zero-flasher-test"
    };
    if (kBlockedHomeDirs.count(ToLower(appDirName)) > 0) {
        return "";
    }
    return execBinary.substr(0, dirEnd);
}

bool AppManagerModel::DeleteLocalApp(const std::string& appDir, const std::string& desktopPath) const {
    if (appDir.empty() || ExtractSafeLocalAppDir(appDir + "/dummy") != appDir) {
        return false;
    }
    if (!desktopPath.empty()) {
        RemoveOrphanIcon(desktopPath);
    }
    std::error_code ec;
    fs::remove_all(appDir, ec);
    return !ec;
}

ActionResult AppManagerModel::RepairDpkg(OutputLineCallback onLine) const {
    CommandResult cfg = runner_.Run({"sudo", "-n", "/usr/bin/dpkg", "--configure", "-a"}, onLine);
    if (!cfg.ok()) {
        return WrapResult(cfg);
    }
    CommandResult fix = runner_.Run({"sudo", "-n", "/usr/bin/apt-get", "install", "-f", "-y"}, std::move(onLine));
    fix.output = cfg.output + "\n" + fix.output;
    return WrapResult(fix);
}

ActionResult AppManagerModel::PurgeLeftoverConfigs(
    const std::vector<std::string>& packageNames,
    OutputLineCallback onLine
) const {
    std::vector<std::string> cmd = {"sudo", "-n", "/usr/bin/dpkg", "--purge", "--"};
    for (const auto& pkg : packageNames) {
        if (!pkg.empty() && !IsProtectedPackage(pkg)) {
            cmd.push_back(pkg);
        }
    }
    if (cmd.size() <= 5) {
        ActionResult ok;
        ok.success = true;
        return ok;
    }
    return WrapResult(runner_.Run(cmd, std::move(onLine)));
}

ActionResult AppManagerModel::CleanAptCache(OutputLineCallback onLine) const {
    return WrapResult(runner_.Run({"sudo", "-n", "/usr/bin/apt-get", "clean"}, std::move(onLine)));
}

ActionResult AppManagerModel::AutoremoveUnused(OutputLineCallback onLine) const {
    return WrapResult(runner_.Run({"sudo", "-n", "/usr/bin/apt-get", "autoremove", "-y"}, std::move(onLine)));
}

ActionResult AppManagerModel::RestartLauncher(OutputLineCallback onLine) const {
    // Verified on Cardputer Zero (Debian 13): APPLaunch.service runs as a user systemd unit.
    return WrapResult(runner_.Run({"systemctl", "--user", "restart", "APPLaunch.service"}, std::move(onLine)));
}

uint64_t AppManagerModel::GetAptCacheSizeBytes() const {
    uint64_t total = 0;
    std::error_code ec;
    const fs::path cacheDir("/var/cache/apt/archives");
    if (!fs::exists(cacheDir, ec)) {
        return 0;
    }
    for (const auto& entry : fs::directory_iterator(cacheDir, ec)) {
        if (entry.is_regular_file(ec) && entry.path().extension() == ".deb") {
            total += entry.file_size(ec);
        }
    }
    return total;
}

} // namespace zeromanager
