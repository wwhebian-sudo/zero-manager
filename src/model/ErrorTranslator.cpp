#include "model/ErrorTranslator.h"
#include "model/I18n.h"

#include <algorithm>
#include <cctype>

namespace zeromanager {
namespace {

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

bool ContainsAny(const std::string& haystack, std::initializer_list<const char*> needles) {
    for (const char* needle : needles) {
        if (haystack.find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

} // namespace

FriendlyError ErrorTranslator::Translate(const std::string& rawOutput) {
    const std::string lower = ToLower(rawOutput);

    if (ContainsAny(lower, {"could not get lock", "lock-frontend", "unable to lock"})) {
        return {
            true,
            I18n::Tr(StrKey::ErrBusyTitle),
            I18n::Tr(StrKey::ErrBusyMsg),
            I18n::Tr(StrKey::ErrBusyHint),
            ErrorAction::RetryLater
        };
    }

    if (ContainsAny(lower, {"dpkg was interrupted", "dpkg --configure -a"})) {
        return {
            true,
            I18n::Tr(StrKey::ErrInterruptedTitle),
            I18n::Tr(StrKey::ErrInterruptedMsg),
            I18n::Tr(StrKey::ErrInterruptedHint),
            ErrorAction::RepairDpkg
        };
    }

    if (ContainsAny(lower, {"unmet dependencies", "held broken packages", "dependency problems"})) {
        return {
            true,
            I18n::Tr(StrKey::ErrDepsTitle),
            I18n::Tr(StrKey::ErrDepsMsg),
            I18n::Tr(StrKey::ErrDepsHint),
            ErrorAction::FixDependencies
        };
    }

    if (ContainsAny(lower, {"no space left on device", "not enough free space"})) {
        return {
            true,
            I18n::Tr(StrKey::ErrSpaceTitle),
            I18n::Tr(StrKey::ErrSpaceMsg),
            I18n::Tr(StrKey::ErrSpaceHint),
            ErrorAction::OpenStorage
        };
    }

    if (ContainsAny(lower, {
            "permission denied",
            "are you root",
            "must be run as root",
            "a terminal is required",
            "a password is required",
            "sudo: unable"
        })) {
        return {
            true,
            I18n::Tr(StrKey::ErrPermTitle),
            I18n::Tr(StrKey::ErrPermMsg),
            I18n::Tr(StrKey::ErrPermHint),
            ErrorAction::CheckPermissions
        };
    }

    if (ContainsAny(lower, {"temporary failure resolving", "failed to fetch", "could not resolve"})) {
        return {
            true,
            I18n::Tr(StrKey::ErrNetTitle),
            I18n::Tr(StrKey::ErrNetMsg),
            I18n::Tr(StrKey::ErrNetHint),
            ErrorAction::CheckNetwork
        };
    }

    if (ContainsAny(lower, {"reinstreq", "half-installed", "half-configured", "in a very bad inconsistent state"})) {
        return {
            true,
            I18n::Tr(StrKey::ErrBrokenTitle),
            I18n::Tr(StrKey::ErrBrokenMsg),
            I18n::Tr(StrKey::ErrBrokenHint),
            ErrorAction::RepairDpkg
        };
    }

    return {
        false,
        I18n::Tr(StrKey::ErrUnknownTitle),
        I18n::Tr(StrKey::ErrUnknownMsg),
        I18n::Tr(StrKey::ErrUnknownHint),
        ErrorAction::None
    };
}

} // namespace zeromanager
