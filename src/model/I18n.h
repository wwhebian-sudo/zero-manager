#pragma once

#include <string>

namespace zeromanager {

enum class Language {
    EN,
    ZH
};

enum class StrKey {
    AppTitle,
    // Home menu
    MenuHealth,
    MenuHealthDesc,
    MenuTasks,
    MenuTasksDesc,
    MenuApps,
    MenuAppsDesc,
    MenuFix,
    MenuFixDesc,
    MenuNetwork,
    MenuNetworkDesc,
    MenuStorage,
    MenuStorageDesc,
    MenuDiskAnalyzer,
    MenuDiskAnalyzerDesc,
    MenuHardware,
    MenuHardwareDesc,
    MenuStartup,
    MenuStartupDesc,
    MenuBackup,
    MenuBackupDesc,
    MenuStatus,
    MenuStatusDesc,
    MenuLanguage,
    // Hint bar
    HintOpen,
    HintBack,
    HintExit,
    HintActions,
    HintSearch,
    HintConfirm,
    HintCancel,
    HintShowLog,
    HintRefresh,
    // App actions
    ActionInfo,
    ActionHide,
    ActionUnhide,
    ActionUninstall,
    ActionPurge,
    // Fix & Storage
    FixRepairDpkg,
    FixBrokenPkgs,
    FixOrphanIcons,
    FixReloadHome,
    StorageAptCache,
    StorageUnusedDeps,
    StorageTempLogs,
    // Errors
    ErrBusyTitle,
    ErrBusyMsg,
    ErrBusyHint,
    ErrInterruptedTitle,
    ErrInterruptedMsg,
    ErrInterruptedHint,
    ErrDepsTitle,
    ErrDepsMsg,
    ErrDepsHint,
    ErrSpaceTitle,
    ErrSpaceMsg,
    ErrSpaceHint,
    ErrPermTitle,
    ErrPermMsg,
    ErrPermHint,
    ErrNetTitle,
    ErrNetMsg,
    ErrNetHint,
    ErrBrokenTitle,
    ErrBrokenMsg,
    ErrBrokenHint,
    ErrProtectedTitle,
    ErrProtectedMsg,
    ErrProtectedHint,
    ErrUnknownTitle,
    ErrUnknownMsg,
    ErrUnknownHint
};

class I18n {
public:
    static Language GetLanguage();
    static void SetLanguage(Language lang);
    static void ToggleLanguage();
    static const char* Tr(StrKey key);
    static const char* Tr(StrKey key, Language lang);
};

} // namespace zeromanager
