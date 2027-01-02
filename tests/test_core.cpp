#include "model/AppManagerModel.h"
#include "model/DesktopParser.h"
#include "model/ErrorTranslator.h"
#include "model/I18n.h"
#include "model/BackupModel.h"
#include "model/HealthCheckModel.h"
#include "model/NetworkRescueModel.h"
#include "model/StartupServiceModel.h"
#include "model/SystemInfoModel.h"
#include "model/SystemToolsModel.h"
#include "viewmodel/MainViewModel.h"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

using namespace zeromanager;

class FakeShellRunner : public ShellRunner {
public:
    mutable std::vector<std::vector<std::string>> recordedCalls;
    CommandResult nextResult{0, ""};

    CommandResult Run(
        const std::vector<std::string>& args,
        OutputLineCallback onLine = nullptr
    ) const override {
        recordedCalls.push_back(args);
        if (onLine && !nextResult.output.empty()) {
            onLine(nextResult.output);
        }
        return nextResult;
    }
};

void TestErrorTranslator() {
    auto lockErr = ErrorTranslator::Translate("E: Could not get lock /var/lib/dpkg/lock-frontend.");
    assert(lockErr.matched);
    assert(lockErr.action == ErrorAction::RetryLater);

    auto interErr = ErrorTranslator::Translate("E: dpkg was interrupted, you must manually run 'sudo dpkg --configure -a'");
    assert(interErr.matched);
    assert(interErr.action == ErrorAction::RepairDpkg);

    auto spaceErr = ErrorTranslator::Translate("dpkg: error: No space left on device");
    assert(spaceErr.matched);
    assert(spaceErr.action == ErrorAction::OpenStorage);

    auto sudoTtyErr = ErrorTranslator::Translate("sudo: a terminal is required to read the password\nsudo: a password is required");
    assert(sudoTtyErr.matched);
    assert(sudoTtyErr.action == ErrorAction::CheckPermissions);

    auto unknownErr = ErrorTranslator::Translate("something totally weird happened");
    assert(!unknownErr.matched);
}

void TestDesktopParser() {
    const std::string sample = R"(
[Desktop Entry]
Name=WiFi Tool
Comment=Manage WiFi networks
Exec=sudo /usr/bin/cz-wifi --gui
Icon=/usr/share/icons/wifi.png
NoDisplay=true
)";
    auto entry = DesktopParser::ParseString(sample, "/usr/share/APPLaunch/applications/wifi.desktop");
    assert(entry.valid);
    assert(entry.name == "WiFi Tool");
    assert(entry.execBinary == "/usr/bin/cz-wifi");
    assert(entry.noDisplay == true);

    assert(DesktopParser::ExtractExecutable("env FOO=bar /usr/local/bin/demo --arg") == "/usr/local/bin/demo");
    assert(DesktopParser::ExtractExecutable("/usr/bin/sudo -n -- /usr/share/APPLaunch/bin/M5CardputerZero-Cap-LoRa-1262-GPS")
           == "/usr/share/APPLaunch/bin/M5CardputerZero-Cap-LoRa-1262-GPS");
}

void TestDpkgParsersAndProtection() {
    const std::string dpkgOut =
        "cz-wifi\t1.2.0\t1536\tinstall ok installed\tno\n"
        "broken-app\t0.1.0\t200\tinstall reinstreq half-installed\tno\n"
        "systemd\t252\t9999\tinstall ok installed\tyes\n"
        "linux-image-rpi-v8\t6.18\t50000\thold ok installed\tno\n"
        "rpi-connect-lite\t1.0\t0\tdeinstall ok config-files\tno\n";

    auto pkgs = AppManagerModel::ParseDpkgQueryOutput(dpkgOut);
    assert(pkgs.size() == 5);
    assert(!pkgs[0].isBroken());
    assert(pkgs[1].isBroken());
    assert(pkgs[2].essential);
    assert(!pkgs[3].isBroken()); // hold ok installed is healthy
    assert(!pkgs[4].isBroken()); // leftover config-files is not broken
    assert(pkgs[4].isLeftoverConfig());

    assert(!AppManagerModel::IsSafeUserFileToDelete("/usr/bin/bash"));
    assert(!AppManagerModel::IsSafeUserFileToDelete("/etc/passwd"));
    assert(!AppManagerModel::IsSafeUserFileToDelete("/home/hebian/../etc/shadow"));
    assert(AppManagerModel::IsSafeUserFileToDelete("/home/hebian/Downloads/demo.deb"));

    // Local app folder safety checks
    assert(AppManagerModel::ExtractSafeLocalAppDir("/home/hebian/ZeroDeck/run.sh") == "/home/hebian/ZeroDeck");
    assert(AppManagerModel::ExtractSafeLocalAppDir("/home/hebian/run.sh").empty());
    assert(AppManagerModel::ExtractSafeLocalAppDir("/home/hebian/Downloads/app.sh").empty());
    assert(AppManagerModel::ExtractSafeLocalAppDir("/home/hebian/.local/bin/app").empty());
    assert(AppManagerModel::ExtractSafeLocalAppDir("/usr/bin/zero-manager").empty());

    assert(AppManagerModel::ParseDpkgOwnerOutput("cz-wifi: /usr/bin/cz-wifi\n") == "cz-wifi");
    assert(AppManagerModel::ParseDpkgOwnerOutput("dpkg-query: no path found matching pattern /tmp/x") == "");
    assert(AppManagerModel::FormatSizeKB(1536) == "1.5 MB");

    FakeShellRunner runner;
    AppManagerModel model(runner);

    assert(model.IsProtectedPackage("zero-manager"));
    assert(model.IsProtectedPackage("applaunch"));
    assert(model.IsProtectedPackage("custom-pkg", true));
    assert(!model.IsProtectedPackage("cz-wifi"));

    // Protected package uninstall must be blocked without invoking shell.
    auto blocked = model.UninstallPackage("zero-manager");
    assert(!blocked.success);
    assert(runner.recordedCalls.empty());

    // Normal uninstall passes safe argv array.
    auto ok = model.UninstallPackage("cz-wifi");
    assert(ok.success);
    assert(runner.recordedCalls.size() == 1);
    assert(runner.recordedCalls[0].back() == "cz-wifi");
}

void TestSystemInfoParsing() {
    const std::string meminfo =
        "MemTotal:         524288 kB\n"
        "MemFree:          102400 kB\n"
        "MemAvailable:     307200 kB\n";

    uint64_t usedMB = 0;
    uint64_t totalMB = 0;
    assert(SystemInfoModel::ParseMemInfo(meminfo, usedMB, totalMB));
    assert(totalMB == 512);
    assert(usedMB == 212);

    SystemStatus st;
    st.uptimeSeconds = 3661;
    assert(st.FormatUptime() == "01:01:01");
}

void TestI18nSwitching() {
    I18n::SetLanguage(Language::EN);
    assert(std::string(I18n::Tr(StrKey::AppTitle)) == "Zero Manager");

    I18n::ToggleLanguage();
    assert(I18n::GetLanguage() == Language::ZH);
    assert(std::string(I18n::Tr(StrKey::AppTitle)) == "Zero 管家");

    I18n::SetLanguage(Language::EN);
}

void TestViewModelNavigationAndLang() {
    FakeShellRunner runner;
    AppManagerModel model(runner);
    MainViewModel vm(model);

    assert(vm.GetScreen() == ScreenId::Home);
    assert(vm.GetLanguage() == Language::EN);

    // Test Tab toggles language immediately on Home screen
    vm.OnTab();
    assert(vm.GetLanguage() == Language::ZH);
    vm.OnTab();
    assert(vm.GetLanguage() == Language::EN);

    // Move to item 11 (Language toggle) and press Enter
    vm.MoveSelection(11);
    assert(vm.GetCursor() == 11);
    vm.OnEnter();
    assert(vm.GetLanguage() == Language::ZH);

    // Open Fix screen and go back
    vm.MoveSelection(1); // wraps to 0 (Health)
    assert(vm.GetCursor() == 0);
    vm.OpenScreen(ScreenId::Fix);
    assert(vm.GetScreen() == ScreenId::Fix);
    assert(vm.OnBack() == true);
    assert(vm.GetScreen() == ScreenId::Home);
    assert(vm.OnBack() == false); // Exit to APPLaunch

    // Restore default language for subsequent tests
    I18n::SetLanguage(Language::EN);
}

void TestHealthCheck() {
    SystemStatus healthy;
    healthy.diskTotalMB = 28000;
    healthy.diskUsedMB = 8000;
    healthy.memTotalMB = 352;
    healthy.memUsedMB = 200;

    auto okReport = HealthCheckModel::Evaluate(healthy, 5 * 1024 * 1024, 0, 0, 0, Language::EN);
    assert(okReport.score == 100);
    assert(okReport.isHealthy());

    auto badReport = HealthCheckModel::Evaluate(healthy, 90 * 1024 * 1024, 1, 2, 1, Language::ZH);
    assert(badReport.score < 70);
    assert(badReport.issues.size() == 4);
}

void TestNetworkRescue() {
    FakeShellRunner runner;
    runner.nextResult = {0, "active\n"};
    NetworkRescueModel net(runner);
    auto rep = net.RunDiagnostics(Language::EN);
    assert(rep.steps.size() == 6);
    assert(rep.allPassed);
    assert(runner.recordedCalls.size() == 6);
}

void TestSystemToolsModel() {
    const std::string psOut =
        "    1   4096  0.1 systemd\n"
        " 1234  45000  8.5 python3\n"
        "  567  12000  1.2 APPLaunch\n";
    auto procs = SystemToolsModel::ParsePsOutput(psOut, 10);
    assert(procs.size() == 3);
    assert(procs[0].name == "python3");
    assert(!procs[0].protectedProc);
    assert(procs[1].protectedProc); // APPLaunch protected
    assert(procs[2].protectedProc); // systemd PID 1 protected

    FakeShellRunner runner;
    SystemToolsModel tools(runner);
    auto blocked = tools.KillProcess(1, "systemd");
    assert(!blocked.ok());
    assert(runner.recordedCalls.empty());

    auto killed = tools.KillProcess(1234, "python3");
    assert(killed.ok());
    assert(runner.recordedCalls.size() == 1);

    const std::string duOut = "2048\t/home/hebian/roms\n512\t/home/hebian/notes.txt\n";
    auto entries = SystemToolsModel::ParseDuOutput(duOut, 10);
    assert(entries.size() == 2);
    assert(entries[0].sizeKB == 2048);
    assert(SystemToolsModel::FormatSizeKB(2048) == "2.0 MB");

    auto bench = SystemToolsModel::RunDiskSpeedTest("", 2);
    assert(bench.success);
    assert(bench.writeMBps > 0.0);
    assert(bench.readMBps > 0.0);
}

void TestBackupModel() {
    ManagedApp a1; a1.name = "CardBili"; a1.packageName = "cardbili"; a1.protectedPkg = false;
    ManagedApp a2; a2.name = "Zero Manager"; a2.packageName = "zero-manager"; a2.protectedPkg = true;
    ManagedApp a3; a3.name = "CardBili Copy"; a3.packageName = "cardbili"; a3.protectedPkg = false;

    std::string text = BackupModel::SerializeAppList({a1, a2, a3});
    auto parsed = BackupModel::ParseAppList(text);
    assert(parsed.size() == 1);
    assert(parsed[0] == "cardbili");
}

void TestStartupServiceModel() {
    FakeShellRunner runner;
    StartupServiceModel svc(runner);
    assert(svc.IsEssentialService("APPLaunch.service"));
    assert(svc.IsEssentialService("systemd-journald.service"));
    assert(svc.IsEssentialService("ssh.service"));
    assert(!svc.IsEssentialService("bluetooth.service"));

    auto parsed = StartupServiceModel::ParseUnitFilesOutput(
        "bluetooth.service enabled enabled\n"
        "APPLaunch.service enabled enabled\n",
        false
    );
    assert(parsed.size() == 2);

    // Essential service must be blocked from disabling
    auto blocked = svc.SetServiceEnabled("APPLaunch.service", false, true);
    assert(!blocked.ok());
    assert(runner.recordedCalls.empty());

    // Optional service disable should call systemctl
    auto ok = svc.SetServiceEnabled("bluetooth.service", false, false);
    assert(ok.ok());
    assert(runner.recordedCalls.size() == 1);
}

int main() {
    TestI18nSwitching();
    TestErrorTranslator();
    TestDesktopParser();
    TestDpkgParsersAndProtection();
    TestSystemInfoParsing();
    TestViewModelNavigationAndLang();
    TestHealthCheck();
    TestNetworkRescue();
    TestSystemToolsModel();
    TestBackupModel();
    TestStartupServiceModel();
    std::cout << "All Zero Manager core tests passed!" << std::endl;
    return 0;
}
