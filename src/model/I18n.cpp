#include "model/I18n.h"

namespace zeromanager {
namespace {

Language g_currentLang = Language::EN;

} // namespace

Language I18n::GetLanguage() {
    return g_currentLang;
}

void I18n::SetLanguage(Language lang) {
    g_currentLang = lang;
}

void I18n::ToggleLanguage() {
    g_currentLang = (g_currentLang == Language::EN) ? Language::ZH : Language::EN;
}

const char* I18n::Tr(StrKey key) {
    return Tr(key, g_currentLang);
}

const char* I18n::Tr(StrKey key, Language lang) {
    const bool zh = (lang == Language::ZH);
    switch (key) {
        case StrKey::AppTitle: return zh ? "Zero 管家" : "Zero Manager";

        case StrKey::MenuHealth: return zh ? "一键体检" : "Health";
        case StrKey::MenuHealthDesc: return zh ? "综合打分与问题排查" : "Score & system check";
        case StrKey::MenuTasks: return zh ? "进程与内存" : "Tasks & RAM";
        case StrKey::MenuTasksDesc: return zh ? "任务管理器与内存急救" : "Top procs & RAM rescue";
        case StrKey::MenuApps: return zh ? "应用与启动" : "Apps";
        case StrKey::MenuAppsDesc: return zh ? "快速启动、收藏与隐藏" : "Launch, pin & hide icons";
        case StrKey::MenuFix: return zh ? "一键修复" : "Fix";
        case StrKey::MenuFixDesc: return zh ? "修复 dpkg 与刷新桌面" : "Repair dpkg & reload";
        case StrKey::MenuNetwork: return zh ? "网络诊断" : "Network";
        case StrKey::MenuNetworkDesc: return zh ? "Wi-Fi/IP/DNS/SSH 检测" : "Wi-Fi, DNS & SSH check";
        case StrKey::MenuStorage: return zh ? "空间与测速" : "Storage";
        case StrKey::MenuStorageDesc: return zh ? "缓存清理与 TF 卡测速" : "Cache, disk & TF speed";
        case StrKey::MenuDiskAnalyzer: return zh ? "大文件分析" : "Disk Analyzer";
        case StrKey::MenuDiskAnalyzerDesc: return zh ? "按大小浏览空间占用" : "Top files & folders";
        case StrKey::MenuHardware: return zh ? "硬件与按键" : "Hardware";
        case StrKey::MenuHardwareDesc: return zh ? "46 键测试与屏幕检测" : "Key test & screen check";
        case StrKey::MenuStartup: return zh ? "开机加速" : "Startup";
        case StrKey::MenuStartupDesc: return zh ? "管理自启后台服务" : "Manage boot services";
        case StrKey::MenuBackup: return zh ? "软件备份" : "Backup";
        case StrKey::MenuBackupDesc: return zh ? "导出/查看应用清单" : "Export / view app list";
        case StrKey::MenuStatus: return zh ? "状态与电源" : "Status & Power";
        case StrKey::MenuStatusDesc: return zh ? "温度/重启桌面/开关机" : "Temp, reload & power";
        case StrKey::MenuLanguage: return zh ? "语言: 中文" : "Lang: EN";

        case StrKey::HintOpen: return zh ? "[Enter] 打开" : "[Enter] Open";
        case StrKey::HintBack: return zh ? "[Esc] 返回" : "[Esc] Back";
        case StrKey::HintExit: return zh ? "[Esc] 退出" : "[Esc] Exit";
        case StrKey::HintActions: return zh ? "[Enter] 操作" : "[Enter] Actions";
        case StrKey::HintSearch: return zh ? "[Tab] 搜索" : "[Tab] Search";
        case StrKey::HintConfirm: return zh ? "[Enter] 确认" : "[Enter] OK";
        case StrKey::HintCancel: return zh ? "[Esc] 取消" : "[Esc] Cancel";
        case StrKey::HintShowLog: return zh ? "[Tab] 日志" : "[Tab] Log";
        case StrKey::HintRefresh: return zh ? "[Enter] 刷新" : "[Enter] Refresh";

        case StrKey::ActionInfo: return zh ? "详情" : "Info";
        case StrKey::ActionHide: return zh ? "隐藏图标" : "Hide";
        case StrKey::ActionUnhide: return zh ? "恢复显示" : "Unhide";
        case StrKey::ActionUninstall: return zh ? "卸载" : "Uninstall";
        case StrKey::ActionPurge: return zh ? "彻底清除" : "Purge";

        case StrKey::FixRepairDpkg: return zh ? "修复安装状态" : "Repair dpkg";
        case StrKey::FixBrokenPkgs: return zh ? "损坏软件包" : "Broken Pkgs";
        case StrKey::FixOrphanIcons: return zh ? "孤儿图标" : "Orphan Icons";
        case StrKey::FixReloadHome: return zh ? "刷新桌面" : "Reload Home";

        case StrKey::StorageAptCache: return zh ? "APT 缓存" : "APT Cache";
        case StrKey::StorageUnusedDeps: return zh ? "无用依赖" : "Unused Deps";
        case StrKey::StorageTempLogs: return zh ? "临时与旧日志" : "Temp / Logs";

        case StrKey::ErrBusyTitle: return zh ? "包管理器忙碌" : "Package Manager Busy";
        case StrKey::ErrBusyMsg: return zh ? "另一个安装或更新任务正在运行。" : "Another install or update is currently running.";
        case StrKey::ErrBusyHint: return zh ? "请稍候再试。" : "Wait a moment and try again.";

        case StrKey::ErrInterruptedTitle: return zh ? "安装被中断" : "Install Interrupted";
        case StrKey::ErrInterruptedMsg: return zh ? "上次安装中途停止，需要修复。" : "A previous install stopped halfway.";
        case StrKey::ErrInterruptedHint: return zh ? "请前往「一键修复」执行修复。" : "Run Fix -> Repair dpkg.";

        case StrKey::ErrDepsTitle: return zh ? "依赖冲突" : "Dependency Conflict";
        case StrKey::ErrDepsMsg: return zh ? "缺少依赖或软件包存在冲突。" : "Missing or conflicting dependencies.";
        case StrKey::ErrDepsHint: return zh ? "请前往「一键修复」自动修复。" : "Run Fix -> Repair dpkg to auto-fix.";

        case StrKey::ErrSpaceTitle: return zh ? "存储空间已满" : "Storage Full";
        case StrKey::ErrSpaceMsg: return zh ? "剩余空间不足，无法完成操作。" : "Not enough free space to complete this action.";
        case StrKey::ErrSpaceHint: return zh ? "请前往「空间清理」释放空间。" : "Open Storage to clean cache & unused pkgs.";

        case StrKey::ErrPermTitle: return zh ? "权限不足" : "Permission Denied";
        case StrKey::ErrPermMsg: return zh ? "此操作需要管理员 (sudo) 权限。" : "Admin (sudo) permission is required.";
        case StrKey::ErrPermHint: return zh ? "请检查 sudo 权限配置。" : "Check sudoers policy for Zero Manager.";

        case StrKey::ErrNetTitle: return zh ? "网络错误" : "Network Error";
        case StrKey::ErrNetMsg: return zh ? "无法连接到软件源。" : "Unable to reach the package repository.";
        case StrKey::ErrNetHint: return zh ? "请检查 Wi-Fi 连接后重试。" : "Check your Wi-Fi connection and retry.";

        case StrKey::ErrBrokenTitle: return zh ? "软件包已损坏" : "Broken Package";
        case StrKey::ErrBrokenMsg: return zh ? "该软件包处于异常损坏状态。" : "This package is in an inconsistent state.";
        case StrKey::ErrBrokenHint: return zh ? "请到「一键修复 → 损坏软件包」强制移除。" : "Use Fix -> Broken Pkgs to force-remove it.";

        case StrKey::ErrProtectedTitle: return zh ? "受保护系统包" : "Protected Package";
        case StrKey::ErrProtectedMsg: return zh ? "系统运行依赖此包，已禁止卸载。" : "This package is required by the system.";
        case StrKey::ErrProtectedHint: return zh ? "为防止变砖已拦截操作。" : "Uninstall is blocked for safety.";

        case StrKey::ErrUnknownTitle: return zh ? "操作失败" : "Operation Failed";
        case StrKey::ErrUnknownMsg: return zh ? "发生未知错误。" : "An unexpected error occurred.";
        case StrKey::ErrUnknownHint: return zh ? "按 [Tab] 查看完整日志。" : "Press [Tab] to view the full log.";
    }
    return "";
}

} // namespace zeromanager
