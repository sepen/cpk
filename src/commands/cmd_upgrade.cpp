#include "../cpk.h"
#include "../installed.h"
#include "../output.h"
#include "../package_index.h"
#include "../process.h"
#include "../utils.h"
#include "../transaction.h"
#include "cmd_install.h"
#include <sstream>
#include <vector>
#include <string>

// Newest version of a package in the index ("" if it is not there).
static std::string latest_version(const std::string& name) {
    std::string package, pkgname, pkgver, pkgarch;
    return find_package(name, package, pkgname, pkgver, pkgarch) ? pkgver : "";
}

// Packages in cpk_build_list are built on this system: upgrade never installs
// the repository's binary over them, and says how to build the new version.
static void print_local_builds(const std::vector<std::string>& names) {
    if (names.empty()) return;
    print_header("Built locally (cpk_build_list), not upgraded (" + std::to_string(names.size()) + ")");
    std::vector<std::vector<std::string>> rows;
    for (const std::string& name : names) {
        rows.push_back({name, get_installed_version(name) + " -> " + latest_version(name)});
    }
    print_columns(rows);
    std::string commands;
    for (const std::string& name : names) commands += "\n  cpk build " + name;
    print_message("To upgrade them, build each one as a normal user:" + commands +
                  "\nthen install it with the pkgadd command cpk build prints");
}

int cmd_upgrade(const std::vector<std::string>& args) {

    if (!cpk_is_privileged_process()) {
        print_error("cpk upgrade must be run as root");
        return 1;
    }

    const std::string command = command_line_of("upgrade", args);
    SystemLock lock(command);
    if (!lock.held()) return 1;
    // Before looking for outdated packages: one cut short halfway may already
    // be recorded with its new version.
    if (!finish_unfinished(command)) return 1;

    if (!cpk_file_readable(get_cpkindex_path())) {
        cpk_print_missing_index_error();
        return 1;
    }

    bool failed = false;
    std::vector<InstallRequest> requests;
    std::vector<std::string> packages;
    std::vector<std::string> local_builds;

    // If no specific packages are provided, upgrade only packages with newer versions available
    if (args.empty()) {
        // Get installed packages
        std::string installed_packages;
        list_installed_packages(&installed_packages);

        // Read installed packages line by line and split into name & version
        std::string installed_pkgname, installed_pkgver;
        std::string package, pkgname, pkgver, pkgarch;
        std::istringstream installed_stream(installed_packages);

        while (installed_stream >> installed_pkgname >> installed_pkgver) {
            if (find_package(installed_pkgname, package, pkgname, pkgver, pkgarch)) {
                if (installed_pkgname == pkgname && compare_versions(installed_pkgver, pkgver) < 0) {
                    // Only add if available version is newer than installed
                    if (in_build_list(installed_pkgname)) {
                        local_builds.push_back(installed_pkgname);
                    } else {
                        packages.push_back(installed_pkgname);
                    }
                }
            }
        }

        if (packages.empty()) {
            if (local_builds.empty()) {
                print_message("No outdated packages");
            } else {
                print_local_builds(local_builds);
            }
            return 0;
        }
        print_header("Upgrading " + std::to_string(packages.size()) + " outdated package" +
                     (packages.size() == 1 ? "" : "s"));
        std::vector<std::vector<std::string>> rows;
        for (const std::string& name : packages) {
            rows.push_back({name, get_installed_version(name) + " -> " + latest_version(name)});
        }
        print_columns(rows);
    }
    else {
        packages = args;
    }

    // Check which packages have updates available
    for (const std::string& pkg : packages) {
        std::string package, pkgname, pkgver, pkgarch;
        if (find_package(pkg, package, pkgname, pkgver, pkgarch)) {
            const std::string installed_ver = get_installed_version(pkgname);
            if (installed_ver.empty()) {
                print_error(pkgname + " is not installed");
                failed = true;
                continue;
            }
            // Never downgrade: the index may only carry an older build than
            // the one installed (e.g. installed 0.4-1, index 0.1dev-1).
            const int cmp = compare_versions(installed_ver, pkgver);
            if (cmp == 0) {
                print_warning(pkgname + " " + installed_ver + " is already installed and up-to-date");
                continue;
            }
            if (cmp > 0) {
                print_warning(pkgname + " " + installed_ver + " is newer than " + pkgver +
                              " in the index; not downgrading");
                continue;
            }
            if (in_build_list(pkgname)) {
                local_builds.push_back(pkgname);
                continue;
            }
            InstallRequest request;
            request.spec = pkgname;
            request.upgrade = true;
            requests.push_back(request);
        }
        else {
            print_error(missing_package_message(pkg));
            failed = true;
        }
    }

    if (!requests.empty() && install_packages(requests, command) != 0) failed = true;

    print_local_builds(local_builds);
    return failed ? 1 : 0;
}
