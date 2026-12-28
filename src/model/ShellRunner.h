#pragma once

#include <functional>
#include <string>
#include <vector>

namespace zeromanager {

struct CommandResult {
    int exitCode = -1;
    std::string output;
    bool ok() const { return exitCode == 0; }
};

using OutputLineCallback = std::function<void(const std::string& line)>;

/**
 * Executes external commands directly via argv (fork + execvp) on POSIX systems
 * to avoid shell injection when handling package names or file paths.
 */
class ShellRunner {
public:
    virtual ~ShellRunner() = default;

    virtual CommandResult Run(
        const std::vector<std::string>& args,
        OutputLineCallback onLine = nullptr
    ) const;
};

} // namespace zeromanager
