#include "model/NetworkRescueModel.h"

#include <algorithm>

namespace zeromanager {
namespace {

std::string TrimOutput(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) {
        s.pop_back();
    }
    size_t start = s.find_first_not_of(" \t\r\n");
    return (start == std::string::npos) ? "" : s.substr(start);
}

} // namespace

NetworkRescueModel::NetworkRescueModel(const ShellRunner& runner)
    : runner_(runner) {}

NetworkDiagnosticReport NetworkRescueModel::RunDiagnostics(Language lang) const {
    const bool zh = (lang == Language::ZH);
    NetworkDiagnosticReport report;

    // 1. Check Wi-Fi radio / connection state
    const CommandResult wifiRes = runner_.Run({"iwgetid", "-r"});
    const std::string ssid = TrimOutput(wifiRes.output);
    const bool wifiOk = wifiRes.ok() && !ssid.empty();
    report.steps.push_back({
        zh ? "Wi-Fi 连接" : "Wi-Fi Link",
        wifiOk,
        wifiOk ? ssid : (zh ? "未连接 Wi-Fi" : "Not connected")
    });

    // 2. Check IP address assigned
    const CommandResult ipRes = runner_.Run({"hostname", "-I"});
    std::string ip = TrimOutput(ipRes.output);
    size_t sp = ip.find(' ');
    if (sp != std::string::npos) ip = ip.substr(0, sp);
    const bool ipOk = ipRes.ok() && !ip.empty();
    report.steps.push_back({
        zh ? "IP 地址" : "IP Address",
        ipOk,
        ipOk ? ip : (zh ? "未获取到 IP" : "No IP assigned")
    });

    // 3. Check DNS resolution
    const CommandResult dnsRes = runner_.Run({"getent", "hosts", "deb.debian.org"});
    const bool dnsOk = dnsRes.ok() && !TrimOutput(dnsRes.output).empty();
    report.steps.push_back({
        zh ? "DNS 解析" : "DNS Lookup",
        dnsOk,
        dnsOk ? "OK" : (zh ? "域名解析失败" : "DNS failed")
    });

    // 4. Check Cardputer Zero store reachability
    const CommandResult storeRes = runner_.Run({"getent", "hosts", "cardputer.cc"});
    const bool storeOk = storeRes.ok() && !TrimOutput(storeRes.output).empty();
    report.steps.push_back({
        zh ? "商店连通性" : "App Store",
        storeOk,
        storeOk ? "cardputer.cc OK" : (zh ? "暂时无法访问" : "Unreachable")
    });

    report.allPassed = wifiOk && ipOk && dnsOk && storeOk;
    if (report.allPassed) {
        report.summary = zh ? "网络正常，可以正常下载与更新" : "Network healthy";
    } else if (!wifiOk) {
        report.summary = zh ? "未连接 Wi-Fi，请检查无线网络" : "Wi-Fi disconnected";
    } else if (!ipOk) {
        report.summary = zh ? "已连 Wi-Fi 但无 IP，请尝试重连" : "No IP from router";
    } else if (!dnsOk) {
        report.summary = zh ? "DNS 解析异常，无法访问外网" : "DNS resolution failed";
    } else {
        report.summary = zh ? "外网正常，但商店域名暂时不可达" : "Store unreachable";
    }

    return report;
}

CommandResult NetworkRescueModel::ReconnectWifi(OutputLineCallback onLine) const {
    return runner_.Run({"nmcli", "device", "wifi", "rescan"}, std::move(onLine));
}

} // namespace zeromanager
