#pragma once

#include "model/I18n.h"
#include "model/ShellRunner.h"

#include <string>
#include <vector>

namespace zeromanager {

struct NetworkCheckStep {
    std::string label;
    bool passed = false;
    std::string detail;
};

struct NetworkDiagnosticReport {
    bool allPassed = false;
    std::string summary;
    std::vector<NetworkCheckStep> steps;
};

class NetworkRescueModel {
public:
    explicit NetworkRescueModel(const ShellRunner& runner);

    NetworkDiagnosticReport RunDiagnostics(Language lang = I18n::GetLanguage()) const;
    CommandResult ReconnectWifi(OutputLineCallback onLine = nullptr) const;

private:
    const ShellRunner& runner_;
};

} // namespace zeromanager
