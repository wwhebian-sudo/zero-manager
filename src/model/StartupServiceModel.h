#pragma once

#include "model/ShellRunner.h"

#include <string>
#include <vector>

namespace zeromanager {

struct StartupService {
    std::string unitName;
    std::string state;
    bool userUnit = false;
    bool essential = false; // True = recommended to keep / locked from one-click disable
};

class StartupServiceModel {
public:
    explicit StartupServiceModel(const ShellRunner& runner);

    std::vector<StartupService> ListEnabledServices() const;
    bool IsEssentialService(const std::string& unitName) const;
    CommandResult SetServiceEnabled(
        const std::string& unitName,
        bool enable,
        bool userUnit = false,
        OutputLineCallback onLine = nullptr
    ) const;

    static std::vector<StartupService> ParseUnitFilesOutput(const std::string& output, bool userUnit);

private:
    const ShellRunner& runner_;
};

} // namespace zeromanager
