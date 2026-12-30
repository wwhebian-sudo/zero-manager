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

constexpr int kHomeMenuCount = 9;    // Health, Apps, Fix, Network, Storage, Startup, Backup, Status, Lang
constexpr int kFixMenuCount = 5;     // Repair dpkg, Broken Pkgs, Orphan Icons, Leftover Cfg, Reload Home
constexpr int kStorageMenuCount = 3; // APT Cache, Unused Deps, Temp/Logs
constexpr int kBackupMenuCount = 2;  // Export backup, Reload backup preview

std::string DefaultBackupPath() {
    const char* home = std::getenv("HOME");
    if (home && home[0] != '\0') {
        return std::string(home) + "/.config/zero-manager/apps-backup.txt";
    }
    return "apps-backup.txt";
}

} // namespace

MainViewModel::MainViewModel(AppManagerModel& appModel, const ShellRunner* shellRunner)
    : appModel_(appModel),
      shellRunner_(shellRunner ? *shellRunner : fallbackRunner_),
      networkModel_(shellRunner_),
      startupModel_(shellRunner_) {}

void MainViewModel::Notify() {
    if (onChange_) {
        onChange_();
    }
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
    if (cursor_ >= static_cast<int>(filteredApps_.size())) {
        cursor_ = filteredApps_.empty() ? 0 : static_cast<int>(filteredApps_.size()) - 1;
    }
}

void MainViewModel::BuildAppActions(const ManagedApp& app) {
    appActions_.clear();
    appActions_.push_back({AppActionItem::Kind::Info, I18n::Tr(StrKey::ActionInfo), true});
    if (app.canHide()) {
        appActions_.push_back({
            AppActionItem::Kind::ToggleHide,
            I18n::Tr(app.hidden ? StrKey::ActionUnhide : StrKey::ActionHide),
            true
        });
    }
    if (app.canUninstall()) {
        appActions_.push_back({AppActionItem::Kind::Uninstall, I18n::Tr(StrKey::ActionUninstall), true});
        appActions_.push_back({AppActionItem::Kind::Purge, I18n::Tr(StrKey::ActionPurge), true});
    } else if (!app.protectedPkg && !app.desktopPath.empty()) {
        appActions_.push_back({
            AppActionItem::Kind::RemoveShortcut,
            I18n::GetLanguage() == Language::ZH ? "移除图标 (保留文件)" : "Remove Shortcut",
            true
        });
        const std::string localDir = AppManagerModel::ExtractSafeLocalAppDir(app.execBinary);
        if (!localDir.empty()) {
            appActions_.push_back({
                AppActionItem::Kind::DeleteLocalApp,
                I18n::GetLanguage() == Language::ZH ? "彻底删除文件夹" : "Delete App Folder",
                true
            });
        }
    }
}

int MainViewModel::GetCurrentListSize() const {
    switch (screen_) {
        case ScreenId::Home: return kHomeMenuCount;
        case ScreenId::Health: return static_cast<int>(healthReport_.issues.size());
        case ScreenId::Apps: return static_cast<int>(filteredApps_.size());
        case ScreenId::Fix: return kFixMenuCount;
        case ScreenId::Network: return static_cast<int>(networkReport_.steps.size());
        case ScreenId::Storage: return kStorageMenuCount;
        case ScreenId::Startup: return static_cast<int>(startupServices_.size());
        case ScreenId::Backup: return kBackupMenuCount;
        case ScreenId::Status: return 3; // Sync Time, Safe Reboot, Safe Shutdown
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
    const std::string desktop = pendingTargetDesktop_;
    pendingAction_ = ConfirmAction::None;

    switch (action) {
        case ConfirmAction::UninstallApp:
            lastRemovedPkg_ = pkg;
            lastActionWasAppRemoval_ = true;
            RunTaskSyncOrAsync(I18n::Tr(StrKey::ActionUninstall), [this, pkg](OutputLineCallback cb) {
                return appModel_.UninstallPackage(pkg, std::move(cb));
            });
            break;
        case ConfirmAction::PurgeApp:
            lastRemovedPkg_ = pkg;
            lastActionWasAppRemoval_ = true;
            RunTaskSyncOrAsync(I18n::Tr(StrKey::ActionPurge), [this, pkg, desktop](OutputLineCallback cb) {
                return appModel_.PurgePackage(pkg, desktop, std::move(cb));
            });
            break;
        case ConfirmAction::ForcePurgeBroken:
            lastRemovedPkg_ = pkg;
            lastActionWasAppRemoval_ = true;
            RunTaskSyncOrAsync(I18n::Tr(StrKey::FixBrokenPkgs), [this, pkg, desktop](OutputLineCallback cb) {
                return appModel_.ForcePurgeBrokenPackage(pkg, desktop, std::move(cb));
            });
            break;
        case ConfirmAction::RemoveOrphanIcon:
            appModel_.RemoveOrphanIcon(desktop);
            modal_ = ModalType::None;
            RefreshFixData();
            Notify();
            break;
        case ConfirmAction::DeleteLocalApp:
            appModel_.DeleteLocalApp(pkg, desktop);
            modal_ = ModalType::None;
            RefreshApps();
            Notify();
            break;
        case ConfirmAction::PurgeLeftoverConfigs: {
            std::vector<std::string> names;
            for (const auto& p : leftoverConfigs_) names.push_back(p.name);
            RunTaskSyncOrAsync(I18n::Tr(StrKey::MenuFix), [this, names](OutputLineCallback cb) {
                return appModel_.PurgeLeftoverConfigs(names, std::move(cb));
            });
            break;
        }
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
        case ConfirmAction::AutoremoveUnused:
            RunTaskSyncOrAsync(I18n::Tr(StrKey::StorageUnusedDeps), [this](OutputLineCallback cb) {
                return appModel_.AutoremoveUnused(std::move(cb));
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
            std::string lower = ToLower(line);
            if (lower.find("reading package lists") != std::string::npos) {
                task_.progressPercent = std::max(task_.progressPercent, 20);
            } else if (lower.find("building dependency tree") != std::string::npos) {
                task_.progressPercent = std::max(task_.progressPercent, 32);
            } else if (lower.find("reading state information") != std::string::npos) {
                task_.progressPercent = std::max(task_.progressPercent, 40);
            } else if (lower.find("will be removed") != std::string::npos) {
                task_.progressPercent = std::max(task_.progressPercent, 48);
            } else if (lower.find("removing ") != std::string::npos) {
                task_.progressPercent = std::max(task_.progressPercent, 58);
            } else if (lower.find("purging configuration") != std::string::npos) {
                task_.progressPercent = std::max(task_.progressPercent, 74);
            } else if (lower.find("processing triggers") != std::string::npos) {
                task_.progressPercent = std::max(task_.progressPercent, 88);
            } else if (lower.find("0 to remove") != std::string::npos) {
                task_.progressPercent = std::max(task_.progressPercent, 95);
            } else if (task_.progressPercent < 92) {
                task_.progressPercent += 2;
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
                task_.statusLine = "Done";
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
    if (modal_ == ModalType::Result) {
        const bool ok = GetTaskSnapshot().success;
        modal_ = ModalType::None;
        if (ok && lastActionWasAppRemoval_ && !lastRemovedPkg_.empty()) {
            // Instant in-memory removal (<0.1ms) instead of blocking 3s on full dpkg rescan!
            allApps_.erase(
                std::remove_if(allApps_.begin(), allApps_.end(), [&](const ManagedApp& a) {
                    return a.packageName == lastRemovedPkg_;
                }),
                allApps_.end()
            );
            ApplyAppFilter();
        } else if (screen_ == ScreenId::Storage) {
            RefreshStorageData();
        } else if (screen_ == ScreenId::Fix && ok) {
            RefreshFixData();
        }
        lastActionWasAppRemoval_ = false;
        lastRemovedPkg_.clear();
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
        pendingTargetPkg_ = selectedApp_.packageName;
        pendingTargetDesktop_ = selectedApp_.desktopPath;

        if (act == AppActionItem::Kind::ToggleHide) {
            appModel_.SetAppHidden(selectedApp_.desktopPath, !selectedApp_.hidden);
            modal_ = ModalType::None;
            RefreshApps();
            Notify();
        } else if (act == AppActionItem::Kind::Uninstall) {
            StartConfirm(ConfirmAction::UninstallApp, I18n::Tr(StrKey::ActionUninstall), selectedApp_.name);
        } else if (act == AppActionItem::Kind::Purge) {
            StartConfirm(ConfirmAction::PurgeApp, I18n::Tr(StrKey::ActionPurge), selectedApp_.name);
        } else if (act == AppActionItem::Kind::RemoveShortcut) {
            StartConfirm(
                ConfirmAction::RemoveOrphanIcon,
                I18n::GetLanguage() == Language::ZH ? "移除桌面图标?" : "Remove shortcut?",
                selectedApp_.name
            );
        } else if (act == AppActionItem::Kind::DeleteLocalApp) {
            const std::string localDir = AppManagerModel::ExtractSafeLocalAppDir(selectedApp_.execBinary);
            if (!localDir.empty()) {
                pendingTargetPkg_ = localDir;
                pendingTargetDesktop_ = selectedApp_.desktopPath;
                StartConfirm(
                    ConfirmAction::DeleteLocalApp,
                    I18n::GetLanguage() == Language::ZH ? "彻底删除文件夹与图标?" : "Delete folder & icon?",
                    localDir
                );
            } else {
                modal_ = ModalType::None;
                Notify();
            }
        } else {
            modal_ = ModalType::None;
            Notify();
        }
        return;
    }

    // Screen-level Enter
    if (screen_ == ScreenId::Home) {
        switch (cursor_) {
            case 0: OpenScreen(ScreenId::Health); break;
            case 1: OpenScreen(ScreenId::Apps); break;
            case 2: OpenScreen(ScreenId::Fix); break;
            case 3: OpenScreen(ScreenId::Network); break;
            case 4: OpenScreen(ScreenId::Storage); break;
            case 5: OpenScreen(ScreenId::Startup); break;
            case 6: OpenScreen(ScreenId::Backup); break;
            case 7: OpenScreen(ScreenId::Status); break;
            case 8: ToggleLanguage(); break;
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
                OpenScreen(ScreenId::Startup);
            }
        } else {
            RefreshHealth();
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
        } else if (cursor_ == 1 && !brokenPackages_.empty()) {
            pendingTargetPkg_ = brokenPackages_.front().name;
            pendingTargetDesktop_.clear();
            StartConfirm(ConfirmAction::ForcePurgeBroken, I18n::Tr(StrKey::FixBrokenPkgs), pendingTargetPkg_);
        } else if (cursor_ == 2 && !orphanIcons_.empty()) {
            pendingTargetDesktop_ = orphanIcons_.front().desktopPath;
            StartConfirm(ConfirmAction::RemoveOrphanIcon, I18n::Tr(StrKey::FixOrphanIcons), orphanIcons_.front().name);
        } else if (cursor_ == 3 && !leftoverConfigs_.empty()) {
            StartConfirm(
                ConfirmAction::PurgeLeftoverConfigs,
                I18n::GetLanguage() == Language::ZH ? "清理残留配置" : "Purge Leftover Cfg",
                std::to_string(leftoverConfigs_.size()) + (I18n::GetLanguage() == Language::ZH ? " 个包" : " pkg(s)")
            );
        } else if (cursor_ == 4) {
            StartConfirm(ConfirmAction::RestartLauncher, I18n::Tr(StrKey::FixReloadHome), "APPLaunch");
        }
    } else if (screen_ == ScreenId::Network) {
        if (!networkReport_.allPassed) {
            StartConfirm(
                ConfirmAction::ReconnectWifi,
                I18n::Tr(StrKey::MenuNetwork),
                I18n::GetLanguage() == Language::ZH ? "重新扫描 Wi-Fi?" : "Rescan Wi-Fi?"
            );
        } else {
            RefreshNetwork();
            Notify();
        }
    } else if (screen_ == ScreenId::Storage) {
        if (cursor_ == 0) {
            StartConfirm(ConfirmAction::CleanAptCache, I18n::Tr(StrKey::StorageAptCache), "apt-get clean");
        } else if (cursor_ == 1) {
            StartConfirm(ConfirmAction::AutoremoveUnused, I18n::Tr(StrKey::StorageUnusedDeps), "apt-get autoremove");
        }
    } else if (screen_ == ScreenId::Startup) {
        if (cursor_ >= 0 && cursor_ < static_cast<int>(startupServices_.size())) {
            const auto& svc = startupServices_[static_cast<size_t>(cursor_)];
            if (!svc.essential) {
                pendingTargetPkg_ = svc.unitName;
                pendingServiceEnable_ = false;
                pendingServiceUserUnit_ = svc.userUnit;
                StartConfirm(
                    ConfirmAction::ToggleStartupService,
                    I18n::GetLanguage() == Language::ZH ? "关闭开机自启?" : "Disable service?",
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
                ? ((I18n::GetLanguage() == Language::ZH ? "已备份 " : "Saved ") + std::to_string(backupPackages_.size()) + (I18n::GetLanguage() == Language::ZH ? " 个应用" : " apps"))
                : (I18n::GetLanguage() == Language::ZH ? "备份失败" : "Save failed");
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
                I18n::GetLanguage() == Language::ZH ? "网络校时" : "Sync Time",
                "systemd-timesyncd"
            );
        } else if (cursor_ == 1) {
            StartConfirm(
                ConfirmAction::SafeReboot,
                I18n::GetLanguage() == Language::ZH ? "安全重启?" : "Safe Reboot?",
                "Cardputer Zero"
            );
        } else if (cursor_ == 2) {
            StartConfirm(
                ConfirmAction::SafeShutdown,
                I18n::GetLanguage() == Language::ZH ? "安全关机?" : "Safe Shutdown?",
                "Cardputer Zero"
            );
        } else {
            RefreshStatus();
            Notify();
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
        return true; // Do not abort running dpkg task accidentally
    }
    if (modal_ == ModalType::Result) {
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
