#include "../cpk.h"
#include "../utils.h"
#include "../fs_compat.h"
#include <vector>
#include <string>

int cmd_build(const std::vector<std::string>& args) {
    if (args.empty()) {
        print_error("Package name is required");
        return 1;
    }

    if (!cpk_is_privileged_process()) {
        print_error("cpk build must be run as root");
        return 1;
    }

    std::string package, pkgname, pkgver, pkgarch;
    if (!find_package(args[0], package, pkgname, pkgver, pkgarch, true)) return 1;

    std::string package_source = CPK_HOME_DIR + "/" + pkgname + "/" + pkgver;
    std::string package_path = CPK_HOME_DIR + "/" + package;

    if (!fs::is_directory(package_source)) {
        if (!fetch_verified_package(package, package_path) || !extract_package(package_path, CPK_HOME_DIR)) {
            print_error("Failed to retrieve " + package);
            return 1;
        }
    }

    // Change to the package source directory
    if (!set_working_directory(package_source)) {
        print_error("Cannot change to directory " + package_source);
        return 1;
    }

    // Build the package
    std::vector<std::string> pkgmk_args = { "-d" };
    std::string pkgmk_output;
    print_header("Building " + pkgname + " " + pkgver);
    if (CPK_VERBOSE) {
        print_message(CPK_PKGMK_CMD + " -d (in " + package_source + ")");
    }
    int ret = run_command(CPK_PKGMK_CMD, pkgmk_args, &pkgmk_output, true);

    if (ret != 0) {
        print_error("Failed to build " + pkgname + " " + pkgver);
        return 1;
    }

    print_success("Built " + pkgname + " " + pkgver);
    return 0;
}
