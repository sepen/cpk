#ifndef CMD_INSTALL_H
#define CMD_INSTALL_H

#include <vector>
#include <string>

struct InstallRequest {
    std::string spec;      // name, name#version, or path of a local .cpk
    bool upgrade = false;  // upgrade it if it is already installed
    bool no_deps = false;
    bool force = false;    // pkgadd -f
};

// Install the requested packages and their dependencies: download and verify
// everything, then install. command is what the user ran, to say how to
// finish if it is interrupted. The caller holds the SystemLock.
int install_packages(const std::vector<InstallRequest>& requests, const std::string& command);

// If an install or upgrade was cut short, finish the package it was
// installing. False if it could not: the system should not be changed further.
bool finish_unfinished(const std::string& command);

int cmd_install(const std::vector<std::string>& args);

#endif
