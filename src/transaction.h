#ifndef TRANSACTION_H
#define TRANSACTION_H

#include <string>
#include <vector>

// Only one cpk may change the system at a time: held from before a command
// decides what to do until it ends. If another cpk holds the lock, the
// constructor says which one and held() is false.
class SystemLock {
public:
    explicit SystemLock(const std::string& command);
    ~SystemLock();
    SystemLock(const SystemLock&) = delete;
    SystemLock& operator=(const SystemLock&) = delete;
    bool held() const { return fd_ >= 0; }
private:
    int fd_;
};

// Name of the lock file in cpk_home_dir; cpk clean keeps it.
extern const std::string CPK_LOCK_FILE;

// "cpk upgrade vim": the command as the user would type it again.
std::string command_line_of(const std::string& command, const std::vector<std::string>& args);

// What an install or upgrade is doing, written before it touches each
// package and removed at the end. Finding it means that run was cut short:
// pkgadd records a package before copying its files, so the package may look
// installed without being complete.
struct Unfinished {
    std::string command;            // as command_line_of returns it
    std::string name, version;      // the package being installed
    std::string spec;               // name#version, or the path of a local .cpk
    bool force = false;             // it was being installed with --force
    std::vector<std::string> left;  // packages not started yet
};

// In the package database's directory, so each install root has its own.
std::string unfinished_path();
bool read_unfinished(Unfinished& unfinished);
bool write_unfinished(const Unfinished& unfinished);
void remove_unfinished();

// While it exists, Ctrl-C and SIGTERM do not kill cpk: they set
// interrupted(), so it can stop after the current package.
class InterruptGuard {
public:
    InterruptGuard();
    ~InterruptGuard();
    InterruptGuard(const InterruptGuard&) = delete;
    InterruptGuard& operator=(const InterruptGuard&) = delete;
};
bool interrupted();

#endif
