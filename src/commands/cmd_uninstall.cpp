#include "../cpk.h"
#include "../utils.h"
#include "../fs_compat.h"
#include <vector>
#include <string>

int cmd_uninstall(const std::vector<std::string>& args) {

    if (args.empty()) {
        print_message("Package name is required", RED);
        return 1;
    }

    if (!cpk_is_privileged_process()) {
        print_message("cpk uninstall must be run as root.", RED);
        return 1;
    }

    std::string package, pkgname, pkgver, pkgarch;
    if (!find_package(args[0], package, pkgname, pkgver, pkgarch, true)) return 1;

    if (!is_package_installed(pkgname)) {
        print_message("Package " + pkgname + " not installed", RED);
        return 1;
    }

    print_header("Uninstalling package " + pkgname, BLUE);

    std::vector<std::string> pkgrm_args = { "-r", CPK_INSTALL_ROOT, pkgname };
    std::string pkgrm_output;

    if (CPK_VERBOSE) {
        print_message("Running " + CPK_PKGRM_CMD + " -r " + CPK_INSTALL_ROOT + " " + pkgname);
    }

    if (run_command(CPK_PKGRM_CMD, pkgrm_args, &pkgrm_output) != 0) {
        print_message("Failed to uninstall package", RED);
        return 1;
    }
    return 0;
}
