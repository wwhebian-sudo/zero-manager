#pragma once

#include "model/AppManagerModel.h"
#include "model/BackupModel.h"
#include "model/HealthCheckModel.h"
#include "model/I18n.h"
#include "model/NetworkRescueModel.h"
#include "model/StartupServiceModel.h"
#include "model/SystemInfoModel.h"
#include "model/SystemToolsModel.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace zeromanager {

enum class ScreenId {
    Home,
    Health,
    Tasks,
    Apps,
    Fix,
    Network,
    Storage,
    DiskAnalyzer,
    Hardware,
    Startup,
    Backup,
    Status
};

enum class ModalType {
    None,
    AppActions,
    AppInfo,
    Confirm,
    Progress,
    Result
};

enum class ConfirmAction {
    None,
    KillProcess,
    DropCaches,
    RepairDpkg,
    CleanAptCache,
    RunDiskBenchmark,
    RestartLauncher,
    ToggleStartupService,
    ReconnectWifi,
    SyncTime,
    SafeReboot,
    SafeShutdown
};

struct AppActionItem {
    enum class Kind { Launch, Info, ToggleFavorite, ToggleHide };
    Kind kind;
    std::string label;
    bool enabled = true;
};

struct TaskState {
    bool running = false;
    bool finished = false;
    bool success = false;
    int progressPercent = 0;
    std::string title;
    std::string statusLine;
    std::string errorHint;
    bool showLog = false;
    std::vector<std::string> logLines;
};

class MainViewModel {
public:
    explicit MainViewModel(
        AppManagerModel& appModel,
        const ShellRunner* shellRunner = nullptr
    );

    // State getters
    ScreenId GetScreen() const { return screen_; }
    ModalType GetModal() const { return modal_; }
    int GetCursor() const { return cursor_; }
    int GetModalCursor() const { return modalCursor_; }
    Language GetLanguage() const { return I18n::GetLanguage(); }
    const std::string& GetSearchQuery() const { return searchQuery_; }
    bool IsSearchActive() const { return searchActive_; }

    const std::vector<ManagedApp>& GetFilteredApps() const { return filteredApps_; }
    const ManagedApp& GetSelectedApp() const { return selectedApp_; }
    bool IsFavorite(const std::string& key) const { return favorites_.count(key) > 0; }
    const std::vector<ProcessEntry>& GetProcesses() const { return processes_; }
    const std::vector<DiskUsageEntry>& GetDiskEntries() const { return diskEntries_; }
    const DiskBenchmarkResult& GetLastBenchmark() const { return lastBenchmark_; }
    const std::string& GetKernelVersion() const { return kernelVersion_; }
    const std::vector<PackageInfo>& GetBrokenPackages() const { return brokenPackages_; }
    const std::vector<PackageInfo>& GetLeftoverConfigs() const { return leftoverConfigs_; }
    const std::vector<ManagedApp>& GetOrphanIcons() const { return orphanIcons_; }
    const std::vector<AppActionItem>& GetAppActions() const { return appActions_; }
    const SystemStatus& GetSystemStatus() const { return systemStatus_; }
    const HealthReport& GetHealthReport() const { return healthReport_; }
    const NetworkDiagnosticReport& GetNetworkReport() const { return networkReport_; }
    const std::vector<StartupService>& GetStartupServices() const { return startupServices_; }
    const std::vector<std::string>& GetBackupPackages() const { return backupPackages_; }
    std::string GetBackupNotice() const { return backupNotice_; }
    uint64_t GetAptCacheBytes() const { return aptCacheBytes_; }
    TaskState GetTaskSnapshot() const;

    std::string GetConfirmTitle() const { return confirmTitle_; }
    std::string GetConfirmMessage() const { return confirmMessage_; }

    // Data refresh
    void RefreshHealth();
    void RefreshTasks();
    void RefreshApps();
    void RefreshFixData();
    void RefreshNetwork();
    void RefreshStorageData();
    void RefreshDiskAnalyzer();
    void RefreshHardware();
    void RefreshStartupServices();
    void RefreshBackup();
    void RefreshStatus();

    // Navigation & keyboard input
    void MoveSelection(int delta);
    void OnEnter();
    void OnTab();
    bool OnBack(); // Returns false if app should exit to APPLaunch
    void OnCharInput(char ch);
    void OnBackspace();
    void ToggleLanguage();

    // Test/UI helpers
    void SetSearchQuery(const std::string& query);
    void OpenScreen(ScreenId screen);

    // Optional UI notify hook
    void SetOnChange(std::function<void()> cb) { onChange_ = std::move(cb); }

private:
    void Notify();
    void ApplyAppFilter();
    void BuildAppActions(const ManagedApp& app);
    int GetCurrentListSize() const;
    void StartConfirm(ConfirmAction action, const std::string& title, const std::string& message);
    void ExecuteConfirmedAction();
    void RunTaskSyncOrAsync(const std::string& title, std::function<ActionResult(OutputLineCallback)> fn);
    std::string AppFavoriteKey(const ManagedApp& app) const;

    AppManagerModel& appModel_;
    ShellRunner fallbackRunner_;
    const ShellRunner& shellRunner_;
    NetworkRescueModel networkModel_;
    StartupServiceModel startupModel_;
    SystemToolsModel toolsModel_;

    ScreenId screen_ = ScreenId::Home;
    ModalType modal_ = ModalType::None;
    int cursor_ = 0;
    int modalCursor_ = 0;

    bool searchActive_ = false;
    std::string searchQuery_;

    std::vector<ManagedApp> allApps_;
    std::vector<ManagedApp> filteredApps_;
    std::set<std::string> favorites_;
    std::vector<ProcessEntry> processes_;
    std::vector<DiskUsageEntry> diskEntries_;
    DiskBenchmarkResult lastBenchmark_;
    std::string kernelVersion_;

    std::vector<PackageInfo> brokenPackages_;
    std::vector<PackageInfo> leftoverConfigs_;
    std::vector<ManagedApp> orphanIcons_;
    std::vector<AppActionItem> appActions_;
    ManagedApp selectedApp_;

    SystemStatus systemStatus_;
    HealthReport healthReport_;
    NetworkDiagnosticReport networkReport_;
    std::vector<StartupService> startupServices_;
    std::vector<std::string> backupPackages_;
    std::string backupNotice_;
    uint64_t aptCacheBytes_ = 0;

    ConfirmAction pendingAction_ = ConfirmAction::None;
    std::string confirmTitle_;
    std::string confirmMessage_;
    std::string pendingTargetPkg_;
    std::string pendingTargetDesktop_;
    int pendingTargetPid_ = 0;
    bool pendingServiceEnable_ = false;
    bool pendingServiceUserUnit_ = false;

    mutable std::mutex taskMutex_;
    TaskState task_;

    std::function<void()> onChange_;
};

} // namespace zeromanager
