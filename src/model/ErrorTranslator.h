#pragma once

#include <string>

namespace zeromanager {

enum class ErrorAction {
    None,
    RetryLater,
    RepairDpkg,
    FixDependencies,
    OpenStorage,
    CheckPermissions,
    CheckNetwork
};

struct FriendlyError {
    bool matched = false;
    std::string title;
    std::string message;
    std::string hint;
    ErrorAction action = ErrorAction::None;
};

class ErrorTranslator {
public:
    static FriendlyError Translate(const std::string& rawOutput);
};

} // namespace zeromanager
