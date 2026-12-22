#include "cpk.h"
#include "utils.h"
#include "commands/cmd_update.h"
#include "commands/cmd_info.h"
#include "commands/cmd_deps.h"
#include "commands/cmd_deptree.h"
#include "commands/cmd_search.h"
#include "commands/cmd_list.h"
#include "commands/cmd_diff.h"
#include "commands/cmd_verify.h"
#include "commands/cmd_download.h"
#include "commands/cmd_build.h"
#include "commands/cmd_install.h"
#include "commands/cmd_uninstall.h"
#include "commands/cmd_upgrade.h"
#include "commands/cmd_clean.h"
#include "commands/cmd_index.h"
#include "commands/cmd_archive.h"
#include <fstream>
#include <iostream>
#include "fs_compat.h"
#include <set>
#include <sstream>
#include <system_error>

const std::string CPK_VERSION = "0.6";

const std::string CPK_INDEX_FILE = "CPKINDEX";
const std::string CPK_SIGNATURE_FILE = "CPKSIGNATURE";
const std::string CPK_LOCK_FILE = ".lock";

std::string CPK_CONF_FILE = "/etc/cpk.conf";
std::string CPK_ALIASES_FILE = "/etc/cpk.aliases";
std::string CPK_REPO_URL = "https://cpk.user.ninja";
std::string CPK_HOME_DIR = "/var/lib/cpk";
std::string CPK_INSTALL_ROOT = "/";
std::string CPK_PKGMK_CMD = "pkgmk";
std::string CPK_PKGADD_CMD = "pkgadd";
std::string CPK_PKGRM_CMD = "pkgrm";
std::string CPK_FAKEROOT_CMD = "fakeroot";
std::string CPK_BUILD_LOG = "failed";
std::vector<std::string> CPK_BUILD_LIST;
bool CPK_REPO_SIGN = true;
std::string CPK_REPO_KEY = "/etc/cpk/repo.pub";

bool CPK_COLOR_MODE = false;
bool CPK_VERBOSE = false;

int main(int argc, char* argv[]) {
    // Parse command-line arguments
    std::vector<std::string> command_args;
    // Options given on the command line win over cpk.conf, which is read later.
    std::string cli_install_root;
    bool cli_color = false;
    bool cli_verbose = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        if ((arg == "--config" || arg == "-c") && i + 1 < argc) {
            CPK_CONF_FILE = argv[++i];  // Increment i after consuming argument
        } else if ((arg == "--root" || arg == "-r") && i + 1 < argc) {
            cli_install_root = argv[++i];
        } else if ((arg == "--color" || arg == "-C")) {
            cli_color = true;
        } else if ((arg == "--verbose" || arg == "-v")) {
            cli_verbose = true;
            CPK_VERBOSE = true;  // also before the config, to report a config that fails to load
        } else if (arg == "--help" || arg == "-h") {
            print_help("");
            return 0;
        } else {
            command_args.push_back(arg);  // Collect remaining command arguments
        }
    }

    // If no command is provided, print help
    if (command_args.empty()) {
        print_help("");
        return 1;
    }

    // Load the configuration file
    if (!load_cpk_config(CPK_CONF_FILE)) {
        if (CPK_VERBOSE) {
            print_error("Failed to load config file " + CPK_CONF_FILE);
        }
        return 1;
    }
    if (!cli_install_root.empty()) CPK_INSTALL_ROOT = cli_install_root;
    if (cli_color) CPK_COLOR_MODE = true;
    if (cli_verbose) CPK_VERBOSE = true;

    // Get the first argument as the command and the rest as its arguments
    std::string command = command_args[0];
    std::vector<std::string> args(command_args.begin() + 1, command_args.end());

    // Execute the corresponding command
    if (command == "update") {
        return cmd_update(args);
    } else if (command == "info") {
        return cmd_info(args);
    } else if (command == "deps") {
        return cmd_deps(args);
    } else if (command == "deptree") {
        return cmd_deptree(args);
    } else if (command == "search") {
        return cmd_search(args);
    } else if (command == "list") {
        return cmd_list(args);
    } else if (command == "diff") {
        return cmd_diff(args);
    } else if (command == "verify") {
        return cmd_verify(args);
    } else if (command == "download") {
        return cmd_download(args);
    } else if (command == "unpack") {
        return cmd_unpack(args);
    } else if (command == "build") {
        return cmd_build(args);
    } else if (command == "install" || command == "add") {
        return cmd_install(args);
    } else if (command == "uninstall" || command == "del" || command == "rm") {
        return cmd_uninstall(args);
    } else if (command == "upgrade") {
        return cmd_upgrade(args);
    } else if (command == "clean") {
        return cmd_clean(args);
    } else if (command == "index") {
        return cmd_index(args);
    } else if (command == "archive") {
        return cmd_archive(args);
    } else if (command == "help") {
        if (args.empty()) {
            print_help("");
        } else {
            print_help(args[0]);
        }
    } else if (command == "version") {
        print_version();
    } else {
        print_help("");
        return 1;
    }

    return 0;
}
