#include "../cpk.h"
#include "../installed.h"
#include "../output.h"
#include "../package_index.h"
#include "../utils.h"
#include "../fs_compat.h"
#include <sstream>
#include <vector>
#include <string>

int cmd_diff(const std::vector<std::string>& args) {
    (void)args;
    if (!fs::exists(get_cpkindex_path())) {
        cpk_print_missing_index_error();
        return 1;
    }
    std::string installed_packages;
    list_installed_packages(&installed_packages);

    // Split differences by direction with the same comparison as upgrade:
    // an index that only carries an older build is not an upgrade, so it is
    // reported apart instead of mixed in with what 'cpk upgrade' installs.
    std::istringstream installed_stream(installed_packages);
    std::vector<std::vector<std::string>> outdated;
    std::vector<std::vector<std::string>> newer;

    std::string installed_pkgname, installed_pkgver;
    std::string package, pkgname, pkgver, pkgarch;
    while (installed_stream >> installed_pkgname >> installed_pkgver) {
        if (!find_package(installed_pkgname, package, pkgname, pkgver, pkgarch, false)) continue;
        if (installed_pkgname != pkgname) continue;
        const int cmp = compare_versions(installed_pkgver, pkgver);
        if (cmp < 0) {
            // Packages in cpk_build_list are built here: still reported, marked.
            outdated.push_back({installed_pkgname, installed_pkgver + " -> " + pkgver +
                                (in_build_list(installed_pkgname) ? " (build)" : "")});
        } else if (cmp > 0) {
            newer.push_back({installed_pkgname, installed_pkgver + " (index " + pkgver + ")"});
        }
    }

    if (outdated.empty()) {
        print_message("No outdated packages");
    } else {
        print_header("Outdated packages (" + std::to_string(outdated.size()) + ")");
        print_columns(outdated);
    }

    // Common on a system built from ports, which runs ahead of the
    // repository: a count by default, the list with --verbose.
    if (!newer.empty()) {
        if (config.verbose) {
            print_header("Newer than the index (" + std::to_string(newer.size()) + ")");
            print_columns(newer);
        } else {
            const bool one = newer.size() == 1;
            print_warning(std::to_string(newer.size()) + " installed package" + (one ? " is" : "s are") +
                          " newer than the index; cpk diff -v lists " + (one ? "it" : "them"));
        }
    }

    return 0;
}
