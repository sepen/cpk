#include "process.h"
#include "cpk_config.h"
#include "fs_compat.h"
#include "output.h"
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <sched.h>
#include <sstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

// Run a command and stream its output in real time.
// The command runs with fork/execvp, not through a shell: every argument is
// passed to the program as-is, so package names, versions or paths coming
// from a remote CPKINDEX cannot inject shell syntax. Empty arguments are
// skipped (the old shell-based version dropped them through word splitting).
// stderr is merged into stdout so both are captured.
int run_command(const std::string& command, const std::vector<std::string>& args, std::string* output, bool show_output) {
    if (output) output->clear();

    std::vector<std::string> argv_storage;
    argv_storage.push_back(command);
    for (const std::string& arg : args) {
        if (!arg.empty()) argv_storage.push_back(arg);
    }
    std::vector<char*> argv;
    for (std::string& arg : argv_storage) argv.push_back(&arg[0]);
    argv.push_back(nullptr);

    int pipefd[2];
    if (pipe(pipefd) != 0) {
        print_error("Cannot run " + command);
        return -1;
    }

    std::cout.flush();
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        print_error("Failed to run " + command);
        return -1;
    }

    if (pid == 0) {
        // Child: send stdout and stderr to the pipe, then exec the program.
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        execvp(argv[0], argv.data());
        std::string err = command + ": " + std::strerror(errno) + "\n";
        ssize_t ignored = write(STDERR_FILENO, err.c_str(), err.size());
        (void)ignored;
        _exit(127);
    }

    close(pipefd[1]);
    char buffer[4096];
    ssize_t n;
    while ((n = read(pipefd[0], buffer, sizeof(buffer))) != 0) {
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (show_output) {
            std::cout.write(buffer, n);
            std::cout.flush();
        }
        if (output) output->append(buffer, static_cast<size_t>(n));
    }
    close(pipefd[0]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// Helper function to run scripts
bool execute_script(const std::string& script_path, const std::string& msg) {
    if (!fs::exists(script_path)) {
        return false;
    }
    // pre-install and post-install scripts do not support alternative installation root
    if (config.install_root != "/") {
        print_warning("Skipping script " + script_path + " (not supported with alternative root)");
        return true;
    }
    print_header(msg);
    if (run_command("sh", {"-x", script_path}, nullptr) != 0) {
        print_error("Failed to execute script " + script_path);
        return false;
    }
    return true;
}

bool cpk_is_privileged_process() {
    return geteuid() == static_cast<uid_t>(0);
}

bool find_in_path(const std::string& command) {
    if (command.empty()) return false;
    if (command.find('/') != std::string::npos) {
        return access(command.c_str(), X_OK) == 0;
    }
    const char* path = std::getenv("PATH");
    std::istringstream dirs(path ? path : "/usr/bin:/bin");
    std::string dir;
    while (std::getline(dirs, dir, ':')) {
        if (dir.empty()) dir = ".";
        const std::string candidate = dir + "/" + command;
        struct stat st;
        if (stat(candidate.c_str(), &st) == 0 && S_ISREG(st.st_mode) && access(candidate.c_str(), X_OK) == 0) {
            return true;
        }
    }
    return false;
}

static bool write_proc_file(const char* path, const std::string& text) {
    const int fd = open(path, O_WRONLY);
    if (fd < 0) return false;
    const bool ok = write(fd, text.c_str(), text.size()) == static_cast<ssize_t>(text.size());
    close(fd);
    return ok;
}

// Enter a new user namespace where the calling user is root: what
// 'unshare --map-root-user' does. Files created inside show as root/root,
// while the process gains no privileges outside it.
static bool enter_user_namespace() {
    const uid_t uid = getuid();
    const gid_t gid = getgid();
    if (unshare(CLONE_NEWUSER) != 0) return false;
    // setgroups must be denied before an unprivileged process may map its gid.
    write_proc_file("/proc/self/setgroups", "deny");
    return write_proc_file("/proc/self/uid_map", "0 " + std::to_string(uid) + " 1") &&
           write_proc_file("/proc/self/gid_map", "0 " + std::to_string(gid) + " 1");
}

bool user_namespace_available() {
    std::cout.flush();
    const pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) _exit(enter_user_namespace() ? 0 : 1);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int run_logged_command(const std::vector<std::string>& command, const std::string& log_path,
                       bool show_output, bool user_namespace) {
    if (command.empty()) return -1;
    std::ofstream log(log_path, std::ios::trunc);
    if (!log.is_open()) {
        print_error("Cannot write " + log_path);
        return -1;
    }

    std::vector<std::string> argv_storage(command);
    std::vector<char*> argv;
    for (std::string& arg : argv_storage) argv.push_back(&arg[0]);
    argv.push_back(nullptr);

    int pipefd[2];
    if (pipe(pipefd) != 0) {
        print_error("Cannot run " + command[0]);
        return -1;
    }

    std::cout.flush();
    const pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        print_error("Failed to run " + command[0]);
        return -1;
    }

    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        if (user_namespace && !enter_user_namespace()) {
            std::string err = std::string("cannot enter a user namespace: ") + std::strerror(errno) + "\n";
            ssize_t ignored = write(STDERR_FILENO, err.c_str(), err.size());
            (void)ignored;
            _exit(126);
        }
        execvp(argv[0], argv.data());
        std::string err = command[0] + ": " + std::strerror(errno) + "\n";
        ssize_t ignored = write(STDERR_FILENO, err.c_str(), err.size());
        (void)ignored;
        _exit(127);
    }

    close(pipefd[1]);
    char buffer[4096];
    ssize_t n;
    while ((n = read(pipefd[0], buffer, sizeof(buffer))) != 0) {
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        log.write(buffer, n);
        log.flush();
        if (show_output) {
            std::cout.write(buffer, n);
            std::cout.flush();
        }
    }
    close(pipefd[0]);
    log.close();

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
