#pragma once

#include "model/AppManagerModel.h"
#include "model/I18n.h"
#include "model/SystemInfoModel.h"

#include <cstdint>
#include <string>
#include <vector>

namespace zeromanager {

enum class HealthIssueKind {
    BrokenPackage,
    OrphanIcon,
    LeftoverConfig,
    AptCacheLarge,
    LowDiskSpace,
    HighMemoryUsage
};

struct HealthIssue {
    HealthIssueKind kind;
    int penalty = 0;
    std::string title;
    std::string detail;
};

struct HealthReport {
    int score = 100;           // 0..100
    std::string grade;         // Excellent / Good / Needs Fix (or 中文)
    std::vector<HealthIssue> issues;

    bool isHealthy() const { return score >= 85 && issues.empty(); }
};

class HealthCheckModel {
public:
    static HealthReport Evaluate(
        const SystemStatus& status,
        uint64_t aptCacheBytes,
        size_t brokenPkgCount,
        size_t orphanIconCount,
        size_t leftoverConfigCount,
        Language lang = I18n::GetLanguage()
    );
};

} // namespace zeromanager
