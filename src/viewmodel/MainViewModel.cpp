#include "viewmodel/MainViewModel.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <thread>

namespace zeromanager {
namespace {

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

constexpr int kHomeMenuCount = 12;   // Health, Tasks, Apps, Fix, Network, Storage, DiskAnalyzer, Hardware, Startup, Backup, Status, Lang
constexpr int kFixMenuCount = 5;     // Repair dpkg, Broken Pkgs (info), Orphan Icons (info), Leftover Cfg (info), Reload Home
constexpr int kStorageMenuCount = 3; // APT Cache, Disk Analyzer, TF Card Speed Test
constexpr int kHardwareMenuCount = 2;// 46-Key Tester, Screen Dead-Pixel Test
constexpr int kBackupMenuCount = 2;  // Export backup, Reload backup preview
constexpr int kStatusMenuCount = 4;  // Sync Time, Restart APPLaunch, Safe Reboot, Safe Shutdown

std::string ConfigDir() {
    const char* home = std::getenv("HOME");
    if (home && home[0] != '\0') {
        return std::string(home) + "/.config/zero-manager";
    }
    return ".";
}

std::string DefaultBackupPath() {
    return ConfigDir() + "/apps-backup.txt";
}

std::string DefaultFavoritesPath() {
    return ConfigDir() + "/favorites.txt";
}

} // namespace

MainViewModel::MainViewModel(AppManagerModel& appModel, const ShellRunner* shellRunner)
    : appModel_(appModel),
      shellRunner_(shellRunner ? *shellRunner : fallbackRunner_),
      networkModel_(shellRunner_),
      startupModel_(shellRunner_),
      toolsModel_(shellRunner_),
      favorites_(SystemToolsModel::LoadFavorites(DefaultFavoritesPath())),
      kernelVersion_(SystemToolsModel::ReadKernelVersion()) {}

void MainViewModel::Notify() {
    if (onChange_) {
        onChange_();
    }
}

std::string MainViewModel::AppFavoriteKey(const ManagedApp& app) const {
    return app.desktopPath.empty() ? app.name : app.desktopPath;
}

TaskState MainViewModel::GetTaskSnapshot() const {
    std::lock_guard<std::mutex> lock(taskMutex_);
    return task_;
}

void MainViewModel::OpenScreen(ScreenId screen) {
    screen_ = screen;
    modal_ = ModalType::None;
    cursor_ = 0;
    modalCursor_ = 0;
    searchActive_ = false;
    searchQuery_.clear();

    switch (screen_) {
        case ScreenId::Health:
            RefreshHealth();
            break;
        case ScreenId::Tasks:
            RefreshTasks();
            break;
        case ScreenId::Apps:
            RefreshApps();
            break;
        case ScreenId::Fix:
            RefreshFixData();
            break;
        case ScreenId::Network:
            RefreshNetwork();
            break;
        case ScreenId::Storage:
            RefreshStorageData();
            break;
        case ScreenId::DiskAnalyzer:
            RefreshDiskAnalyzer();
            break;
        case ScreenId::Hardware:
            RefreshHardware();
            break;
        case ScreenId::Startup:
            RefreshStartupServices();
            break;
        case ScreenId::Backup:
            RefreshBackup();
            break;
        case ScreenId::Status:
            RefreshStatus();
            break;
        case ScreenId::Home:
            break;
    }
    Notify();
}

void MainViewModel::RefreshHealth() {
    allApps_ = appModel_.ScanApps();
    brokenPackages_ = appModel_.QueryBrokenPackages();
    leftoverConfigs_ = appModel_.QueryLeftoverConfigPackages();
    orphanIcons_ = appModel_.QueryOrphanIcons(allApps_);
    systemStatus_ = SystemInfoModel::ReadCurrent();
    aptCacheBytes_ = appModel_.GetAptCacheSizeBytes();
    healthReport_ = HealthCheckModel::Evaluate(
        systemStatus_,
        aptCacheBytes_,
        brokenPackages_.size(),
        orphanIcons_.size(),
        leftoverConfigs_.size(),
        I18n::GetLanguage()
    );
}

void MainViewModel::RefreshTasks() {
    systemStatus_ = SystemInfoModel::ReadCurrent();
    processes_ = toolsModel_.ListTopProcesses(20);
}

void MainViewModel::RefreshApps() {
    allApps_ = appModel_.ScanApps();
    orphanIcons_ = appModel_.QueryOrphanIcons(allApps_);
    ApplyAppFilter();
}

void MainViewModel::RefreshFixData() {
    allApps_ = appModel_.ScanApps();
    brokenPackages_ = appModel_.QueryBrokenPackages();
    leftoverConfigs_ = appModel_.QueryLeftoverConfigPackages();
    orphanIcons_ = appModel_.QueryOrphanIcons(allApps_);
}

void MainViewModel::RefreshNetwork() {
    networkReport_ = networkModel_.RunDiagnostics(I18n::GetLanguage());
}

void MainViewModel::RefreshStorageData() {
    systemStatus_ = SystemInfoModel::ReadCurrent();
    aptCacheBytes_ = appModel_.GetAptCacheSizeBytes();
}

void MainViewModel::RefreshDiskAnalyzer() {
    diskEntries_ = toolsModel_.ScanDefaultPaths(20);
}

void MainViewModel::RefreshHardware() {
    systemStatus_ = SystemInfoModel::ReadCurrent();
    kernelVersion_ = SystemToolsModel::ReadKernelVersion();
}

void MainViewModel::RefreshStartupServices() {
    startupServices_ = startupModel_.ListEnabledServices();
}

void MainViewModel::RefreshBackup() {
    backupPackages_ = BackupModel::LoadFromFile(DefaultBackupPath());
    if (backupNotice_.empty()) {
        backupNotice_ = (I18n::GetLanguage() == Language::ZH)
            ? ("当前备份: " + std::to_string(backupPackages_.size()) + " 个包")
            : ("Saved: " + std::to_string(backupPackages_.size()) + " pkg(s)");
    }
}

void MainViewModel::RefreshStatus() {
    systemStatus_ = SystemInfoModel::ReadCurrent();
    brokenPackages_ = appModel_.QueryBrokenPackages();
}

void MainViewModel::SetSearchQuery(const std::string& query) {
    searchQuery_ = query;
    ApplyAppFilter();
    Notify();
}

void MainViewModel::ApplyAppFilter() {
    filteredApps_.clear();
    const std::string needle = ToLower(searchQuery_);
    for (const auto& app : allApps_) {
        if (needle.empty() ||
            ToLower(app.name).find(needle) != std::string::npos ||
            ToLower(app.packageName).find(needle) != std::string::npos) {
            filteredApps_.push_back(app);
        }
    }
    // Sort favorites to top, keeping alphabetical order within each group
    std::stable_sort(filteredApps_.begin(), filteredApps_.end(), [this](const ManagedApp& a, const ManagedApp& b) {
        bool fa = favorites_.count(AppFavoriteKey(a)) > 0;
        bool fb = favorites_.count(AppFavoriteKey(b)) > 0;
        if (fa != fb) return fa > fb;
        return ToLower(a.name) < ToLower(b.name);
    });
    if (cursor_ >= static_cast<int>(filteredApps_.size())) {
        cursor_ = filteredApps_.empty() ? 0 : static_cast<int>(filteredApps_.size()) - 1;
    }
}

void MainViewModel::BuildAppActions(const ManagedApp& app) {
    const bool zh = (I18n::GetLanguage() == Language::ZH);
    appActions_.clear();
    if (!app.execBinary.empty()) {
        appActions_.push_back({AppActionItem::Kind::Launch, zh ? "立即启动" : "Launch Now", true});
    }
    appActions_.push_back({AppActionItem::Kind::Info, I18n::Tr(StrKey::ActionInfo), true});
    const bool isFav = favorites_.count(AppFavoriteKey(app)) > 0;
    appActions_.push_back({
        AppActionItem::Kind::ToggleFavorite,
        isFav ? (zh ? "取消置顶收藏" : "Unpin Favorite") : (zh ? "置顶收藏 ★" : "Pin Favorite ★"),
        true
    });
    if (app.canHide()) {
        appActions_.push_back({
            AppActionItem::Kind::ToggleHide,
            I18n::Tr(app.hidden ? StrKey::ActionUnhide : StrKey::ActionHide),
            true
        });
    }
}

int MainViewModel::GetCurrentListSize() const {
    switch (screen_) {
        case ScreenId::Home: return kHomeMenuCount;
        case ScreenId::Health: return static_cast<int>(healthReport_.issues.size());
        case ScreenId::Tasks: return static_cast<int>(processes_.size());
        case ScreenId::Apps: return static_cast<int>(filteredApps_.size());
        case ScreenId::Fix: return kFixMenuCount;
        case ScreenId::Network: return static_cast<int>(networkReport_.steps.size());
        case ScreenId::Storage: return kStorageMenuCount;
        case ScreenId::DiskAnalyzer: return static_cast<int>(diskEntries_.size());
        case ScreenId::Hardware: return kHardwareMenuCount;
        case ScreenId::Startup: return static_cast<int>(startupServices_.size());
        case ScreenId::Backup: return kBackupMenuCount;
        case ScreenId::Status: return kStatusMenuCount;
    }
    return 0;
}

void MainViewModel::MoveSelection(int delta) {
    if (modal_ == ModalType::AppActions) {
        if (appActions_.empty()) return;
        const int n = static_cast<int>(appActions_.size());
        modalCursor_ = (modalCursor_ + delta + n) % n;
        Notify();
        return;
    }
    if (modal_ == ModalType::Confirm) {
        modalCursor_ = (modalCursor_ == 0) ? 1 : 0; // 0: Cancel, 1: Confirm
        Notify();
        return;
    }
    if (modal_ != ModalType::None) {
        return;
    }

    const int count = GetCurrentListSize();
    if (count <= 0) return;
    cursor_ = (cursor_ + delta + count) % count;
    Notify();
}

void MainViewModel::StartConfirm(ConfirmAction action, const std::string& title, const std::string& message) {
    pendingAction_ = action;
    confirmTitle_ = title;
    confirmMessage_ = message;
    modal_ = ModalType::Confirm;
    modalCursor_ = 0; // Default to Cancel for safety
    Notify();
}

void MainViewModel::ExecuteConfirmedAction() {
    const ConfirmAction action = pendingAction_;
    const std::string pkg = pendingTargetPkg_;
    const int targetPid = pendingTargetPid_;
    pendingAction_ = ConfirmAction::None;

    switch (action) {
        case ConfirmAction::KillProcess:
            RunTaskSyncOrAsync(I18n::GetLanguage() == Language::ZH ? "结束进程" : "Stop Process",
                [this, targetPid, pkg](OutputLineCallback cb) {
                    CommandResult cmd = toolsModel_.KillProcess(targetPid, pkg, std::move(cb));
                    ActionResult out;
                    out.success = cmd.ok();
                    out.rawOutput = cmd.output;
                    if (!out.success) out.friendlyError = ErrorTranslator::Translate(cmd.output);
                    return out;
                });
            break;
        case ConfirmAction::DropCaches:
            RunTaskSyncOrAsync(I18n::GetLanguage() == Language::ZH ? "同步缓存" : "Sync Buffers",
                [this](OutputLineCallback cb) {
                    CommandResult cmd = toolsModel_.DropCaches(std::move(cb));
                    ActionResult out;
                    out.success = cmd.ok();
                    out.rawOutput = cmd.output;
                    if (!out.success) out.friendlyError = ErrorTranslator::Translate(cmd.output);
                    return out;
                });
            break;
        case ConfirmAction::RunDiskBenchmark:
            RunTaskSyncOrAsync(I18n::GetLanguage() == Language::ZH ? "TF 卡测速" : "TF Speed Test",
                [this](OutputLineCallback cb) {
                    if (cb) cb("Benchmarking 8 MB write & read...");
                    lastBenchmark_ = SystemToolsModel::RunDiskSpeedTest("", 8);
                    ActionResult out;
                    out.success = lastBenchmark_.success;
                    out.rawOutput = lastBenchmark_.message;
                    if (cb) cb(lastBenchmark_.message);
                    if (!out.success) out.friendlyError = ErrorTranslator::Translate(lastBenchmark_.message);
                    return out;
                });
            break;
        case ConfirmAction::ToggleStartupService: {
            const bool en = pendingServiceEnable_;
            const bool usr = pendingServiceUserUnit_;
            RunTaskSyncOrAsync(pkg, [this, pkg, en, usr](OutputLineCallback cb) {
                CommandResult cmd = startupModel_.SetServiceEnabled(pkg, en, usr, std::move(cb));
                ActionResult out;
                out.success = cmd.ok();
                out.rawOutput = cmd.output;
                if (!out.success) out.friendlyError = ErrorTranslator::Translate(cmd.output);
                return out;
            });
            break;
        }
        case ConfirmAction::ReconnectWifi:
            RunTaskSyncOrAsync(I18n::Tr(StrKey::MenuNetwork), [this](OutputLineCallback cb) {
                CommandResult cmd = networkModel_.ReconnectWifi(std::move(cb));
                ActionResult out;
                out.success = cmd.ok();
                out.rawOutput = cmd.output;
                if (!out.success) out.friendlyError = ErrorTranslator::Translate(cmd.output);
                return out;
            });
            break;
        case ConfirmAction::SyncTime:
            RunTaskSyncOrAsync(I18n::GetLanguage() == Language::ZH ? "网络校时" : "Sync Time", [this](OutputLineCallback cb) {
                CommandResult cmd = shellRunner_.Run({"sudo", "-n", "/usr/bin/systemctl", "restart", "systemd-timesyncd"}, std::move(cb));
                ActionResult out;
                out.success = cmd.ok();
                out.rawOutput = cmd.output;
                if (!out.success) out.friendlyError = ErrorTranslator::Translate(cmd.output);
                return out;
            });
            break;
        case ConfirmAction::SafeReboot:
            shellRunner_.Run({"sudo", "-n", "/usr/bin/systemctl", "reboot"});
            modal_ = ModalType::None;
            Notify();
            break;
        case ConfirmAction::SafeShutdown:
            shellRunner_.Run({"sudo", "-n", "/usr/bin/systemctl", "poweroff"});
            modal_ = ModalType::None;
            Notify();
            break;
        case ConfirmAction::RepairDpkg:
            RunTaskSyncOrAsync(I18n::Tr(StrKey::FixRepairDpkg), [this](OutputLineCallback cb) {
                return appModel_.RepairDpkg(std::move(cb));
            });
            break;
        case ConfirmAction::CleanAptCache:
            RunTaskSyncOrAsync(I18n::Tr(StrKey::StorageAptCache), [this](OutputLineCallback cb) {
                return appModel_.CleanAptCache(std::move(cb));
            });
            break;
        case ConfirmAction::RestartLauncher:
            RunTaskSyncOrAsync(I18n::Tr(StrKey::FixReloadHome), [this](OutputLineCallback cb) {
                return appModel_.RestartLauncher(std::move(cb));
            });
            break;
        case ConfirmAction::None:
            modal_ = ModalType::None;
            Notify();
            break;
    }
}

void MainViewModel::RunTaskSyncOrAsync(
    const std::string& title,
    std::function<ActionResult(OutputLineCallback)> fn
) {
    {
        std::lock_guard<std::mutex> lock(taskMutex_);
        task_ = TaskState{};
        task_.running = true;
        task_.title = title;
        task_.progressPercent = 15;
        task_.statusLine = title + "...";
    }
    modal_ = ModalType::Progress;
    Notify();

    std::thread([this, fn = std::move(fn)]() {
        auto onLine = [this](const std::string& line) {
            std::lock_guard<std::mutex> lock(taskMutex_);
            if (task_.logLines.size() > 200) {
                task_.logLines.erase(task_.logLines.begin());
            }
            task_.logLines.push_back(line);
            task_.statusLine = line;
            if (task_.progressPercent < 92) {
                task_.progressPercent += 4;
            }
        };

        ActionResult res = fn(onLine);

        {
            std::lock_guard<std::mutex> lock(taskMutex_);
            task_.running = false;
            task_.finished = true;
            task_.success = res.success;
            task_.progressPercent = 100;
            if (!res.success) {
                task_.statusLine = res.friendlyError.title + ": " + res.friendlyError.message;
                task_.errorHint = res.friendlyError.hint;
            } else {
                task_.statusLine = res.rawOutput.empty() ? "Done" : res.rawOutput;
                task_.errorHint.clear();
            }
        }
        modal_ = ModalType::Result;
        Notify();
    }).detach();
}

void MainViewModel::OnEnter() {
    if (modal_ == ModalType::Progress) {
        return;
    }
    if (modal_ == ModalType::AppInfo) {
        modal_ = ModalType::None;
        Notify();
        return;
    }
    if (modal_ == ModalType::Result) {
        const bool ok = GetTaskSnapshot().success;
        modal_ = ModalType::None;
        if (screen_ == ScreenId::Tasks) {
            RefreshTasks();
        } else if (screen_ == ScreenId::Storage) {
            RefreshStorageData();
        } else if (screen_ == ScreenId::Fix && ok) {
            RefreshFixData();
        } else if (screen_ == ScreenId::Startup && ok) {
            RefreshStartupServices();
        }
        Notify();
        return;
    }
    if (modal_ == ModalType::Confirm) {
        if (modalCursor_ == 1) {
            ExecuteConfirmedAction();
        } else {
            modal_ = ModalType::None;
            Notify();
        }
        return;
    }
    if (modal_ == ModalType::AppActions) {
        if (modalCursor_ < 0 || modalCursor_ >= static_cast<int>(appActions_.size())) return;
        const auto act = appActions_[static_cast<size_t>(modalCursor_)].kind;

        if (act == AppActionItem::Kind::Launch) {
            const std::string bin = selectedApp_.execBinary;
            modal_ = ModalType::None;
            if (!bin.empty()) {
                // Launch detached in background
                shellRunner_.Run({"sh", "-c", "nohup \"" + bin + "\" >/dev/null 2>&1 &"});
            }
            Notify();
        } else if (act == AppActionItem::Kind::Info) {
            modal_ = ModalType::AppInfo;
            Notify();
        } else if (act == AppActionItem::Kind::ToggleFavorite) {
            const std::string key = AppFavoriteKey(selectedApp_);
            if (favorites_.count(key) > 0) favorites_.erase(key);
            else favorites_.insert(key);
            SystemToolsModel::SaveFavorites(DefaultFavoritesPath(), favorites_);
            modal_ = ModalType::None;
            ApplyAppFilter();
            Notify();
        } else if (act == AppActionItem::Kind::ToggleHide) {
            appModel_.SetAppHidden(selectedApp_.desktopPath, !selectedApp_.hidden);
            modal_ = ModalType::None;
            RefreshApps();
            Notify();
        } else {
            modal_ = ModalType::None;
            Notify();
        }
        return;
    }

    const bool zh = (I18n::GetLanguage() == Language::ZH);

    // Screen-level Enter
    if (screen_ == ScreenId::Home) {
        switch (cursor_) {
            case 0: OpenScreen(ScreenId::Health); break;
            case 1: OpenScreen(ScreenId::Tasks); break;
            case 2: OpenScreen(ScreenId::Apps); break;
            case 3: OpenScreen(ScreenId::Fix); break;
            case 4: OpenScreen(ScreenId::Network); break;
            case 5: OpenScreen(ScreenId::Storage); break;
            case 6: OpenScreen(ScreenId::DiskAnalyzer); break;
            case 7: OpenScreen(ScreenId::Hardware); break;
            case 8: OpenScreen(ScreenId::Startup); break;
            case 9: OpenScreen(ScreenId::Backup); break;
            case 10: OpenScreen(ScreenId::Status); break;
            case 11: ToggleLanguage(); break;
            default: break;
        }
    } else if (screen_ == ScreenId::Health) {
        if (cursor_ >= 0 && cursor_ < static_cast<int>(healthReport_.issues.size())) {
            const auto kind = healthReport_.issues[static_cast<size_t>(cursor_)].kind;
            if (kind == HealthIssueKind::BrokenPackage ||
                kind == HealthIssueKind::OrphanIcon ||
                kind == HealthIssueKind::LeftoverConfig) {
                OpenScreen(ScreenId::Fix);
            } else if (kind == HealthIssueKind::AptCacheLarge ||
                       kind == HealthIssueKind::LowDiskSpace) {
                OpenScreen(ScreenId::Storage);
            } else if (kind == HealthIssueKind::HighMemoryUsage) {
                OpenScreen(ScreenId::Tasks);
            }
        } else {
            RefreshHealth();
            Notify();
        }
    } else if (screen_ == ScreenId::Tasks) {
        if (cursor_ >= 0 && cursor_ < static_cast<int>(processes_.size())) {
            const auto& p = processes_[static_cast<size_t>(cursor_)];
            if (!p.protectedProc) {
                pendingTargetPid_ = p.pid;
                pendingTargetPkg_ = p.name;
                StartConfirm(
                    ConfirmAction::KillProcess,
                    zh ? "结束该进程?" : "Stop process?",
                    p.name + " (PID " + std::to_string(p.pid) + ")"
                );
            }
        } else {
            RefreshTasks();
            Notify();
        }
    } else if (screen_ == ScreenId::Apps) {
        if (cursor_ >= 0 && cursor_ < static_cast<int>(filteredApps_.size())) {
            selectedApp_ = filteredApps_[static_cast<size_t>(cursor_)];
            BuildAppActions(selectedApp_);
            modal_ = ModalType::AppActions;
            modalCursor_ = 0;
            Notify();
        }
    } else if (screen_ == ScreenId::Fix) {
        if (cursor_ == 0) {
            StartConfirm(ConfirmAction::RepairDpkg, I18n::Tr(StrKey::FixRepairDpkg), "dpkg --configure -a && apt -f install");
        } else if (cursor_ == 4) {
            StartConfirm(ConfirmAction::RestartLauncher, I18n::Tr(StrKey::FixReloadHome), "APPLaunch");
        }
        // Items 1/2/3 are read-only diagnostic counts in the store-compliant edition
    } else if (screen_ == ScreenId::Network) {
        if (!networkReport_.allPassed) {
            StartConfirm(
                ConfirmAction::ReconnectWifi,
                I18n::Tr(StrKey::MenuNetwork),
                zh ? "重新扫描 Wi-Fi?" : "Rescan Wi-Fi?"
            );
        } else {
            RefreshNetwork();
            Notify();
        }
    } else if (screen_ == ScreenId::Storage) {
        if (cursor_ == 0) {
            StartConfirm(ConfirmAction::CleanAptCache, I18n::Tr(StrKey::StorageAptCache), "apt-get clean");
        } else if (cursor_ == 1) {
            OpenScreen(ScreenId::DiskAnalyzer);
        } else if (cursor_ == 2) {
            StartConfirm(
                ConfirmAction::RunDiskBenchmark,
                zh ? "TF 卡测速 (8MB)?" : "TF Speed Test (8MB)?",
                zh ? "写入临时文件测试后自动删除" : "Writes temp file & deletes it"
            );
        }
    } else if (screen_ == ScreenId::DiskAnalyzer) {
        RefreshDiskAnalyzer();
        Notify();
    } else if (screen_ == ScreenId::Startup) {
        if (cursor_ >= 0 && cursor_ < static_cast<int>(startupServices_.size())) {
            const auto& svc = startupServices_[static_cast<size_t>(cursor_)];
            if (!svc.essential) {
                pendingTargetPkg_ = svc.unitName;
                pendingServiceEnable_ = false;
                pendingServiceUserUnit_ = svc.userUnit;
                StartConfirm(
                    ConfirmAction::ToggleStartupService,
                    zh ? "关闭开机自启?" : "Disable service?",
                    svc.unitName
                );
            }
        }
    } else if (screen_ == ScreenId::Backup) {
        if (cursor_ == 0) {
            allApps_ = appModel_.ScanApps();
            const bool saved = BackupModel::SaveToFile(DefaultBackupPath(), allApps_);
            backupPackages_ = BackupModel::LoadFromFile(DefaultBackupPath());
            backupNotice_ = saved
                ? ((zh ? "已备份 " : "Saved ") + std::to_string(backupPackages_.size()) + (zh ? " 个应用" : " apps"))
                : (zh ? "备份失败" : "Save failed");
            Notify();
        } else {
            backupNotice_.clear();
            RefreshBackup();
            Notify();
        }
    } else if (screen_ == ScreenId::Status) {
        if (cursor_ == 0) {
            StartConfirm(
                ConfirmAction::SyncTime,
                zh ? "网络校时" : "Sync Time",
                "systemd-timesyncd"
            );
        } else if (cursor_ == 1) {
            StartConfirm(
                ConfirmAction::RestartLauncher,
                zh ? "重启桌面?" : "Restart Desktop?",
                "APPLaunch"
            );
        } else if (cursor_ == 2) {
            StartConfirm(
                ConfirmAction::SafeReboot,
                zh ? "安全重启?" : "Safe Reboot?",
                "Cardputer Zero"
            );
        } else if (cursor_ == 3) {
            StartConfirm(
                ConfirmAction::SafeShutdown,
                zh ? "安全关机?" : "Safe Shutdown?",
                "Cardputer Zero"
            );
        }
    }
}

void MainViewModel::OnTab() {
    if (modal_ == ModalType::Progress || modal_ == ModalType::Result) {
        std::lock_guard<std::mutex> lock(taskMutex_);
        task_.showLog = !task_.showLog;
        Notify();
        return;
    }
    if (screen_ == ScreenId::Home && modal_ == ModalType::None) {
        ToggleLanguage();
        return;
    }
    if (screen_ == ScreenId::Tasks && modal_ == ModalType::None) {
        RefreshTasks();
        Notify();
        return;
    }
    if (screen_ == ScreenId::Apps && modal_ == ModalType::None) {
        searchActive_ = !searchActive_;
        if (!searchActive_) {
            searchQuery_.clear();
            ApplyAppFilter();
        }
        Notify();
    }
}

bool MainViewModel::OnBack() {
    if (modal_ == ModalType::Progress) {
        return true;
    }
    if (modal_ == ModalType::Result || modal_ == ModalType::AppInfo) {
        OnEnter();
        return true;
    }
    if (modal_ != ModalType::None) {
        modal_ = ModalType::None;
        Notify();
        return true;
    }
    if (searchActive_) {
        searchActive_ = false;
        searchQuery_.clear();
        ApplyAppFilter();
        Notify();
        return true;
    }
    if (screen_ != ScreenId::Home) {
        OpenScreen(ScreenId::Home);
        return true;
    }
    return false; // Exit app back to APPLaunch
}

void MainViewModel::OnCharInput(char ch) {
    if (screen_ == ScreenId::Apps && searchActive_ && modal_ == ModalType::None) {
        if (std::isprint(static_cast<unsigned char>(ch))) {
            searchQuery_.push_back(ch);
            ApplyAppFilter();
            Notify();
        }
    }
}

void MainViewModel::OnBackspace() {
    if (screen_ == ScreenId::Apps && searchActive_ && modal_ == ModalType::None) {
        if (!searchQuery_.empty()) {
            searchQuery_.pop_back();
            ApplyAppFilter();
            Notify();
            return;
        }
    }
    OnBack();
}

void MainViewModel::ToggleLanguage() {
    I18n::ToggleLanguage();
    if (modal_ == ModalType::AppActions) {
        BuildAppActions(selectedApp_);
    }
    Notify();
}

} // namespace zeromanager
