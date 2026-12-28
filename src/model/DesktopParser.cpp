#include "model/DesktopParser.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <vector>

namespace zeromanager {
namespace {

std::string Trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::vector<std::string> SplitArgs(const std::string& line) {
    std::vector<std::string> tokens;
    std::string current;
    bool inSingle = false;
    bool inDouble = false;
    bool escaped = false;

    for (char c : line) {
        if (escaped) {
            current.push_back(c);
            escaped = false;
            continue;
        }
        if (c == '\\' && !inSingle) {
            escaped = true;
            continue;
        }
        if (c == '\'' && !inDouble) {
            inSingle = !inSingle;
            continue;
        }
        if (c == '"' && !inSingle) {
            inDouble = !inDouble;
            continue;
        }
        if (std::isspace(static_cast<unsigned char>(c)) && !inSingle && !inDouble) {
            if (!current.empty()) {
                tokens.push_back(current);
                current.clear();
            }
            continue;
        }
        current.push_back(c);
    }
    if (!current.empty()) {
        tokens.push_back(current);
    }
    return tokens;
}

bool ToBool(const std::string& value) {
    std::string lower = Trim(value);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return lower == "true" || lower == "1" || lower == "yes";
}

} // namespace

std::string BaseName(const std::string& path) {
    size_t slash = path.find_last_of('/');
    return (slash == std::string::npos) ? path : path.substr(slash + 1);
}

std::string DesktopParser::ExtractExecutable(const std::string& execLine) {
    const auto tokens = SplitArgs(execLine);
    size_t i = 0;

    while (i < tokens.size()) {
        const std::string& tok = tokens[i];
        const std::string base = BaseName(tok);
        // Skip leading wrappers like /usr/bin/sudo, env, pkexec, and flags like -n or --.
        if (base == "env" || base == "sudo" || base == "pkexec") {
            ++i;
            while (i < tokens.size() && !tokens[i].empty() && tokens[i][0] == '-') {
                if (tokens[i] == "--") {
                    ++i;
                    break;
                }
                ++i;
            }
            continue;
        }
        if (tok.find('=') != std::string::npos && tok.find('/') == std::string::npos) {
            ++i;
            continue;
        }
        return tok;
    }
    return "";
}

DesktopEntry DesktopParser::ParseString(const std::string& content, const std::string& filePath) {
    DesktopEntry entry;
    entry.filePath = filePath;

    std::istringstream iss(content);
    std::string line;
    bool inDesktopSection = false;

    while (std::getline(iss, line)) {
        std::string trimmed = Trim(line);
        if (trimmed.empty() || trimmed[0] == '#') {
            continue;
        }
        if (trimmed.front() == '[' && trimmed.back() == ']') {
            inDesktopSection = (trimmed == "[Desktop Entry]");
            continue;
        }
        if (!inDesktopSection) {
            continue;
        }

        size_t eq = trimmed.find('=');
        if (eq == std::string::npos) {
            continue;
        }

        std::string key = Trim(trimmed.substr(0, eq));
        std::string value = Trim(trimmed.substr(eq + 1));

        if (key == "Name" && entry.name.empty()) {
            entry.name = value;
        } else if (key == "Exec") {
            entry.execRaw = value;
            entry.execBinary = ExtractExecutable(value);
        } else if (key == "Icon") {
            entry.icon = value;
        } else if (key == "Comment" && entry.comment.empty()) {
            entry.comment = value;
        } else if (key == "NoDisplay") {
            entry.noDisplay = ToBool(value);
        }
    }

    entry.valid = !entry.name.empty() && !entry.execBinary.empty();
    return entry;
}

DesktopEntry DesktopParser::ParseFile(const std::string& filePath) {
    std::ifstream ifs(filePath);
    if (!ifs.is_open()) {
        DesktopEntry entry;
        entry.filePath = filePath;
        return entry;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return ParseString(oss.str(), filePath);
}

bool DesktopParser::SetNoDisplay(const std::string& filePath, bool hide) {
    std::ifstream ifs(filePath);
    if (!ifs.is_open()) {
        return false;
    }

    std::vector<std::string> lines;
    std::string line;
    bool inDesktopSection = false;
    bool updated = false;
    size_t insertPos = 0;

    while (std::getline(ifs, line)) {
        std::string trimmed = Trim(line);
        if (!trimmed.empty() && trimmed.front() == '[' && trimmed.back() == ']') {
            if (inDesktopSection && !updated) {
                insertPos = lines.size();
            }
            inDesktopSection = (trimmed == "[Desktop Entry]");
        } else if (inDesktopSection) {
            size_t eq = trimmed.find('=');
            if (eq != std::string::npos && Trim(trimmed.substr(0, eq)) == "NoDisplay") {
                line = hide ? "NoDisplay=true" : "NoDisplay=false";
                updated = true;
            }
        }
        lines.push_back(line);
    }
    ifs.close();

    if (!updated) {
        std::string newLine = hide ? "NoDisplay=true" : "NoDisplay=false";
        if (insertPos > 0 && insertPos <= lines.size()) {
            lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(insertPos), newLine);
        } else {
            lines.push_back(newLine);
        }
    }

    std::ofstream ofs(filePath, std::ios::trunc);
    if (!ofs.is_open()) {
        return false;
    }
    for (const auto& l : lines) {
        ofs << l << '\n';
    }
    return ofs.good();
}

} // namespace zeromanager
