#include "../cpk.h"
#include "../cpk_archive.h"
#include "../help.h"
#include "../installed.h"
#include "../output.h"
#include "../package_index.h"
#include "../process.h"
#include "../signature.h"
#include "../utils.h"
#include "../fs_compat.h"
#include <fstream>
#include <iostream>
#include <vector>
#include <string>

// How pkgmk is run: as the user under fakeroot, as the user mapped to root in
// a user namespace, or as root itself (--force).
enum class BuildMode { Fakeroot, UserNamespace, Root };

static bool log_mentions_owner_change(const std::string& log_path) {
    std::ifstream in(log_path);
    std::string line;
    while (std::getline(in, line)) {
        if (line.find("chown") != std::string::npos || line.find("chgrp") != std::string::npos) return true;
    }
    return false;
}

int cmd_build(const std::vector<std::string>& args) {
    std::vector<std::string> positional;
    bool force = false;
    for (const auto& a : args) {
        if (a == "--force" || a == "-f") {
            force = true;
        } else {
            positional.push_back(a);
        }
    }
    if (positional.empty()) {
        print_error("Package name is required");
        return 1;
    }
    if (positional.size() > 1) {
        print_unexpected_argument("build", positional[1]);
        return 1;
    }

    // Building as root lets a port that writes outside $PKG change the real
    // system; as a normal user such writes fail.
    BuildMode mode;
    if (cpk_is_privileged_process()) {
        if (!force) {
            print_error("Building as root can write outside $PKG; run cpk build as a normal user, or use --force");
            return 1;
        }
        mode = BuildMode::Root;
    } else if (find_in_path(config.fakeroot_cmd)) {
        mode = BuildMode::Fakeroot;
    } else if (user_namespace_available()) {
        mode = BuildMode::UserNamespace;
    } else {
        print_error("cpk build needs fakeroot (cpk_fakeroot_cmd) or user namespaces to build as a normal user");
        return 1;
    }

    std::string package, pkgname, pkgver, pkgarch;
    if (!find_package(positional[0], package, pkgname, pkgver, pkgarch, true)) return 1;

    // cpk_home_dir for root, ~/.cpk for a normal user.
    const std::string work_dir = get_cache_dir();
    const std::string package_source = work_dir + "/" + pkgname + "/" + pkgver;
    const std::string package_path = work_dir + "/" + package;

    if (!fs::is_directory(package_source)) {
        if (!fetch_verified_package(package, package_path) || !extract_package(package_path, work_dir)) {
            print_error("Failed to retrieve " + package);
            return 1;
        }
    }

    if (!set_working_directory(package_source)) {
        print_error("Cannot change to directory " + package_source);
        return 1;
    }

    std::vector<std::string> command;
    std::string how;
    switch (mode) {
    case BuildMode::Fakeroot:
        command = { config.fakeroot_cmd, config.pkgmk_cmd, "-d" };
        how = "with " + config.fakeroot_cmd;
        break;
    case BuildMode::UserNamespace:
        command = { config.pkgmk_cmd, "-d" };
        how = "in a user namespace";
        break;
    case BuildMode::Root:
        command = { config.pkgmk_cmd, "-d" };
        how = "as root";
        break;
    }

    const std::string log_path = package_source + "/build.log";
    print_header("Building " + pkgname + " " + pkgver);
    if (config.verbose) {
        std::string line;
        for (const auto& c : command) line += (line.empty() ? "" : " ") + c;
        print_message(line + " (" + how + ", in " + package_source + ")");
    }
    print_message("Build log: " + log_path);

    const int ret = run_logged_command(command, log_path, config.verbose, mode == BuildMode::UserNamespace);
    if (ret != 0) {
        if (!config.verbose) {
            for (const auto& line : last_lines(log_path, 20)) std::cout << line << "\n";
            std::cout.flush();
        }
        if (mode == BuildMode::UserNamespace && log_mentions_owner_change(log_path)) {
            print_message("Only your own user is mapped in the user namespace; a port that changes "
                          "file owners needs " + config.fakeroot_cmd + " (cpk_fakeroot_cmd)");
        }
        print_error("Build failed, see " + log_path);
        return 1;
    }

    if (config.build_log != "keep") {
        std::error_code ec;
        fs::remove(log_path, ec);
    }

    print_success("Built " + pkgname + " " + pkgver);
    const std::string package_file = find_package_file(package_source, pkgname, pkgver);
    if (!package_file.empty()) {
        print_message("Package: " + package_file);
        std::string install = cpk_is_privileged_process() ? "" : "sudo ";
        install += "pkgadd ";
        if (config.install_root != "/") install += "-r " + config.install_root + " ";
        if (is_package_installed(pkgname)) install += "-u ";
        print_message("To install it, run:\n  " + install + package_file);
    }
    return 0;
}
