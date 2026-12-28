#include "model/ShellRunner.h"

#include <sstream>

#if defined(__unix__) || defined(__APPLE__)
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace zeromanager {

CommandResult ShellRunner::Run(
    const std::vector<std::string>& args,
    OutputLineCallback onLine
) const {
    CommandResult result;
    if (args.empty()) {
        result.output = "Empty command arguments";
        return result;
    }

#if defined(__unix__) || defined(__APPLE__)
    int pipeFds[2];
    if (pipe(pipeFds) != 0) {
        result.output = std::string("pipe() failed: ") + std::strerror(errno);
        return result;
    }

    pid_t pid = fork();
    if (pid < 0) {
        result.output = std::string("fork() failed: ") + std::strerror(errno);
        close(pipeFds[0]);
        close(pipeFds[1]);
        return result;
    }

    if (pid == 0) {
        close(pipeFds[0]);
        dup2(pipeFds[1], STDOUT_FILENO);
        dup2(pipeFds[1], STDERR_FILENO);
        close(pipeFds[1]);

        int devNull = open("/dev/null", O_RDONLY);
        if (devNull >= 0) {
            dup2(devNull, STDIN_FILENO);
            close(devNull);
        }

        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (const auto& arg : args) {
            argv.push_back(const_cast<char*>(arg.c_str()));
        }
        argv.push_back(nullptr);

        execvp(argv[0], argv.data());
        _exit(127);
    }

    close(pipeFds[1]);

    char buffer[512];
    std::string pendingLine;
    std::ostringstream fullOutput;

    while (true) {
        ssize_t n = read(pipeFds[0], buffer, sizeof(buffer));
        if (n > 0) {
            std::string chunk(buffer, static_cast<size_t>(n));
            fullOutput << chunk;

            if (onLine) {
                pendingLine += chunk;
                size_t pos = 0;
                while ((pos = pendingLine.find('\n')) != std::string::npos) {
                    std::string line = pendingLine.substr(0, pos);
                    if (!line.empty() && line.back() == '\r') {
                        line.pop_back();
                    }
                    onLine(line);
                    pendingLine.erase(0, pos + 1);
                }
            }
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            break;
        }
    }

    if (onLine && !pendingLine.empty()) {
        onLine(pendingLine);
    }

    close(pipeFds[0]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}

    if (WIFEXITED(status)) {
        result.exitCode = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        result.exitCode = 128 + WTERMSIG(status);
    } else {
        result.exitCode = -1;
    }
    result.output = fullOutput.str();
    return result;
#else
    (void)onLine;
    result.exitCode = -1;
    result.output = "ShellRunner is only supported on POSIX systems (Cardputer Zero Linux).";
    return result;
#endif
}

} // namespace zeromanager
