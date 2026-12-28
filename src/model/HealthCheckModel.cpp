#include "model/HealthCheckModel.h"

#include <algorithm>

namespace zeromanager {

HealthReport HealthCheckModel::Evaluate(
    const SystemStatus& status,
    uint64_t aptCacheBytes,
    size_t brokenPkgCount,
    size_t orphanIconCount,
    size_t leftoverConfigCount,
    Language lang
) {
    const bool zh = (lang == Language::ZH);
    HealthReport report;
    report.score = 100;

    if (brokenPkgCount > 0) {
        int penalty = std::min(50, static_cast<int>(brokenPkgCount) * 25);
        report.score -= penalty;
        report.issues.push_back({
            HealthIssueKind::BrokenPackage,
            penalty,
            zh ? "发现损坏软件包" : "Broken packages found",
            std::to_string(brokenPkgCount) + (zh ? " 个包需要修复" : " package(s) need repair")
        });
    }

    if (orphanIconCount > 0) {
        int penalty = std::min(15, static_cast<int>(orphanIconCount) * 5);
        report.score -= penalty;
        report.issues.push_back({
            HealthIssueKind::OrphanIcon,
            penalty,
            zh ? "发现孤儿桌面图标" : "Orphan desktop icons",
            std::to_string(orphanIconCount) + (zh ? " 个失效图标可清理" : " dead icon(s) can be cleaned")
        });
    }

    if (leftoverConfigCount > 0) {
        int penalty = std::min(12, static_cast<int>(leftoverConfigCount) * 4);
        report.score -= penalty;
        report.issues.push_back({
            HealthIssueKind::LeftoverConfig,
            penalty,
            zh ? "存在卸载残留配置" : "Leftover config files",
            std::to_string(leftoverConfigCount) + (zh ? " 个已卸软件残留配置" : " removed pkg config(s)")
        });
    }

    const uint64_t cacheMB = aptCacheBytes / (1024ULL * 1024ULL);
    if (cacheMB >= 80) {
        report.score -= 15;
        report.issues.push_back({
            HealthIssueKind::AptCacheLarge,
            15,
            zh ? "APT 缓存较大" : "Large APT cache",
            std::to_string(cacheMB) + " MB"
        });
    } else if (cacheMB >= 20) {
        report.score -= 8;
        report.issues.push_back({
            HealthIssueKind::AptCacheLarge,
            8,
            zh ? "有可清理的缓存" : "Cleanable APT cache",
            std::to_string(cacheMB) + " MB"
        });
    }

    if (status.diskTotalMB > 0) {
        const uint64_t freeMB = (status.diskTotalMB > status.diskUsedMB)
            ? (status.diskTotalMB - status.diskUsedMB) : 0;
        const double freeRatio = static_cast<double>(freeMB) / static_cast<double>(status.diskTotalMB);
        if (freeRatio < 0.05) {
            report.score -= 25;
            report.issues.push_back({
                HealthIssueKind::LowDiskSpace,
                25,
                zh ? "存储空间严重不足" : "Critically low disk space",
                std::to_string(freeMB) + (zh ? " MB 剩余" : " MB free")
            });
        } else if (freeRatio < 0.15) {
            report.score -= 15;
            report.issues.push_back({
                HealthIssueKind::LowDiskSpace,
                15,
                zh ? "存储空间偏低" : "Low disk space",
                std::to_string(freeMB) + (zh ? " MB 剩余" : " MB free")
            });
        }
    }

    if (status.memTotalMB > 0) {
        const double memRatio = static_cast<double>(status.memUsedMB) / static_cast<double>(status.memTotalMB);
        if (memRatio > 0.85) {
            report.score -= 10;
            report.issues.push_back({
                HealthIssueKind::HighMemoryUsage,
                10,
                zh ? "内存占用较高" : "High memory usage",
                std::to_string(status.memUsedMB) + " / " + std::to_string(status.memTotalMB) + " MB"
            });
        }
    }

    if (report.score < 0) report.score = 0;

    if (report.score >= 90) {
        report.grade = zh ? "极佳" : "Excellent";
    } else if (report.score >= 75) {
        report.grade = zh ? "良好" : "Good";
    } else if (report.score >= 50) {
        report.grade = zh ? "需优化" : "Needs Fix";
    } else {
        report.grade = zh ? "急需修复" : "Critical";
    }

    return report;
}

} // namespace zeromanager
