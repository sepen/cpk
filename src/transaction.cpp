#include "transaction.h"
#include "cpk.h"
#include "utils.h"
#include "fs_compat.h"
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <sys/file.h>
#include <unistd.h>

const std::string CPK_LOCK_FILE = ".lock";

std::string command_line_of(const std::string& command, const std::vector<std::string>& args) {
    std::string line = "cpk ";
    if (CPK_INSTALL_ROOT != "/") line += "-r " + CPK_INSTALL_ROOT + " ";
    line += command;
    for (const auto& arg : args) line += " " + arg;
    return line;
}

static bool write_all(int fd, const std::string& text) {
    size_t done = 0;
    while (done < text.size()) {
        const ssize_t n = write(fd, text.data() + done, text.size() - done);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        done += static_cast<size_t>(n);
    }
    return true;
}

SystemLock::SystemLock(const std::string& command) : fd_(-1) {
    std::error_code ec;
    fs::create_directories(CPK_HOME_DIR, ec);
    const std::string path = CPK_HOME_DIR + "/" + CPK_LOCK_FILE;
    // O_CLOEXEC: a daemon started by a post-install script must not keep it.
    const int fd = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0) {
        print_error("Cannot open the lock " + path + ": " + std::strerror(errno));
        return;
    }
    if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
        if (errno != EWOULDBLOCK) {
            print_error("Cannot lock " + path + ": " + std::strerror(errno));
        } else {
            // The holder wrote "<pid> <command>".
            std::ifstream in(path);
            std::string pid, holder;
            in >> pid;
            std::getline(in >> std::ws, holder);
            print_error((holder.empty() ? "Another cpk" : holder + " (PID " + pid + ")") +
                        " is changing the system; try again when it finishes");
        }
        close(fd);
        return;
    }
    // Only informative, so a full disk does not matter here.
    if (ftruncate(fd, 0) == 0) write_all(fd, std::to_string(getpid()) + " " + command + "\n");
    fd_ = fd;
}

SystemLock::~SystemLock() {
    if (fd_ < 0) return;
    // Empty, not removed: removing it would let two processes lock two files.
    if (ftruncate(fd_, 0) != 0) { /* the lock itself is what counts */ }
    close(fd_);
}

std::string unfinished_path() {
    return CPK_INSTALL_ROOT + (CPK_INSTALL_ROOT.empty() || CPK_INSTALL_ROOT.back() != '/' ? "/" : "") +
           "var/lib/pkg/cpk.unfinished";
}

bool read_unfinished(Unfinished& unfinished) {
    unfinished = Unfinished();
    std::ifstream in(unfinished_path());
    if (!in.is_open()) return false;
    std::string line;
    while (std::getline(in, line)) {
        const size_t space = line.find(' ');
        if (space == std::string::npos) continue;
        const std::string key = line.substr(0, space);
        const std::string value = line.substr(space + 1);
        if (key == "command") unfinished.command = value;
        else if (key == "name") unfinished.name = value;
        else if (key == "version") unfinished.version = value;
        else if (key == "spec") unfinished.spec = value;
        else if (key == "force") unfinished.force = value == "yes";
        else if (key == "left") unfinished.left.push_back(value);
    }
    return !unfinished.name.empty();
}

bool write_unfinished(const Unfinished& unfinished) {
    std::string text = "command " + unfinished.command + "\nname " + unfinished.name + "\nversion " +
                       unfinished.version + "\nspec " + unfinished.spec + "\nforce " +
                       (unfinished.force ? "yes" : "no") + "\n";
    for (const auto& name : unfinished.left) text += "left " + name + "\n";

    // Written aside and synced, so a power cut leaves the old one or the new one.
    const std::string path = unfinished_path();
    const std::string tmp = path + ".new";
    const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    bool ok = fd >= 0 && write_all(fd, text) && fsync(fd) == 0;
    int error = errno;
    if (fd >= 0) close(fd);
    if (ok && std::rename(tmp.c_str(), path.c_str()) != 0) {
        ok = false;
        error = errno;
    }
    if (!ok) {
        unlink(tmp.c_str());
        print_error("Cannot write " + path + ": " + std::strerror(error));
    }
    return ok;
}

void remove_unfinished() {
    unlink(unfinished_path().c_str());
}

static volatile sig_atomic_t g_interrupted = 0;
static const int g_signals[] = { SIGINT, SIGTERM, SIGHUP };
static struct sigaction g_previous[3];

static void on_interrupt(int) {
    if (!g_interrupted) {
        const char msg[] = "\nInterrupted: stopping after this package\n";
        const int saved = errno;
        const ssize_t ignored = write(STDERR_FILENO, msg, sizeof(msg) - 1);
        (void)ignored;
        errno = saved;
    }
    g_interrupted = 1;
}

InterruptGuard::InterruptGuard() {
    struct sigaction action;
    std::memset(&action, 0, sizeof(action));
    action.sa_handler = on_interrupt;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    for (int i = 0; i < 3; ++i) {
        sigaction(g_signals[i], nullptr, &g_previous[i]);
        // Leave an ignored signal ignored (nohup).
        if (g_previous[i].sa_handler != SIG_IGN) sigaction(g_signals[i], &action, nullptr);
    }
}

InterruptGuard::~InterruptGuard() {
    for (int i = 0; i < 3; ++i) sigaction(g_signals[i], &g_previous[i], nullptr);
}

bool interrupted() {
    return g_interrupted != 0;
}
