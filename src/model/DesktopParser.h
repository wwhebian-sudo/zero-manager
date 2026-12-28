#pragma once

#include <string>

namespace zeromanager {

struct DesktopEntry {
    std::string filePath;
    std::string name;
    std::string execRaw;
    std::string execBinary;
    std::string icon;
    std::string comment;
    bool noDisplay = false;
    bool valid = false;
};

class DesktopParser {
public:
    static DesktopEntry ParseString(const std::string& content, const std::string& filePath = "");
    static DesktopEntry ParseFile(const std::string& filePath);
    static std::string ExtractExecutable(const std::string& execLine);
    static bool SetNoDisplay(const std::string& filePath, bool hide);
};

} // namespace zeromanager
