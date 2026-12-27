#include "../cpk.h"
#include "../installed.h"
#include "../output.h"
#include "../package_index.h"
#include "../process.h"
#include "../fs_compat.h"
#include "../transaction.h"
#include <vector>
#include <string>

int cmd_uninstall(const std::vector<std::string>& args) {

    if (args.empty()) {
        print_error("Package name is required");
        return 1;
    }

    if (!cpk_is_privileged_process()) {
        print_error("cpk uninstall must be run as root");
        return 1;
    }

    SystemLock lock(command_line_of("uninstall", args));
    if (!lock.held()) return 1;

    std::string package, pkgname, pkgver, pkgarch;
    if (!find_package(args[0], package, pkgname, pkgver, pkgarch, true)) return 1;

    if (!is_package_installed(pkgname)) {
        print_error(pkgname + " is not installed");
        return 1;
    }

    const std::string installed_ver = get_installed_version(pkgname);
    print_header("Uninstalling " + pkgname + " " + installed_ver);

    std::vector<std::string> pkgrm_args = { "-r", config.install_root, pkgname };
    std::string pkgrm_output;

    if (config.verbose) {
        print_message(config.pkgrm_cmd + " -r " + config.install_root + " " + pkgname);
    }

    const int pkgrm_ret = run_command(config.pkgrm_cmd, pkgrm_args, &pkgrm_output);
    forget_installed_packages();
    if (pkgrm_ret != 0) {
        print_error("Failed to uninstall " + pkgname);
        return 1;
    }
    // Nothing left to finish if it was the package an install left halfway.
    Unfinished last;
    if (read_unfinished(last) && last.name == pkgname) remove_unfinished();
    print_success("Uninstalled " + pkgname + " " + installed_ver);
    return 0;
}
