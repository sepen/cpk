#include "../cpk.h"
#include "../utils.h"
#include <sstream>
#include <vector>
#include <string>

int cmd_diff(const std::vector<std::string>& args) {
    // Get installed packages
    std::string installed_packages;
    run_pkginfo_installed(&installed_packages);

    // Split differences by direction with the same comparison as upgrade:
    // an index that only carries an older build is not an upgrade, so it is
    // listed apart instead of mixed in with what 'cpk upgrade' will install.
    std::istringstream installed_stream(installed_packages);
    std::string upgrades;
    std::string older_in_index;

    std::string installed_pkgname, installed_pkgver;
    std::string package, pkgname, pkgver, pkgarch;
    while (installed_stream >> installed_pkgname >> installed_pkgver) {
        if (!find_package(installed_pkgname, package, pkgname, pkgver, pkgarch)) continue;
        if (installed_pkgname != pkgname) continue;
        const int cmp = compare_versions(installed_pkgver, pkgver);
        const std::string line = installed_pkgname + " " + installed_pkgver + " " + pkgver + "\n";
        if (cmp < 0) {
            upgrades += line;
        } else if (cmp > 0) {
            older_in_index += line;
        }
    }

    if (upgrades.empty() && older_in_index.empty()) {
        print_message("No differences found", GREEN);
        return 0;
    }

    if (!upgrades.empty()) {
        if (CPK_VERBOSE) {
            print_header("Differences between installed and available packages", BLUE);
        }
        print_formatted_header("Package Installed Available");
        print_formatted_lines(upgrades);
    } else {
        print_message("No packages with newer versions available", GREEN);
    }

    if (!older_in_index.empty()) {
        print_message("");
        print_message("Installed packages newer than the index (cpk upgrade leaves them alone):", YELLOW);
        print_formatted_header("Package Installed Available");
        print_formatted_lines(older_in_index);
    }

    return 0;
}
