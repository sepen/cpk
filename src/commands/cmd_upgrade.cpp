#include "../cpk.h"
#include "../utils.h"
#include "cmd_install.h"
#include <sstream>
#include <vector>
#include <string>

int cmd_upgrade(const std::vector<std::string>& args) {

    if (!cpk_is_privileged_process()) {
        print_message("cpk upgrade must be run as root.", RED);
        return 1;
    }

    bool failed = false;
    std::vector<std::string> packages;

    // If no specific packages are provided, upgrade only packages with newer versions available
    if (args.empty()) {
        // Get installed packages
        std::vector<std::string> pkginfo_args = { "-i" };
        std::string installed_packages;
        shellcmd(CPK_PKGINFO_CMD, pkginfo_args, &installed_packages, false);

        // Read installed packages line by line and split into name & version
        std::string installed_pkgname, installed_pkgver;
        std::string package, pkgname, pkgver, pkgarch;
        std::istringstream installed_stream(installed_packages);

        while (installed_stream >> installed_pkgname >> installed_pkgver) {
            if (find_package(installed_pkgname, package, pkgname, pkgver, pkgarch)) {
                if (installed_pkgname == pkgname && compare_versions(installed_pkgver, pkgver) < 0) {
                    // Only add if available version is newer than installed
                    packages.push_back(installed_pkgname);
                }
            }
        }

        if (packages.empty()) {
            print_message("No packages with newer versions available", GREEN);
            return 0;
        }
    }
    else {
        packages = args;
    }

    // Check which packages have updates available and upgrade them
    for (const std::string& pkg : packages) {
        std::string package, pkgname, pkgver, pkgarch;
        if (find_package(pkg, package, pkgname, pkgver, pkgarch)) {
            const std::string installed_ver = get_installed_version(pkgname);
            if (installed_ver.empty()) {
                print_message("Package " + pkgname + " is not installed", YELLOW);
                continue;
            }
            // Never downgrade: the index may only carry an older build than
            // the one installed (e.g. installed 0.4-1, index 0.1dev-1).
            const int cmp = compare_versions(installed_ver, pkgver);
            if (cmp == 0) {
                print_message("Package " + pkgname + " is up to date (" + installed_ver + ")", GREEN);
                continue;
            }
            if (cmp > 0) {
                print_message("Package " + pkgname + " " + installed_ver + " is newer than " + pkgver +
                              " in the index; not downgrading", YELLOW);
                continue;
            }
            if (cmd_install({pkgname, "--upgrade"}) != 0) failed = true;
        }
        else {
            print_message("Package " + pkg + " not found in index", RED);
            failed = true;
        }
    }
 
    return failed ? 1 : 0;
}
