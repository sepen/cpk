#include "../cpk.h"
#include "../installed.h"
#include "../output.h"
#include "../package_index.h"
#include "../process.h"
#include "../fs_compat.h"
#include "../transaction.h"
#include <algorithm>
#include <vector>
#include <string>

static bool uninstall_package(const std::string& pkgname) {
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
        return false;
    }
    // Nothing left to finish if it was the package an install left halfway.
    Unfinished last;
    if (read_unfinished(last) && last.name == pkgname) remove_unfinished();
    print_success("Uninstalled " + pkgname + " " + installed_ver);
    return true;
}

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

    // A package that cannot be removed is reported and left out; the others go on.
    bool failed = false;
    std::vector<std::string> names;
    for (const auto& spec : args) {
        std::string package, pkgname, pkgver, pkgarch;
        if (!find_package(spec, package, pkgname, pkgver, pkgarch, true)) {
            failed = true;
        } else if (!is_package_installed(pkgname)) {
            print_error(pkgname + " is not installed");
            failed = true;
        } else if (std::find(names.begin(), names.end(), pkgname) == names.end()) {
            names.push_back(pkgname);
        }
    }
    for (const auto& name : names) {
        if (!uninstall_package(name)) failed = true;
    }
    return failed ? 1 : 0;
}
